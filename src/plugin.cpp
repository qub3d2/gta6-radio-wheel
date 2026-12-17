// Radio Wheel: a round radio station selector for GTA VI (build 1.0.2.1) on ViceHook.
//
// Hold the wheel key (Z by default) in a vehicle with a radio, or on foot while
// listening on headphones. The stations sit on a ring with "Radio off" at the bottom; move the mouse (or the right stick) toward one and let go of the key to tune to it. While the wheel
// is open the mouse is kept from the game, so the camera stays still.
//
// Scroll down (or click the right stick) for the On Demand page: the podcasts, see ondemand.h. Space or Y picks the
// next episode, Ctrl the one before, Shift or X plays and pauses, the right and left mouse buttons or B and A skip
// back and ahead.
//
// How it switches. Build 1.0.2.1 has no native for it: the game's own radio list goes straight to the engine.
// The emitter the player hears (rva 0x4FD4560 on the audio global found from rva 0x4C083B0: the player's own, which
// is the headphones, when its radio is on, else the vehicle's) keeps a list of station requests (+0x298, count +0x294). Its update
// (rva 0x2432340) resolves them each frame (rva 0x5259E40) into +0x1D0 and retunes when that differs from the
// current station (+0x1C0). The game's list rewrites the first request's station and sequence; so does the
// wheel, with the station object from the audio global's list (+0x40, count +0x840; GET_RADIO_STATION_NAME's
// index, rva 0x5335960). Every code site used is compared byte for byte with build 1.0.2.1 first, and an entry
// the game doesn't take within a few seconds is put back. A switch that works sets Method=list in the ini.
//
// Station names: GET_RADIO_STATION_NAME returns a 32-bit key, which the game's own text lookup turns into the name.
// The [Names] section of RadioWheel.ini can give a key another name.

#include "camera.h"
#include "gametext.h"
#include "ondemand.h"
#include "ring.h"
#include "settings.h"
#include "natives.h"

#include <tlhelp32.h>

#include <atomic>
#include <cstdarg>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <algorithm>

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr int kOff = 255;  // GET_PLAYER_RADIO_STATION_INDEX's answer with the radio off

constexpr uint64_t kGetIndex = 0x3F95236C1750883Bull;

HMODULE g_module;
bool g_on[kSwitches];
std::string g_dir;  // the folder of RadioWheel.asi, with a trailing backslash

// Settings (RadioWheel.ini)
int g_key = 'Z';
float g_mouseScale = 1.0f;
int g_method = 0;  // 0: not tried yet; 1: doesn't work; 2: the request list works
bool g_trace = false;  // Trace=1: watchpoints plus slot log; Trace=2: slot log only; Trace=3: text scan
int g_traceMode = 0;
// Input, shared between the keyboard handler / mouse hook thread and the script fiber
std::atomic<bool> g_keyDown{false};
std::atomic<bool> g_capture{false};
std::atomic<long> g_dx{0}, g_dy{0};
std::atomic<bool> g_scroll{false};   // the mouse wheel is ours: it changes between Radio and On Demand
std::atomic<bool> g_podKeys{false};  // the On Demand page is up: Space, Ctrl, Shift and the two mouse buttons are ours
std::atomic<int> g_scrolled{0}, g_spaces{0}, g_shifts{0}, g_ctrls{0};
std::atomic<bool> g_button[2];  // left, right: held, and its press was kept from the game
std::atomic<int> g_clicks[2];
std::atomic<DWORD> g_hookThreadId{0};
HANDLE g_hookThread;
HHOOK g_hook, g_keyHook;

// ---- log and ini -------------------------------------------------------------------------------------------

void logf(const char* fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    std::string path = g_dir + "RadioWheel.log";
    if (FILE* f = fopen(path.c_str(), "a")) {
        SYSTEMTIME t;
        GetLocalTime(&t);
        fprintf(f, "%02d:%02d:%02d %s\n", t.wHour, t.wMinute, t.wSecond, line);
        fclose(f);
    }
    logLine((std::string("RadioWheel: ") + line).c_str());
}

std::string iniPath() { return g_dir + "RadioWheel.ini"; }

std::string iniGet(const char* section, const char* key, const char* def) {
    char buf[256];
    GetPrivateProfileStringA(section, key, def, buf, sizeof buf, iniPath().c_str());
    return buf;
}

void iniSet(const char* section, const char* key, const char* value) {
    WritePrivateProfileStringA(section, key, value, iniPath().c_str());
}

int keyFromName(const std::string& s) {
    if (s.size() == 1) {
        char c = static_cast<char>(toupper(static_cast<unsigned char>(s[0])));
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return c;
    }
    if (s.size() >= 2 && (s[0] == 'F' || s[0] == 'f')) {
        int n = atoi(s.c_str() + 1);
        if (n >= 1 && n <= 24) return VK_F1 + n - 1;
    }
    struct { const char* name; int vk; } named[] = {
        {"Tab", VK_TAB}, {"CapsLock", VK_CAPITAL}, {"Alt", VK_MENU}, {"Ctrl", VK_CONTROL}, {"Shift", VK_SHIFT},
        {"Mouse3", VK_MBUTTON}, {"Mouse4", VK_XBUTTON1}, {"Mouse5", VK_XBUTTON2},
    };
    for (auto& n : named)
        if (_stricmp(s.c_str(), n.name) == 0) return n.vk;
    if (s.rfind("0x", 0) == 0) return static_cast<int>(strtol(s.c_str(), nullptr, 16));
    return 0;
}

void loadSettings() {
    if (GetFileAttributesA(iniPath().c_str()) == INVALID_FILE_ATTRIBUTES) {
        iniSet("RadioWheel", "Key", "Z");
        iniSet("RadioWheel", "MouseScale", "1.0");
        iniSet("RadioWheel", "Method", "auto");
    }
    // every look setting is written out, so it can be found in the file
    for (const Switch& w : kSwitch)
        if (iniGet("RadioWheel", w.key, "").empty()) iniSet("RadioWheel", w.key, w.def ? w.on : w.off);
    for (const Number& v : kNumber)
        if (iniGet("RadioWheel", v.key, "").empty()) iniSet("RadioWheel", v.key, std::to_string(v.def).c_str());
    if (iniGet("RadioWheel", "RingColor", "").empty()) iniSet("RadioWheel", "RingColor", "blue");  // a name or RRGGBB
    if (iniGet("RadioWheel", "TextColor", "").empty()) iniSet("RadioWheel", "TextColor", "white");  // likewise
    if (iniGet("RadioWheel", "Font", "").empty()) iniSet("RadioWheel", "Font", "game");
    int k = keyFromName(iniGet("RadioWheel", "Key", "Z"));
    g_key = k ? k : 'Z';
    g_mouseScale = static_cast<float>(atof(iniGet("RadioWheel", "MouseScale", "1.0").c_str()));
    if (!(g_mouseScale > 0.05f && g_mouseScale < 20.0f)) g_mouseScale = 1.0f;
    std::string m = iniGet("RadioWheel", "Method", "auto");
    g_method = 0;
    if (_stricmp(m.c_str(), "none") == 0) g_method = 1;
    if (_stricmp(m.c_str(), "list") == 0) g_method = 2;
    g_traceMode = atoi(iniGet("RadioWheel", "Trace", "0").c_str());
    g_trace = g_traceMode != 0;
}

// ---- the player vehicle's radio emitter ---------------------------------------------------------------------

bool readable(const void* p, size_t n) {
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(p, &mbi, sizeof mbi) || mbi.State != MEM_COMMIT) return false;
    if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;
    auto end = static_cast<const char*>(mbi.BaseAddress) + mbi.RegionSize;
    return static_cast<const char*>(p) + n <= end;
}

struct Site {
    uint32_t rva;
    std::vector<unsigned char> code;
};
// Build 1.0.2.1's code at each place the offsets and calls below come from.
const Site kSites[] = {
    // the player's own radio on?: rax = [audio global]; ecx = [rax+0xFA0]; rdx = [rax+0xFA8]; call lookup;
    // al = [result+0x3D7]
    {0x4C083B0, {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0x3D, 0x4A, 0xF5, 0x05, 0x8B, 0x88, 0xA0, 0x0F, 0x00,
                 0x00, 0x48, 0x8B, 0x90, 0xA8, 0x0F, 0x00, 0x00, 0xE8, 0xE3, 0xC1, 0x3C, 0x00, 0x48, 0x85, 0xC0,
                 0x74, 0x08, 0x8A, 0x80, 0xD7, 0x03, 0x00, 0x00}},
    // the emitter the player hears, the one GET_PLAYER_RADIO_STATION_INDEX reads (+0x1C0): the player's own
    // when its radio is on (+0x3D7), otherwise the one on the entity at audio global +0xF90 (the vehicle)
    {0x4FD4560, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE, 0x8B, 0x89, 0xA0, 0x0F, 0x00, 0x00, 0x48, 0x8B,
                 0x96, 0xA8, 0x0F, 0x00, 0x00, 0xE8, 0x36, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x09, 0x80,
                 0xB8, 0xD7, 0x03, 0x00, 0x00, 0x00, 0x75, 0x11, 0x48, 0x8B, 0x8E, 0x90, 0x0F, 0x00, 0x00}},
    // the lookup of the player's own emitter
    {0x4FD45B0, {0x4C, 0x8B, 0x05, 0x81, 0x28, 0xB8, 0x05, 0xE9, 0x64, 0x00, 0x00, 0x00}},
    // station by index: count at +0x840, pointers at +0x40
    {0x5335960, {0x39, 0x91, 0x40, 0x08, 0x00, 0x00, 0x76, 0x08, 0x89, 0xD0, 0x48, 0x8B, 0x44, 0xC1, 0x40, 0xC3}},
    // emitter update: current +0x1C0 against requested +0x1D0
    {0x2432456, {0x48, 0x8B, 0x86, 0xC0, 0x01, 0x00, 0x00, 0x48, 0x8B, 0xBE, 0xD0, 0x01, 0x00, 0x00}},
    // the station request resolver: list count +0x294, list +0x298
    {0x5259E40, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0xB9, 0x94, 0x02, 0x00, 0x00, 0x00, 0x48, 0x89, 0xD0,
                 0x74, 0x70, 0x48, 0x8B, 0x91, 0x98, 0x02, 0x00, 0x00}},
    // the on/off request resolver: list count +0x2B4, list +0x2B8 (0x14-byte records, value first)
    {0x5259D40, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0xB9, 0xB4, 0x02, 0x00, 0x00, 0x00, 0x48, 0x89, 0xD0,
                 0x74, 0x59, 0x48, 0x8B, 0x91, 0xB8, 0x02, 0x00, 0x00}},
    // emitter update: +0x200 == 1 turns the radio on, == 2 off (into +0x3D7)
    {0x24323AF, {0x8B, 0x86, 0x00, 0x02, 0x00, 0x00, 0x83, 0xF8, 0x01, 0x74, 0x09, 0x83, 0xF8, 0x02, 0x75, 0x0C,
                 0x31, 0xC0, 0xEB, 0x02, 0xB0, 0x01, 0x88, 0x86, 0xD7, 0x03, 0x00, 0x00}},
};

unsigned char* g_base;
bool g_sitesOk;

bool checkSites() {
    g_base = static_cast<unsigned char*>(getGameBase());
    if (!g_base) return false;
    for (auto& s : kSites) {
        unsigned char* p = g_base + s.rva;
        if (!readable(p, s.code.size()) || memcmp(p, s.code.data(), s.code.size()) != 0) {
            logf("code at rva 0x%X isn't build 1.0.2.1's: switching is off", s.rva);
            return false;
        }
    }
    return true;
}

unsigned char* audioGlobal() {
    unsigned char* code = g_base + 0x4C083B0;
    int32_t disp;
    memcpy(&disp, code + 7, 4);
    auto slot = reinterpret_cast<unsigned char**>(code + 11 + disp);
    if (!readable(slot, 8) || !*slot || !readable(*slot, 0x1000)) return nullptr;
    return *slot;
}

using LookupFn = unsigned char*(__fastcall*)(uint32_t, void*);
using HeardFn = unsigned char*(__fastcall*)(void*);

struct Radio {
    unsigned char* personal;  // the player's own emitter: the radio on headphones
    unsigned char* emitter;  // the one the wheel reads and tunes
    unsigned char* station;  // the target station's object; nullptr for "off"
};

bool inRadioVehicle();

// Finds the emitter to use, the one the player hears or on foot always the headphones' (the one heard turns into the
// last vehicle's when the headphones' radio is off), and the station object for `target`.
bool findRadio(int target, Radio& r) {
    unsigned char* g = audioGlobal();
    if (!g) return false;
    uint32_t handle = *reinterpret_cast<uint32_t*>(g + 0xFA0);
    void* ref = *reinterpret_cast<void**>(g + 0xFA8);
    r.personal = reinterpret_cast<LookupFn>(g_base + 0x4FD45B0)(handle, ref);
    r.emitter = inRadioVehicle() ? reinterpret_cast<HeardFn>(g_base + 0x4FD4560)(g) : r.personal;
    if (!r.emitter || !readable(r.emitter, 0x400)) return false;
    r.station = nullptr;
    if (target != kOff) {
        uint32_t count = *reinterpret_cast<uint32_t*>(g + 0x840);
        if (target < 0 || static_cast<uint32_t>(target) >= count || count > 0x100) return false;
        r.station = *reinterpret_cast<unsigned char**>(g + 0x40 + 8 * static_cast<size_t>(target));
        if (!r.station || !readable(r.station, 0x400)) return false;
    }
    return true;
}

// ---- natives -----------------------------------------------------------------------------------------------

int stationIndex() { return vh::invoke<int>(kGetIndex); }

bool inRadioVehicle() {
    Entity me = PLAYER::PLAYER_PED_ID();
    if (!PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE)) return false;
    return AUDIO::DOES_PLAYER_VEH_HAVE_RADIO() != FALSE;
}

// The game's radio list writes the first record of two request lists on the emitter the player hears, which
// its resolvers (rva 0x5259E40, 0x5259D40) take on the next update:
//   station: list +0x298 (count +0x294), 0x18-byte records {station object, u32 sequence, ..., int priority}
//   on/off:  list +0x2B8 (count +0x2B4), 0x14-byte records {int 1 on / 2 off, u32 sequence, ...}
// The sequence rises ~100 a second in the game's writes; the wheel bumps it by one. The radio's on flag is
// +0x3D7 (GET_PLAYER_RADIO_STATION_INDEX keeps the last station while it's off).

struct Entry {
    unsigned char* rec;  // nullptr if the list is empty or unreadable
};

Entry firstEntry(unsigned char* e, size_t countOff, size_t listOff, size_t size) {
    uint32_t n = *reinterpret_cast<uint32_t*>(e + countOff);
    auto list = *reinterpret_cast<unsigned char**>(e + listOff);
    if (!n || n > 64 || !list || !readable(list, size)) return {nullptr};
    return {list};
}

bool radioOn(const Radio& r) { return r.emitter[0x3D7] != 0; }

// The headphones' radio as the wheel turned it off: its on/off request then. While the request is still that one the
// wheel may turn it on again; once the game has made another (headphones out, a vehicle entered) it may not.
struct {
    unsigned char* emitter;
    uint32_t seq;
} g_footOff{};

// On foot, or in something without a radio, with the radio playing on headphones.
bool onHeadphones() {
    if (!g_on[kOnFoot] || !g_sitesOk || inRadioVehicle()) return false;
    Radio r;
    if (!findRadio(0, r)) return false;
    if (radioOn(r)) return true;
    if (r.emitter != g_footOff.emitter) return false;
    const Entry on = firstEntry(r.emitter, 0x2B4, 0x2B8, 0x14);
    return on.rec && *reinterpret_cast<int32_t*>(on.rec) == 2 &&
           *reinterpret_cast<uint32_t*>(on.rec + 4) == g_footOff.seq;
}

bool wheelUsable() { return inRadioVehicle() || onHeadphones(); }

// The station the player hears, or kOff.
int podStation();

int heardStation() {
    Radio r;
    if (g_sitesOk && findRadio(0, r)) {
        if (!radioOn(r)) return kOff;
        const int pod = podStation();  // past the stations the native knows
        Radio p;
        if (pod >= 0 && findRadio(pod, p) && *reinterpret_cast<unsigned char**>(r.emitter + 0x1C0) == p.station) return pod;
    }
    return stationIndex();
}

bool waitFor(DWORD ms, bool (*done)(int), int arg) {
    for (DWORD t = 0; t < ms; t += 50) {
        if (done(arg)) return true;
        WAIT(50);
    }
    return done(arg);
}

bool isHeard(int target) { return heardStation() == target; }

// Both request entries as they were, to put back what the game doesn't take.
struct Asked {
    unsigned char **station, *oldStation, *newStation;
    uint32_t *stSeq, *onSeq, oldStSeq, oldOnSeq;
    int32_t *onValue, oldOn;
    int from;
    bool touchOn, touchSt;
};

// Asks the game for a station, or for the radio off, and returns at once. False: it couldn't be asked.
bool ask(int target, Asked& a) {
    a = {};
    if (g_method == 1) {
        showNotification("Radio Wheel: switching didn't work on this game (see RadioWheel.log)");
        return false;
    }
    if (!g_sitesOk) {
        showNotification("Radio Wheel: this game build's radio code isn't the one it knows");
        return false;
    }
    Radio r;
    if (!findRadio(target, r)) {
        logf("tune to %d: the radio or that station wasn't found", target);
        return false;
    }
    Entry st = firstEntry(r.emitter, 0x294, 0x298, 0x18);
    Entry on = firstEntry(r.emitter, 0x2B4, 0x2B8, 0x14);
    if (!st.rec || !on.rec) {
        logf("tune to %d: a request list is empty (station %p, on/off %p)", target, static_cast<void*>(st.rec),
             static_cast<void*>(on.rec));
        return false;
    }
    a.station = reinterpret_cast<unsigned char**>(st.rec);
    a.stSeq = reinterpret_cast<uint32_t*>(st.rec + 8);
    a.onValue = reinterpret_cast<int32_t*>(on.rec);
    a.onSeq = reinterpret_cast<uint32_t*>(on.rec + 4);
    a.oldStation = *a.station;
    a.newStation = r.station;
    a.oldStSeq = *a.stSeq;
    a.oldOnSeq = *a.onSeq;
    a.oldOn = *a.onValue;
    a.from = heardStation();
    if (g_method == 0)
        logf("first switch: %d -> %d, emitter %p, station entry %p seq %u, on/off entry %d seq %u, target %p", a.from,
             target, static_cast<void*>(r.emitter), static_cast<void*>(a.oldStation), a.oldStSeq, a.oldOn, a.oldOnSeq,
             static_cast<void*>(r.station));
    if (target == kOff) {
        *a.onSeq = a.oldOnSeq + 1;
        *a.onValue = 2;
        a.touchOn = true;
        if (r.emitter == r.personal) g_footOff = {r.emitter, a.oldOnSeq + 1};
    } else {
        if (a.from == kOff || a.oldOn != 1) {
            *a.onSeq = a.oldOnSeq + 1;
            *a.onValue = 1;
            a.touchOn = true;
        }
        *a.stSeq = a.oldStSeq + 1;
        *a.station = r.station;
        a.touchSt = true;
    }
    return true;
}

// The station heard, and the one before it, for a quick tap of the wheel key. Stations only passed on the way to another
// don't count: one has to stay for two seconds, or be picked on the wheel.
int g_lastHeard = kOff, g_heardBefore = kOff;

void settleOn(int station) {
    if (station == kOff || station == g_lastHeard) return;
    g_heardBefore = g_lastHeard;
    g_lastHeard = station;
}

void heardTick() {
    static ULONGLONG next = 0, since = 0;
    static int seen = kOff;
    const ULONGLONG now = GetTickCount64();
    if (now < next) return;
    next = now + 250;
    const int pod = podStation(), h = wheelUsable() ? heardStation() : kOff;
    const bool real = h >= 0 && (h < 64 || h == pod);
    if (!real || h != seen) {
        seen = real ? h : kOff;
        since = now;
    } else if (now - since >= 2000) {
        settleOn(h);
    }
}

void tuneTo(int target) {
    Asked a;
    if (!ask(target, a)) return;
    const bool learning = g_method == 0;
    const int from = a.from;
    if (waitFor(learning || a.touchOn ? 3000 : 1500, isHeard, target)) {
        settleOn(from);
        settleOn(target);
        if (learning) {
            g_method = 2;
            iniSet("RadioWheel", "Method", "list");
            logf("the station is now %d: switching works", target);
            showNotification("Radio Wheel: ready");
        }
        return;
    }
    int now = heardStation();
    if (now == from) {  // nothing took it: put the entries back
        if (a.touchSt && *a.station == a.newStation) {
            *a.station = a.oldStation;
            *a.stSeq = a.oldStSeq;
        }
        if (a.touchOn) {
            *a.onValue = a.oldOn;
            *a.onSeq = a.oldOnSeq;
        }
    }
    logf("tune to %d: the radio reads %d (was %d)%s", target, now, from, now == from ? ", entries restored" : "");
    if (learning && target != kOff && now == from) {
        g_method = 1;
        iniSet("RadioWheel", "Method", "none");
        showNotification("Radio Wheel: switching didn't work (see RadioWheel.log)");
    } else if (now != target) {
        showNotification(target == kOff ? "Radio Wheel: the radio didn't turn off (see RadioWheel.log)"
                                        : "Radio Wheel: the station didn't change (see RadioWheel.log)");
    }
}

// ---- trace mode: hardware watchpoints on the heard emitter --------------------------------------------------
//
// With Trace=1 the debug registers of every game thread watch four fields while you're in a radio vehicle:
//   DR0 heard emitter +0x1C0 (current station)   DR1 heard emitter +0x1D0 (requested)
//   DR2 heard emitter +0x38C (retune state)       DR3 vehicle emitter +0x1C0
// A write traps after it lands; the handler notes the code address, the value and the game-code return
// addresses on the stack, and the script loop writes each distinct one to RadioWheel.log. Nothing is changed.

struct Hit {
    int which;
    uint64_t rip, value;
    uint64_t ret[6];
    std::atomic<int> count;
};
constexpr int kMaxHits = 96;
Hit g_hits[kMaxHits];
std::atomic<int> g_hitCount{0};
int g_hitsLogged = 0;
std::atomic<int> g_inHandler{0};
uintptr_t g_imgLo, g_imgHi;
uint64_t g_watch[4];
PVOID g_veh;
bool g_armed;
unsigned char* g_armedEmitter;
DWORD g_nextArmCheck;

bool inImage(uint64_t a) { return a >= g_imgLo && a < g_imgHi; }

bool safeCopy(void* dst, const void* src, size_t n) {
    __try {
        memcpy(dst, src, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Game-code return addresses among the stack's first 96 slots; stops quietly at the end of the stack.
void scanStack(uint64_t rsp, uint64_t* rets) {
    int n = 0;
    __try {
        auto sp = reinterpret_cast<const uint64_t*>(rsp);
        for (int i = 0; i < 96 && n < 6; ++i) {
            uint64_t v = sp[i];
            if (inImage(v)) rets[n++] = v - g_imgLo;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

uint64_t readWatched(int which) {
    __try {
        return which == 2 ? *reinterpret_cast<const uint32_t*>(g_watch[2])
                          : *reinterpret_cast<const uint64_t*>(g_watch[which]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return ~0ull;
    }
}

// Trace=8: an execute breakpoint at rva 0xC3F4E1, in the text object's resolve (rva 0xC3F3E0) where the
// text is found: rsi = the text object (key64 at +0x20, dictionary at +0x28), rdi = the text or null.
struct TextRec {
    uint64_t key;
    uint32_t dict;
    uint8_t flags;
    uint64_t rets[6];
    char text[112];
    std::atomic<bool> ready;
};
constexpr int kMaxTextRecs = 1500;
TextRec g_textRecs[kMaxTextRecs];
std::atomic<int> g_textRecCount{0};
int g_textRecsLogged = 0;
uint64_t g_execRva = 0;

// At rva 0xC3F4E1 both the looked-up texts and the literal ones (text object +0x2f bit 0) arrive in rdi.
void recordText(const CONTEXT* c) {
    char text[112] = {};
    if (!c->Rdi || !safeCopy(text, reinterpret_cast<const void*>(c->Rdi), sizeof text - 1)) return;
    text[sizeof text - 1] = 0;
    for (char* q = text; *q; ++q)
        if (static_cast<unsigned char>(*q) < 0x20) *q = ' ';
    if (!text[0]) return;
    int n = g_textRecCount.load();
    if (n > kMaxTextRecs) n = kMaxTextRecs;
    for (int i = 0; i < n; ++i)
        if (strcmp(g_textRecs[i].text, text) == 0) return;
    int i = g_textRecCount.fetch_add(1);
    if (i >= kMaxTextRecs) return;
    TextRec& r = g_textRecs[i];
    r.key = 0;
    r.dict = 0;
    r.flags = 0;
    safeCopy(&r.key, reinterpret_cast<const void*>(c->Rsi + 0x20), 8);
    safeCopy(&r.dict, reinterpret_cast<const void*>(c->Rsi + 0x28), 4);
    safeCopy(&r.flags, reinterpret_cast<const void*>(c->Rsi + 0x2F), 1);
    scanStack(c->Rsp, r.rets);
    memcpy(r.text, text, sizeof text);
    r.ready = true;
}

LONG CALLBACK watchHandler(EXCEPTION_POINTERS* ep) {
    if (ep->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT* c = ep->ContextRecord;
    DWORD64 dr6 = c->Dr6;
    if (!(dr6 & 0xF) || !(c->Dr7 & 0x55)) return EXCEPTION_CONTINUE_SEARCH;
    if (g_execRva && (dr6 & 1) && c->Rip == g_imgLo + g_execRva) {
        g_inHandler.fetch_add(1);
        recordText(c);
        c->Dr6 = 0;
        c->EFlags |= 0x10000;  // resume flag: run the instruction without trapping again
        g_inHandler.fetch_sub(1);
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    g_inHandler.fetch_add(1);
    int which = (dr6 & 1) ? 0 : (dr6 & 2) ? 1 : (dr6 & 4) ? 2 : 3;
    uint64_t rets[6] = {};
    scanStack(c->Rsp, rets);
    uint64_t rip = c->Rip - g_imgLo;
    bool found = false;
    int total = g_hitCount.load();
    for (int i = 0; i < total && i < kMaxHits; ++i) {
        Hit& h = g_hits[i];
        if (h.which == which && h.rip == rip && h.ret[0] == rets[0] && h.ret[1] == rets[1]) {
            h.count.fetch_add(1);
            found = true;
            break;
        }
    }
    if (!found) {
        int i = g_hitCount.fetch_add(1);
        if (i < kMaxHits) {
            Hit& h = g_hits[i];
            h.which = which;
            h.rip = rip;
            h.value = readWatched(which);
            memcpy(h.ret, rets, sizeof rets);
            h.count = 1;
        }
    }
    c->Dr6 = 0;
    g_inHandler.fetch_sub(1);
    return EXCEPTION_CONTINUE_EXECUTION;
}

struct ArmJob {
    uint64_t addr[4];
    bool on;
    uint64_t dr7 = 0;  // 0: the write watch of Trace=1
};

const char* g_watchNames[4] = {"heard +0x1C0 current", "heard +0x1D0 requested", "heard +0x38C state",
                               "vehicle +0x1C0 current"};

// Background workers check g_stopWork and are waited for before the plugin unloads.
std::atomic<bool> g_stopWork{false};
std::atomic<int> g_workers{0};
struct Worker {
    Worker() { g_workers.fetch_add(1); }
    ~Worker() { g_workers.fetch_sub(1); }
};

DWORD WINAPI armThread(LPVOID param) {
    auto job = static_cast<ArmJob*>(param);
    DWORD64 dr7 = 0;
    if (job->on && job->dr7) {
        dr7 = job->dr7;
    } else if (job->on) {
        dr7 = 1 | (1ull << 16) | (2ull << 18)      // DR0: write, 8 bytes
            | 4 | (1ull << 20) | (2ull << 22)      // DR1: write, 8 bytes
            | 16 | (1ull << 24) | (3ull << 26)     // DR2: write, 4 bytes
            | (job->addr[3] ? 64 | (1ull << 28) | (2ull << 30) : 0);  // DR3: write, 8 bytes
    }
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    THREADENTRY32 te{sizeof te};
    DWORD me = GetCurrentThreadId(), pid = GetCurrentProcessId();
    int done = 0;
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == me) continue;
        HANDLE t = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
        if (!t) continue;
        if (SuspendThread(t) != static_cast<DWORD>(-1)) {
            CONTEXT c{};
            c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
            if (GetThreadContext(t, &c)) {
                c.Dr0 = job->on ? job->addr[0] : 0;
                c.Dr1 = job->on ? job->addr[1] : 0;
                c.Dr2 = job->on ? job->addr[2] : 0;
                c.Dr3 = job->on ? job->addr[3] : 0;
                c.Dr7 = dr7;
                c.Dr6 = 0;
                if (SetThreadContext(t, &c)) ++done;
            }
            ResumeThread(t);
        }
        CloseHandle(t);
    }
    CloseHandle(snap);
    return static_cast<DWORD>(done);
}

int runArm(ArmJob& job) {
    HANDLE t = CreateThread(nullptr, 0, armThread, &job, 0, nullptr);
    if (!t) return 0;
    WaitForSingleObject(t, 10000);
    DWORD n = 0;
    GetExitCodeThread(t, &n);
    CloseHandle(t);
    return static_cast<int>(n);
}

void ensureVeh() {
    if (g_veh) return;
    auto base = static_cast<unsigned char*>(getGameBase());
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    g_imgLo = reinterpret_cast<uintptr_t>(base);
    g_imgHi = g_imgLo + nt->OptionalHeader.SizeOfImage;
    g_veh = AddVectoredExceptionHandler(1, watchHandler);
}

void traceStop() {
    if (!g_armed && !g_veh) return;
    ArmJob job{{0, 0, 0, 0}, false};
    runArm(job);
    g_armed = false;
    for (int i = 0; i < 200 && g_inHandler.load(); ++i) Sleep(5);
    if (g_veh) {
        RemoveVectoredExceptionHandler(g_veh);
        g_veh = nullptr;
    }
}


// Station request slots the emitter's resolver (rva 0x5259E40) picks from each update: 0x18-byte records
// {station object, u32 sequence, ..., int priority at +0x10}. A list at +0x298 (count +0x294) and slots at
// +0x428, +0x4F0 and +0x580; the result lands in +0x1D0.
struct Req {
    uint64_t station;
    uint32_t seq, x;
    int32_t prio;
    uint32_t tail;
};

int stationNumber(uint64_t station) {
    unsigned char* g = audioGlobal();
    if (!g || !station) return -1;
    uint32_t count = *reinterpret_cast<uint32_t*>(g + 0x840);
    for (uint32_t i = 0; i < count && i < 0x100; ++i)
        if (*reinterpret_cast<uint64_t*>(g + 0x40 + 8 * static_cast<size_t>(i)) == station) return static_cast<int>(i);
    return -2;
}

std::string reqText(const Req& r) {
    char buf[160];
    snprintf(buf, sizeof buf, "st %d (%llX) seq %u x %u prio %d tail %08X", stationNumber(r.station),
             static_cast<unsigned long long>(r.station), r.seq, r.x, r.prio, r.tail);
    return buf;
}

void snapshotSlots(unsigned char* e) {
    static std::string last;
    if (!readable(e, 0x600)) return;
    Req res, a, b, c, l0{};
    memcpy(&res, e + 0x1D0, sizeof res);
    memcpy(&a, e + 0x428, sizeof a);
    memcpy(&b, e + 0x4F0, sizeof b);
    memcpy(&c, e + 0x580, sizeof c);
    uint32_t n = *reinterpret_cast<uint32_t*>(e + 0x294);
    auto list = *reinterpret_cast<unsigned char**>(e + 0x298);
    std::string listText = "none";
    if (n && list && readable(list, sizeof(Req) * (n < 4 ? n : 4))) {
        listText.clear();
        for (uint32_t i = 0; i < n && i < 4; ++i) {
            memcpy(&l0, list + sizeof(Req) * i, sizeof l0);
            listText += "[" + reqText(l0) + "] ";
        }
    }
    std::string now = "resolved [" + reqText(res) + "] | +0x428 [" + reqText(a) + "] | +0x4F0 [" + reqText(b) +
                      "] | +0x580 [" + reqText(c) + "] | list n=" + std::to_string(n) + " " + listText +
                      "| current st " + std::to_string(stationNumber(*reinterpret_cast<uint64_t*>(e + 0x1C0)));
    char more[160];
    snprintf(more, sizeof more, " | emitter %p on %d onreq %d state %d | index %d", static_cast<void*>(e), e[0x3D7],
             *reinterpret_cast<int32_t*>(e + 0x200), *reinterpret_cast<int32_t*>(e + 0x38C), stationIndex());
    now += more;
    if (now != last) {
        last = now;
        logf("slots: %s", now.c_str());
    }
}

void traceTick() {
    if ((g_traceMode != 1 && g_traceMode != 2 && g_traceMode != 7 && g_traceMode != 10) || !g_sitesOk) return;
    int total = g_hitCount.load();
    if (total > kMaxHits) total = kMaxHits;
    for (; g_hitsLogged < total; ++g_hitsLogged) {
        Hit& h = g_hits[g_hitsLogged];
        logf("trace %s = 0x%llX by rva 0x%llX; stack rvas 0x%llX 0x%llX 0x%llX 0x%llX 0x%llX 0x%llX",
             g_watchNames[h.which], h.value, h.rip, h.ret[0], h.ret[1], h.ret[2], h.ret[3], h.ret[4], h.ret[5]);
    }
    if (g_traceMode == 7 || g_traceMode == 10) return;
    DWORD now = GetTickCount();
    if (now < g_nextArmCheck) return;
    g_nextArmCheck = now + 100;
    if (!inRadioVehicle()) return;
    Radio r;
    if (!findRadio(0, r)) return;
    snapshotSlots(r.emitter);
    if (g_traceMode != 1 || r.emitter == g_armedEmitter) return;
    ensureVeh();
    g_watch[0] = reinterpret_cast<uint64_t>(r.emitter + 0x1C0);
    g_watch[1] = reinterpret_cast<uint64_t>(r.emitter + 0x1D0);
    g_watch[2] = reinterpret_cast<uint64_t>(r.emitter + 0x38C);
    g_watch[3] = r.personal && r.personal != r.emitter ? reinterpret_cast<uint64_t>(r.personal + 0x1C0) : 0;
    ArmJob job{{g_watch[0], g_watch[1], g_watch[2], g_watch[3]}, true};
    int n = runArm(job);
    g_armed = true;
    g_armedEmitter = r.emitter;
    logf("trace: watching heard emitter %p (vehicle's %p) on %d threads; change stations with the game's radio",
         static_cast<void*>(r.emitter), static_cast<void*>(r.personal), n);
}


// ---- Trace=3: find the game's text for the station name keys ------------------------------------------------
//
// GTA VI has no native that turns a text key into text, so this looks for the keys in the game's memory, on a
// background thread, and logs what is around each hit: the bytes, and any text the nearby pointers lead to. Also
// dumps the current station's object, twice, for the track fields. Reads only.

std::vector<uint32_t> g_scanKeys;
std::atomic<bool> g_scanStarted{false};


std::string textAt(uint64_t addr) {
    if (addr < 0x10000 || addr > 0x7FFFFFFFFFFF) return {};
    unsigned char buf[96];
    if (!safeCopy(buf, reinterpret_cast<const void*>(addr), sizeof buf)) return {};
    size_t n = 0;
    while (n < sizeof buf && buf[n]) {
        if (buf[n] < 0x20 && buf[n] != '\t') return {};
        ++n;
    }
    if (n < 2 || n >= sizeof buf) return {};
    return std::string(reinterpret_cast<const char*>(buf), n);
}

std::string hexAround(const unsigned char* a, int before, int after) {
    std::vector<unsigned char> buf(static_cast<size_t>(before + after));
    if (!safeCopy(buf.data(), a - before, buf.size())) return "??";
    std::string out;
    char b[4];
    for (int i = 0; i < before + after; ++i) {
        snprintf(b, sizeof b, "%02X", buf[static_cast<size_t>(i)]);
        out += b;
        if (i == before - 1) out += "|";
        else if (i % 8 == 7) out += " ";
    }
    return out;
}

void reportHit(const unsigned char* a, uint32_t key, const MEMORY_BASIC_INFORMATION& mbi) {
    logf("scan: key %08X at %p (region %p type %X prot %X) bytes %s", key, static_cast<const void*>(a),
         mbi.AllocationBase, mbi.Type, mbi.Protect, hexAround(a, 32, 48).c_str());
    for (int off = -32; off < 48; off += 4) {
        uint64_t v = 0;
        if (!safeCopy(&v, a + off, 8)) continue;
        std::string t = textAt(v);
        if (!t.empty()) logf("scan:   +%d -> %p \"%s\"", off, reinterpret_cast<void*>(v), t.c_str());
        uint32_t rel = static_cast<uint32_t>(v);
        if (rel && rel < 0x100000) {  // a small offset: try it from the field
            std::string t1 = textAt(reinterpret_cast<uint64_t>(a + off) + rel);
            if (!t1.empty()) logf("scan:   +%d rel %X from field -> \"%s\"", off, rel, t1.c_str());
        }
    }
}

struct ScanState {
    const uint32_t* keys;
    size_t nkeys;
    int* found;
    int total;
    const uint64_t* bloom;
};

// Scans one region; hits go to reportHit. False if the region faulted part way.
bool scanRegion(const MEMORY_BASIC_INFORMATION& mbi, ScanState& st) {
    __try {
        auto w = static_cast<const uint32_t*>(mbi.BaseAddress);
        size_t n = mbi.RegionSize / 4;
        for (size_t i = 0; i < n && st.total < 220 && !g_stopWork; ++i) {
            uint32_t v = w[i];
            if (!(st.bloom[(v & 0xFFFF) >> 6] >> (v & 63) & 1)) continue;
            for (size_t k = 0; k < st.nkeys; ++k) {
                if (v != st.keys[k] || st.found[k] >= 6) continue;
                ++st.found[k];
                ++st.total;
                reportHit(reinterpret_cast<const unsigned char*>(w + i), v, mbi);
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

DWORD WINAPI scanThread(LPVOID) {
    Worker worker;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    std::vector<uint32_t> keys = g_scanKeys;
    keys.push_back(0x47585432);  // "2TXG"
    keys.push_back(0x32545847);  // "GXT2"
    std::vector<int> found(keys.size(), 0);
    std::vector<uint64_t> bloom(1024, 0);
    for (uint32_t k : keys) bloom[(k & 0xFFFF) >> 6] |= 1ull << (k & 63);
    ScanState st{keys.data(), keys.size(), found.data(), 0, bloom.data()};
    logf("scan: looking for %zu keys", keys.size());
    DWORD t0 = GetTickCount();
    uint64_t bytes = 0;
    unsigned char* p = nullptr;
    MEMORY_BASIC_INFORMATION mbi;
    while (VirtualQuery(p, &mbi, sizeof mbi) && st.total < 220 && !g_stopWork) {
        unsigned char* next = static_cast<unsigned char*>(mbi.BaseAddress) + mbi.RegionSize;
        bool ok = mbi.State == MEM_COMMIT &&
                  !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE)) &&
                  (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
                                  PAGE_EXECUTE_READWRITE)) &&
                  mbi.AllocationBase != g_module;
        if (ok && scanRegion(mbi, st)) bytes += mbi.RegionSize;
        if (next <= p) break;
        p = next;
    }
    logf("scan: done, %llu MB in %lu ms, %d hits", static_cast<unsigned long long>(bytes >> 20), GetTickCount() - t0,
         st.total);
    return 0;
}

void dumpStation(const char* when) {
    unsigned char* g = audioGlobal();
    Radio r;
    if (!g || !findRadio(0, r)) return;
    auto st = *reinterpret_cast<unsigned char**>(r.emitter + 0x1C0);
    if (!st || !readable(st, 0x400)) return;
    logf("station dump %s: station %d object %p", when, stationNumber(reinterpret_cast<uint64_t>(st)),
         static_cast<void*>(st));
    for (int off = 0; off < 0x400; off += 0x40) logf("  st+%03X %s", off, hexAround(st + off, 0, 0x40).c_str());
    auto set = *reinterpret_cast<unsigned char**>(st + 0x360);
    if (set && readable(set, 0x100))
        for (int off = 0; off < 0x100; off += 0x40) logf("  set+%03X %s", off, hexAround(set + off, 0, 0x40).c_str());
}

void scanTick() {
    static DWORD second = 0;
    if (g_traceMode != 3 || !g_sitesOk) return;
    if (!g_scanStarted && inRadioVehicle()) {
        int count = AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS();
        for (int i = 0; i < count && i < 64; ++i)
            g_scanKeys.push_back(static_cast<uint32_t>(AUDIO::GET_RADIO_STATION_NAME(i)));
        g_scanStarted = true;
        dumpStation("now");
        second = GetTickCount() + 30000;
        if (HANDLE t = CreateThread(nullptr, 0, scanThread, nullptr, 0, nullptr)) CloseHandle(t);
    }
    if (second && GetTickCount() > second) {
        second = 0;
        dumpStation("30 s later");
    }
}


// ---- Trace=4: work out the text table and read the station names and track objects ----------------------------
//
// The scan found the name keys in sorted 8-byte entries {u32 key, u32 offset} whose neighbours share the key's low
// byte (a table bucketed by it). This finds that entry array around a hit, then tries each place the text could
// start near it until the offsets of several entries all lead to text, and reads the names with it. It then dumps
// the current station's four track objects (station +0x20..+0x38, index +0x10) and looks every u32 in them up.

struct TextTable {
    const uint32_t* entries = nullptr;  // pairs
    size_t count = 0;
    const unsigned char* base = nullptr;
};
TextTable g_text;

bool readU32s(const void* p, uint32_t* out, size_t n) { return safeCopy(out, p, n * 4); }

// A text at p that starts after a 0 byte: printable UTF-8, 2..200 bytes, 0-terminated.
std::string cleanTextAt(const unsigned char* p) {
    unsigned char prev = 1;
    if (!safeCopy(&prev, p - 1, 1) || prev != 0) return {};
    unsigned char buf[201];
    if (!safeCopy(buf, p, sizeof buf)) return {};
    size_t n = 0;
    while (n < sizeof buf && buf[n]) {
        if (buf[n] < 0x20) return {};
        ++n;
    }
    if (n < 2 || n == sizeof buf) return {};
    return std::string(reinterpret_cast<const char*>(buf), n);
}

bool plausibleEntry(const uint32_t* e) {
    uint32_t v[2];
    return readU32s(e, v, 2) && v[1] < 0x4000000;
}

// Walks out from a hit while entries stay ordered by low byte, then by key.
bool findArray(const uint32_t* hit, TextTable& t) {
    auto lowKey = [](const uint32_t* e, uint64_t& out) {
        uint32_t v[2];
        if (!readU32s(e, v, 2) || v[1] >= 0x4000000) return false;
        out = (static_cast<uint64_t>(v[0] & 0xFF) << 32) | v[0];
        return true;
    };
    uint64_t cur;
    if (!lowKey(hit, cur)) return false;
    const uint32_t* lo = hit;
    for (;;) {
        uint64_t prev, mine;
        if (!lowKey(lo - 2, prev) || !lowKey(lo, mine) || prev > mine) break;
        lo -= 2;
    }
    const uint32_t* hi = hit;
    for (;;) {
        uint64_t mine, next;
        if (!lowKey(hi, mine) || !lowKey(hi + 2, next) || next < mine) break;
        hi += 2;
    }
    t.entries = lo;
    t.count = static_cast<size_t>(hi - lo) / 2 + 1;
    return t.count >= 64;
}

std::string lookupText(uint32_t key) {
    if (!g_text.base) return {};
    for (size_t i = 0; i < g_text.count; ++i) {
        uint32_t v[2];
        if (!readU32s(g_text.entries + 2 * i, v, 2)) return {};
        if (v[0] == key) return cleanTextAt(g_text.base + v[1]);
    }
    return {};
}

bool solveBase(TextTable& t) {
    const unsigned char* start = reinterpret_cast<const unsigned char*>(t.entries);
    const unsigned char* end = start + t.count * 8;
    // sample entries spread over the array
    uint32_t sample[12][2];
    for (size_t k = 0; k < 12; ++k)
        if (!readU32s(t.entries + 2 * (k * (t.count - 1) / 11), sample[k], 2)) return false;
    const unsigned char* best = nullptr;
    int bestScore = 0;
    auto tryBase = [&](const unsigned char* b) {
        int score = 0;
        for (auto& sm : sample)
            if (!cleanTextAt(b + sm[1]).empty()) ++score;
        if (score > bestScore) {
            bestScore = score;
            best = b;
        }
    };
    for (long d = -0x10000; d <= 0x10000; d += 4) tryBase(start + d);
    for (long d = 0; d <= 0x10000; d += 4) tryBase(end + d);
    logf("text: entries %p, %zu of them, best text start %p (offset %lld from entries) scores %d of 12",
         static_cast<const void*>(t.entries), t.count, static_cast<const void*>(best),
         static_cast<long long>(best - start), bestScore);
    if (bestScore < 9) return false;
    t.base = best;
    return true;
}

struct SolveState {
    const uint32_t* keys;
    size_t nkeys;
    const uint32_t* found;
};

bool findTableInRegion(const MEMORY_BASIC_INFORMATION& mbi, SolveState& st) {
    __try {
        auto w = static_cast<const uint32_t*>(mbi.BaseAddress);
        size_t n = mbi.RegionSize / 4;
        for (size_t i = 2; i + 3 < n; i += 1) {
            uint32_t v = w[i];
            for (size_t k = 0; k < st.nkeys; ++k) {
                if (v != st.keys[k]) continue;
                // a bucket neighbour: same low byte two words before or after, small offsets
                bool nb = ((w[i - 2] & 0xFF) == (v & 0xFF) || (w[i + 2] & 0xFF) == (v & 0xFF)) &&
                          w[i + 1] < 0x4000000;
                if (nb) {
                    st.found = w + i;
                    return true;
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}


// Known text from the user's game (Stockyard FM, and the two songs that played on it): where it sits in memory.
const char* const kKnownText[] = {"Across That Fine Line", "Tojo", "KOKOROKO", "Leonida Jazz",
                                  "Stockyard FM"};

struct TextHit {
    const unsigned char* at;
    int which;
};

bool findTextInRegion(const MEMORY_BASIC_INFORMATION& mbi, std::vector<TextHit>* hits, int* perText) {
    __try {
        auto b = static_cast<const unsigned char*>(mbi.BaseAddress);
        size_t n = mbi.RegionSize;
        for (size_t i = 0; i + 32 < n && !g_stopWork; ++i) {
            for (int k = 0; k < 5; ++k) {
                const char* t = kKnownText[k];
                if (b[i] != static_cast<unsigned char>(t[0]) || perText[k] >= 6) continue;
                size_t len = strlen(t);
                if (i + len < n && memcmp(b + i, t, len) == 0) {
                    ++perText[k];
                    hits->push_back({b + i, k});
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return true;
}

std::vector<TextHit> g_known;

void findKnownText() {
    std::vector<TextHit>& hits = g_known;
    int perText[5] = {};
    unsigned char* p = nullptr;
    MEMORY_BASIC_INFORMATION mbi;
    while (VirtualQuery(p, &mbi, sizeof mbi)) {
        unsigned char* next = static_cast<unsigned char*>(mbi.BaseAddress) + mbi.RegionSize;
        bool ok = mbi.State == MEM_COMMIT &&
                  !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE)) &&
                  (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY)) && mbi.AllocationBase != g_module;
        if (ok) findTextInRegion(mbi, &hits, perText);
        if (next <= p) break;
        p = next;
    }
    for (auto& h : hits)
        logf("known: \"%s\" at %p (%s): %s", kKnownText[h.which], static_cast<const void*>(h.at),
             g_text.base ? (h.at >= g_text.base ? "after text start" : "before text start") : "no table",
             hexAround(h.at, 48, 48).c_str());
    if (g_text.base)
        for (auto& h : hits)
            if (h.at >= g_text.base) logf("known: \"%s\" offset from text start 0x%llX", kKnownText[h.which],
                                          static_cast<unsigned long long>(h.at - g_text.base));
}

DWORD WINAPI solveThread(LPVOID) {
    Worker worker;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    std::vector<uint32_t> keys = g_scanKeys;
    SolveState st{keys.data(), keys.size(), nullptr};
    unsigned char* p = nullptr;
    MEMORY_BASIC_INFORMATION mbi;
    std::vector<const uint32_t*> hits;
    while (VirtualQuery(p, &mbi, sizeof mbi)) {
        unsigned char* next = static_cast<unsigned char*>(mbi.BaseAddress) + mbi.RegionSize;
        bool ok = mbi.State == MEM_COMMIT &&
                  !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE)) &&
                  (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY)) && mbi.AllocationBase != g_module;
        if (ok) {
            MEMORY_BASIC_INFORMATION part = mbi;
            while (findTableInRegion(part, st)) {
                hits.push_back(st.found);
                auto after = reinterpret_cast<const unsigned char*>(st.found) + 4;
                part.RegionSize -= static_cast<size_t>(after - static_cast<const unsigned char*>(part.BaseAddress));
                part.BaseAddress = const_cast<unsigned char*>(after);
                if (hits.size() > 40) break;
            }
        }
        if (next <= p || hits.size() > 40) break;
        p = next;
    }
    logf("text: %zu bucket-shaped hits", hits.size());
    for (const uint32_t* h : hits) {
        TextTable t;
        if (!findArray(h, t)) {
            logf("text: hit %p: array too small", static_cast<const void*>(h));
            continue;
        }
        if (solveBase(t)) {
            g_text = t;
            break;
        }
    }
    findKnownText();
    if (!g_text.base) {
        logf("text: no table solved");
        return 0;
    }
    for (size_t i = 0; i < keys.size(); ++i)
        logf("text: station %zu key %08X = \"%s\"", i, keys[i], lookupText(keys[i]).c_str());
    return 0;
}


// Trace=5: the text block is far from the entries, so anchor on a known title: for each entry, suppose it is
// that title and check the start it implies against a sample of other entries. Then find the keys of the known
// texts and look for those keys elsewhere in memory (the track records).
bool anchorSolve(TextTable& t, const unsigned char* anchor) {
    uint32_t sample[16][2];
    for (size_t k = 0; k < 16; ++k)
        if (!readU32s(t.entries + 2 * (k * (t.count - 1) / 15), sample[k], 2)) return false;
    const unsigned char* best = nullptr;
    int bestScore = 0;
    for (size_t i = 0; i < t.count && !g_stopWork; ++i) {
        uint32_t v[2];
        if (!readU32s(t.entries + 2 * i, v, 2)) return false;
        const unsigned char* b = anchor - v[1];
        int score = 0;
        for (auto& sm : sample) {
            if (!cleanTextAt(b + sm[1]).empty()) ++score;
            else if (score < 3) break;
        }
        if (score > bestScore) {
            bestScore = score;
            best = b;
        }
    }
    logf("text: anchored start %p scores %d of 16", static_cast<const void*>(best), bestScore);
    if (bestScore < 12) return false;
    t.base = best;
    return true;
}

uint32_t keyForAddress(const unsigned char* at) {
    for (size_t i = 0; i < g_text.count; ++i) {
        uint32_t v[2];
        if (!readU32s(g_text.entries + 2 * i, v, 2)) return 0;
        if (g_text.base + v[1] == at) return v[0];
    }
    return 0;
}

DWORD WINAPI solve5Thread(LPVOID) {
    Worker worker;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    std::vector<uint32_t> keys = g_scanKeys;
    SolveState st{keys.data(), keys.size(), nullptr};
    unsigned char* p = nullptr;
    MEMORY_BASIC_INFORMATION mbi;
    TextTable t;
    while (VirtualQuery(p, &mbi, sizeof mbi) && !t.entries) {
        unsigned char* next = static_cast<unsigned char*>(mbi.BaseAddress) + mbi.RegionSize;
        bool ok = mbi.State == MEM_COMMIT &&
                  !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE)) &&
                  (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY)) && mbi.AllocationBase != g_module;
        MEMORY_BASIC_INFORMATION part = mbi;
        while (ok && findTableInRegion(part, st)) {
            TextTable c;
            if (findArray(st.found, c)) {
                t = c;
                break;
            }
            auto after = reinterpret_cast<const unsigned char*>(st.found) + 4;
            part.RegionSize -= static_cast<size_t>(after - static_cast<const unsigned char*>(part.BaseAddress));
            part.BaseAddress = const_cast<unsigned char*>(after);
        }
        if (next <= p) break;
        p = next;
    }
    if (!t.entries) {
        logf("text: no entry array");
        return 0;
    }
    logf("text: entries %p, %zu of them", static_cast<const void*>(t.entries), t.count);
    findKnownText();
    for (auto& h : g_known) {
        if (h.which != 0) continue;
        if (anchorSolve(t, h.at)) break;
    }
    if (!t.base) {
        logf("text: no start found from the anchors");
        return 0;
    }
    g_text = t;
    for (size_t i = 0; i < keys.size(); ++i)
        logf("text: station %zu (wheel %zu) key %08X = \"%s\"", i, i + 1, keys[i], lookupText(keys[i]).c_str());
    std::vector<uint32_t> found;
    for (auto& h : g_known) {
        uint32_t k = keyForAddress(h.at);
        logf("text: \"%s\" at %p has key %08X", kKnownText[h.which], static_cast<const void*>(h.at), k);
        if (k) found.push_back(k);
    }
    // where those keys are used: reuse the key scan
    g_scanKeys = found;
    scanThread(nullptr);
    return 0;
}

void solve5Tick() {
    static bool started = false;
    if (g_traceMode != 5 || !g_sitesOk || started || !inRadioVehicle()) return;
    started = true;
    int count = AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS();
    for (int i = 0; i < count && i < 64; ++i)
        g_scanKeys.push_back(static_cast<uint32_t>(AUDIO::GET_RADIO_STATION_NAME(i)));
    if (HANDLE th = CreateThread(nullptr, 0, solve5Thread, nullptr, 0, nullptr)) CloseHandle(th);
}


// Trace=6: anchor with every known string (and the current station's own key against "Stockyard FM"), then read
// the station's track list: sorted pairs {station key, track key}.
uint32_t offsetOfKey(const TextTable& t, uint32_t key) {
    for (size_t i = 0; i < t.count; ++i) {
        uint32_t v[2];
        if (!readU32s(t.entries + 2 * i, v, 2)) return ~0u;
        if (v[0] == key) return v[1];
    }
    return ~0u;
}

int scoreBase(const TextTable& t, const unsigned char* b) {
    int score = 0;
    for (size_t k = 0; k < 16; ++k) {
        uint32_t v[2];
        if (!readU32s(t.entries + 2 * (k * (t.count - 1) / 15), v, 2)) return 0;
        if (!cleanTextAt(b + v[1]).empty()) ++score;
    }
    return score;
}

bool findPairsInRegion(const MEMORY_BASIC_INFORMATION& mbi, uint32_t stationKey, const uint32_t** out) {
    __try {
        auto w = static_cast<const uint32_t*>(mbi.BaseAddress);
        size_t n = mbi.RegionSize / 4;
        for (size_t i = 4; i + 6 < n; i += 2) {
            // {key, h} pairs, h ascending, and at least two of the four neighbours' keys equal to some key
            if (w[i] != stationKey) continue;
            if (!(w[i - 1] < w[i + 1] && w[i + 1] < w[i + 3] && w[i - 3] < w[i - 1])) continue;
            *out = w + i;
            return true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}

void readTrackList(uint32_t stationKey) {
    unsigned char* p = nullptr;
    MEMORY_BASIC_INFORMATION mbi;
    const uint32_t* hit = nullptr;
    while (VirtualQuery(p, &mbi, sizeof mbi) && !hit) {
        unsigned char* next = static_cast<unsigned char*>(mbi.BaseAddress) + mbi.RegionSize;
        bool ok = mbi.State == MEM_COMMIT &&
                  !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE)) &&
                  (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY)) && mbi.AllocationBase != g_module;
        if (ok) findPairsInRegion(mbi, stationKey, &hit);
        if (next <= p) break;
        p = next;
    }
    if (!hit) {
        logf("tracklist: no pair list for station key %08X", stationKey);
        return;
    }
    // walk back to the start of the ascending run, then list the station's entries
    const uint32_t* lo = hit;
    for (int i = 0; i < 200000; ++i) {
        uint32_t a[4];
        if (!readU32s(lo - 2, a, 4) || !(a[1] < a[3])) break;
        lo -= 2;
    }
    logf("tracklist: pairs start %p (hit %p)", static_cast<const void*>(lo), static_cast<const void*>(hit));
    int shown = 0, total = 0;
    for (const uint32_t* e = lo; total < 200000; e += 2, ++total) {
        uint32_t a[4];
        if (!readU32s(e, a, 4)) break;
        if (a[0] == stationKey && shown < 60) {
            ++shown;
            logf("tracklist: %08X -> \"%s\"", a[1], lookupText(a[1]).c_str());
        }
        if (!(a[1] < a[3])) break;
    }
    logf("tracklist: %d pairs, %d for this station", total + 1, shown);
}

DWORD WINAPI solve6Thread(LPVOID param) {
    Worker worker;
    uint32_t currentKey = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(param));
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    std::vector<uint32_t> keys = g_scanKeys;
    SolveState st{keys.data(), keys.size(), nullptr};
    unsigned char* p = nullptr;
    MEMORY_BASIC_INFORMATION mbi;
    TextTable t;
    while (VirtualQuery(p, &mbi, sizeof mbi) && !t.entries) {
        unsigned char* next = static_cast<unsigned char*>(mbi.BaseAddress) + mbi.RegionSize;
        bool ok = mbi.State == MEM_COMMIT &&
                  !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE)) &&
                  (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY)) && mbi.AllocationBase != g_module;
        MEMORY_BASIC_INFORMATION part = mbi;
        while (ok && findTableInRegion(part, st)) {
            TextTable c;
            if (findArray(st.found, c)) {
                t = c;
                break;
            }
            auto after = reinterpret_cast<const unsigned char*>(st.found) + 4;
            part.RegionSize -= static_cast<size_t>(after - static_cast<const unsigned char*>(part.BaseAddress));
            part.BaseAddress = const_cast<unsigned char*>(after);
        }
        if (next <= p) break;
        p = next;
    }
    if (!t.entries) {
        logf("text: no entry array");
        return 0;
    }
    findKnownText();
    uint32_t off = offsetOfKey(t, currentKey);
    logf("text: entries %p (%zu); current station key %08X has offset %X", static_cast<const void*>(t.entries),
         t.count, currentKey, off);
    const unsigned char* best = nullptr;
    int bestScore = 0;
    for (auto& h : g_known) {
        if (h.which == 4 && off != ~0u) {  // "Stockyard FM": the current station's own entry
            int sc = scoreBase(t, h.at - off);
            logf("text: anchor \"Stockyard FM\" at %p with its key: start %p scores %d of 16",
                 static_cast<const void*>(h.at), static_cast<const void*>(h.at - off), sc);
            if (sc > bestScore) {
                bestScore = sc;
                best = h.at - off;
            }
        }
        // the hit's own entry, whichever it is
        for (size_t i = 0; i < t.count && !g_stopWork; i += 1) {
            uint32_t v[2];
            if (!readU32s(t.entries + 2 * i, v, 2)) break;
            const unsigned char* b = h.at - v[1];
            std::string first = cleanTextAt(b + 0);
            (void)first;
            uint32_t s0[2];
            if (!readU32s(t.entries, s0, 2) || cleanTextAt(b + s0[1]).empty()) continue;
            int sc = scoreBase(t, b);
            if (sc > bestScore) {
                bestScore = sc;
                best = b;
                logf("text: anchor \"%s\" at %p as entry %zu: start %p scores %d", kKnownText[h.which],
                     static_cast<const void*>(h.at), i, static_cast<const void*>(b), sc);
            }
        }
    }
    logf("text: best start %p scores %d of 16", static_cast<const void*>(best), bestScore);
    if (bestScore >= 12) {
        t.base = best;
        g_text = t;
        for (size_t i = 0; i < keys.size(); ++i)
            logf("text: station %zu (wheel %zu) key %08X = \"%s\"", i, i + 1, keys[i], lookupText(keys[i]).c_str());
    }
    readTrackList(currentKey);
    for (auto& h : g_known)
        if (reinterpret_cast<uintptr_t>(h.at) < 0x1000000000ull)
            for (int k = -4; k < 4; ++k)
                logf("ui near \"%s\" %p%+d: %s", kKnownText[h.which], static_cast<const void*>(h.at), k * 64,
                     hexAround(h.at + k * 64, 0, 64).c_str());
    return 0;
}

void solve6Tick() {
    static bool started = false;
    if (g_traceMode != 6 || !g_sitesOk || started || !inRadioVehicle()) return;
    started = true;
    int count = AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS();
    for (int i = 0; i < count && i < 64; ++i)
        g_scanKeys.push_back(static_cast<uint32_t>(AUDIO::GET_RADIO_STATION_NAME(i)));
    int cur = stationIndex();
    uint32_t key = cur >= 0 && cur < count ? static_cast<uint32_t>(AUDIO::GET_RADIO_STATION_NAME(cur)) : 0;
    logf("trace6: current station %d (wheel %d) key %08X", cur, cur + 1, key);
    if (HANDLE th = CreateThread(nullptr, 0, solve6Thread, reinterpret_cast<LPVOID>(static_cast<uintptr_t>(key)), 0,
                                 nullptr))
        CloseHandle(th);
}


// Trace=7: read watchpoints on text the radio display shows, to catch the game's text lookup in the act.
// Exact strings (0 before and after) in the text blocks (0x18_0000_0000..0x19_0000_0000).
const char* const kWatchText[] = {"Stockyard FM", "Emerge", "FISCHERSPOONER", "UNDERSCORES"};

bool exactTextInRegion(const MEMORY_BASIC_INFORMATION& mbi, const unsigned char** found) {
    __try {
        auto b = static_cast<const unsigned char*>(mbi.BaseAddress);
        size_t n = mbi.RegionSize;
        for (size_t i = 1; i + 32 < n && !g_stopWork; ++i) {
            if (b[i - 1] != 0) continue;
            for (int k = 0; k < 4; ++k) {
                if (found[k]) continue;
                size_t len = strlen(kWatchText[k]);
                if (b[i] == static_cast<unsigned char>(kWatchText[k][0]) && memcmp(b + i, kWatchText[k], len) == 0 &&
                    b[i + len] == 0)
                    found[k] = b + i;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return true;
}

DWORD WINAPI watch7Thread(LPVOID) {
    Worker worker;
    const unsigned char* found[4] = {};
    auto p = reinterpret_cast<unsigned char*>(0x1800000000ull);
    MEMORY_BASIC_INFORMATION mbi;
    while (VirtualQuery(p, &mbi, sizeof mbi) && reinterpret_cast<uintptr_t>(p) < 0x1900000000ull && !g_stopWork) {
        unsigned char* next = static_cast<unsigned char*>(mbi.BaseAddress) + mbi.RegionSize;
        bool ok = mbi.State == MEM_COMMIT &&
                  !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE)) &&
                  (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY));
        if (ok) exactTextInRegion(mbi, found);
        if (next <= p) break;
        p = next;
    }
    uint64_t dr7 = 0;
    for (int k = 0; k < 4; ++k) {
        logf("watch7: \"%s\" at %p", kWatchText[k], static_cast<const void*>(found[k]));
        g_watch[k] = reinterpret_cast<uint64_t>(found[k]) & ~3ull;
        g_watchNames[k] = kWatchText[k];
        // enable k, read/write (11), 4 bytes (11)
        if (found[k]) dr7 |= (1ull << (2 * k)) | (3ull << (16 + 4 * k)) | (3ull << (18 + 4 * k));
    }
    if (!dr7 || g_stopWork) return 0;
    ensureVeh();
    ArmJob job{{g_watch[0], g_watch[1], g_watch[2], g_watch[3]}, true, dr7};
    int n = runArm(job);
    g_armed = true;
    logf("watch7: watching on %d threads; switch away from Stockyard FM and back with the game's radio", n);
    return 0;
}

void watch7Tick() {
    static bool started = false;
    if (g_traceMode != 7 || !g_sitesOk || started || !inRadioVehicle()) return;
    started = true;
    if (HANDLE th = CreateThread(nullptr, 0, watch7Thread, nullptr, 0, nullptr)) CloseHandle(th);
}


// ---- Trace=8: log every text the game resolves (key, dictionary, text) -----------------------------------------
void text8Tick() {
    static bool armed = false;
    if (g_traceMode != 8 || !g_sitesOk) return;
    int n = g_textRecCount.load();
    if (n > kMaxTextRecs) n = kMaxTextRecs;
    for (; g_textRecsLogged < n && g_textRecs[g_textRecsLogged].ready; ++g_textRecsLogged) {
        const TextRec& r = g_textRecs[g_textRecsLogged];
        logf("text8: key %016llX hash %08X flags %02X \"%s\" stack 0x%llX 0x%llX 0x%llX 0x%llX 0x%llX 0x%llX",
             static_cast<unsigned long long>(r.key), r.dict, r.flags, r.text,
             static_cast<unsigned long long>(r.rets[0]), static_cast<unsigned long long>(r.rets[1]),
             static_cast<unsigned long long>(r.rets[2]), static_cast<unsigned long long>(r.rets[3]),
             static_cast<unsigned long long>(r.rets[4]), static_cast<unsigned long long>(r.rets[5]));
    }
    if (armed) return;
    armed = true;
    static const unsigned char site[] = {0x48, 0x85, 0xFF, 0x74, 0x18, 0x48, 0x89, 0xF1, 0x48, 0x89, 0xFA};
    if (memcmp(g_base + 0xC3F4E1, site, sizeof site) != 0) {
        logf("text8: code at rva 0xC3F4E1 isn't the expected one; not arming");
        return;
    }
    int count = AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS();
    for (int i = 0; i < count && i < 64; ++i)
        logf("text8: station %d (wheel %d) name key %08X", i, i + 1,
             static_cast<uint32_t>(AUDIO::GET_RADIO_STATION_NAME(i)));
    ensureVeh();
    g_execRva = 0xC3F4E1;
    uint64_t addr = reinterpret_cast<uint64_t>(g_base + 0xC3F4E1);
    ArmJob job{{addr, 0, 0, 0}, true, 1};  // DR0 enabled, execute (RW 00, LEN 00)
    int threads = runArm(job);
    g_armed = true;
    logf("text8: breakpoint set on %d threads; open the game's radio list and browse it", threads);
}


// ---- Trace=9: are the small numbers in track objects offsets into the music text block? -----------------------
struct TrackVal {
    int station, slot, off;
    uint32_t v;
};
std::vector<TrackVal> g_trackVals;
const char* const kSongText[] = {"She Got Assets", "Lucretia My Reflection", "Type Shit", "The Sisters of Mercy",
                                 "Storm I", "Across That Fine Line", "Damn It Feels Good to Be a Gangsta"};
constexpr int kSongTextCount = sizeof kSongText / sizeof kSongText[0];

bool songTextInRegion(const MEMORY_BASIC_INFORMATION& mbi, const unsigned char** found) {
    __try {
        auto b = static_cast<const unsigned char*>(mbi.BaseAddress);
        size_t n = mbi.RegionSize;
        for (size_t i = 1; i + 64 < n && !g_stopWork; ++i) {
            if (b[i - 1] != 0) continue;
            for (int k = 0; k < kSongTextCount; ++k) {
                if (found[k]) continue;
                size_t len = strlen(kSongText[k]);
                if (_strnicmp(reinterpret_cast<const char*>(b + i), kSongText[k], len) == 0 && b[i + len] == 0)
                    found[k] = b + i;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return true;
}

struct Window {
    uintptr_t lo = 0;
    std::vector<unsigned char> bytes;
    bool isStart(uintptr_t a) const {
        if (a <= lo || a + 2 >= lo + bytes.size()) return false;
        size_t i = a - lo;
        if (bytes[i - 1] != 0 || bytes[i] < 0x20 || bytes[i] >= 0x7F) return false;
        for (size_t k = i; k < i + 160 && k < bytes.size(); ++k) {
            if (bytes[k] == 0) return k - i >= 2;
            if (bytes[k] < 0x20) return false;
        }
        return false;
    }
    std::string at(uintptr_t a) const {
        std::string t;
        for (size_t i = a - lo; i < bytes.size() && bytes[i] && t.size() < 100; ++i) t += static_cast<char>(bytes[i]);
        return t;
    }
};

DWORD WINAPI songs9Thread(LPVOID) {
    Worker worker;
    const unsigned char* found[kSongTextCount] = {};
    auto p = reinterpret_cast<unsigned char*>(0x1800000000ull);
    MEMORY_BASIC_INFORMATION mbi;
    while (VirtualQuery(p, &mbi, sizeof mbi) && reinterpret_cast<uintptr_t>(p) < 0x1900000000ull && !g_stopWork) {
        unsigned char* next = static_cast<unsigned char*>(mbi.BaseAddress) + mbi.RegionSize;
        bool ok = mbi.State == MEM_COMMIT &&
                  !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE)) &&
                  (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY));
        if (ok) songTextInRegion(mbi, found);
        if (next <= p) break;
        p = next;
    }
    const unsigned char* anchor = nullptr;
    for (int k = 0; k < kSongTextCount; ++k) {
        logf("songs9: \"%s\" at %p", kSongText[k], static_cast<const void*>(found[k]));
        if (!anchor && found[k]) anchor = found[k];
    }
    if (!anchor || g_stopWork) return 0;
    // 48 MB around the first one, page by page
    Window w;
    w.lo = (reinterpret_cast<uintptr_t>(anchor) - (24ull << 20)) & ~0xFFFull;
    w.bytes.assign(48ull << 20, 0);
    for (size_t off = 0; off < w.bytes.size(); off += 0x1000)
        safeCopy(w.bytes.data() + off, reinterpret_cast<const void*>(w.lo + off), 0x1000);
    std::vector<uint32_t> vals;
    for (auto& t : g_trackVals) vals.push_back(t.v);
    std::sort(vals.begin(), vals.end());
    vals.erase(std::unique(vals.begin(), vals.end()), vals.end());
    logf("songs9: %zu track values, %zu distinct", g_trackVals.size(), vals.size());
    struct Cand {
        uintptr_t base;
        int score;
    };
    std::vector<Cand> best;
    for (int k = 0; k < kSongTextCount && !g_stopWork; ++k) {
        if (!found[k]) continue;
        for (uint32_t v : vals) {
            uintptr_t b = reinterpret_cast<uintptr_t>(found[k]) - v;
            bool dup = false;
            for (auto& c : best) dup |= c.base == b;
            if (dup) continue;
            int score = 0;
            for (uint32_t u : vals) score += w.isStart(b + u);
            if (score >= 8) best.push_back({b, score});
        }
    }
    std::sort(best.begin(), best.end(), [](const Cand& a, const Cand& b) { return a.score > b.score; });
    for (size_t i = 0; i < best.size() && i < 8; ++i)
        logf("songs9: base %p scores %d of %zu", reinterpret_cast<void*>(best[i].base), best[i].score, vals.size());
    if (best.empty()) {
        logf("songs9: the track values aren't offsets from any of the song texts");
        return 0;
    }
    for (size_t i = 0; i < best.size() && i < 2; ++i) {
        uintptr_t b = best[i].base;
        for (auto& t : g_trackVals)
            if (w.isStart(b + t.v))
                logf("songs9: base %zu station %d (wheel %d) slot %d +0x%02X %08X \"%s\"", i, t.station, t.station + 1,
                     t.slot, t.off, t.v, w.at(b + t.v).c_str());
    }
    return 0;
}

void songs9Tick() {
    static bool started = false;
    if (g_traceMode != 9 || !g_sitesOk || started || !inRadioVehicle()) return;
    started = true;
    unsigned char* g = audioGlobal();
    uint32_t count = 0;
    if (!g || !safeCopy(&count, g + 0x840, 4) || count > 0x100) {
        logf("songs9: no station list (count %u)", count);
        return;
    }
    for (uint32_t i = 0; i < count; ++i) {
        unsigned char* st = nullptr;
        if (!safeCopy(&st, g + 0x40 + 8 * i, 8) || !st) continue;
        for (int k = 0; k < 4; ++k) {
            unsigned char* tr = nullptr;
            if (!safeCopy(&tr, st + 0x20 + 8 * k, 8) || !tr) continue;
            uint32_t v[64];
            if (!safeCopy(v, tr, sizeof v)) continue;
            for (int o = 2; o < 64; ++o)
                if (v[o] >= 0x100 && v[o] < 0x4000000) g_trackVals.push_back({static_cast<int>(i), k, o * 4, v[o]});
        }
    }
    logf("songs9: %zu stations read", static_cast<size_t>(count));
    if (HANDLE th = CreateThread(nullptr, 0, songs9Thread, nullptr, 0, nullptr)) CloseHandle(th);
}


// ---- Trace=10: read watchpoints on every copy of the song now playing (WatchText= in the ini) -----------------
char g_watch10Text[128];

std::string g_watch10Own;
constexpr int kMaxCopies = 16;

// Every copy, anywhere in a string or not: the radio list keeps its own copy of the song it shows.
void copiesInRegion(const MEMORY_BASIC_INFORMATION& mbi, const unsigned char** found, int& n) {
    __try {
        auto b = static_cast<const unsigned char*>(mbi.BaseAddress);
        size_t len = strlen(g_watch10Text), size = mbi.RegionSize;
        unsigned char c0 = static_cast<unsigned char>(g_watch10Text[0]);
        for (size_t i = 0; i + len < size && n < kMaxCopies && !g_stopWork; ++i) {
            if ((b[i] | 0x20) != (c0 | 0x20)) continue;
            if (_strnicmp(reinterpret_cast<const char*>(b + i), g_watch10Text, len) != 0) continue;
            if (b + i == reinterpret_cast<const unsigned char*>(g_watch10Own.data())) continue;
            found[n++] = b + i;
            i += len;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

DWORD WINAPI watch10Thread(LPVOID) {
    Worker worker;
    const unsigned char* found[kMaxCopies] = {};
    int n = 0;
    auto p = reinterpret_cast<unsigned char*>(0x10000ull);
    MEMORY_BASIC_INFORMATION mbi;
    while (n < kMaxCopies && VirtualQuery(p, &mbi, sizeof mbi) && reinterpret_cast<uintptr_t>(p) < 0x7FF000000000ull &&
           !g_stopWork) {
        unsigned char* next = static_cast<unsigned char*>(mbi.BaseAddress) + mbi.RegionSize;
        bool ok = mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE &&
                  !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE)) &&
                  (mbi.Protect & (PAGE_READWRITE | PAGE_READONLY | PAGE_WRITECOPY)) && mbi.AllocationBase != g_module;
        if (ok) copiesInRegion(mbi, found, n);
        if (next <= p) break;
        p = next;
    }
    static char names[4][160];
    uint64_t dr7 = 0;
    for (int k = 0; k < n; ++k)
        logf("watch10: copy %d at %p: %s", k, static_cast<const void*>(found[k]), hexAround(found[k], 32, 48).c_str());
    // the source text in the 0x18_xxxx_xxxx block last, the others (the screen's copies) first
    std::stable_sort(found, found + n, [](const unsigned char* a, const unsigned char* b) {
        auto src = [](const unsigned char* x) { return (reinterpret_cast<uintptr_t>(x) >> 32) == 0x18; };
        return !src(a) && src(b);
    });
    if (n > 4) n = 4;
    for (int k = 0; k < n; ++k) {
        logf("watch10: watching copy at %p", static_cast<const void*>(found[k]));
        snprintf(names[k], sizeof names[k], "%s #%d", g_watch10Text, k);
        g_watch[k] = reinterpret_cast<uint64_t>(found[k]) & ~3ull;
        g_watchNames[k] = names[k];
        dr7 |= (1ull << (2 * k)) | (3ull << (16 + 4 * k)) | (3ull << (18 + 4 * k));  // read/write, 4 bytes
    }
    if (!dr7 || g_stopWork) {
        logf("watch10: no copy of \"%s\" found", g_watch10Text);
        return 0;
    }
    ensureVeh();
    ArmJob job{{g_watch[0], g_watch[1], g_watch[2], g_watch[3]}, true, dr7};
    int threads = runArm(job);
    g_armed = true;
    logf("watch10: watching on %d threads; leave the radio list open on that station until the song changes", threads);
    return 0;
}

void watch10Tick() {
    static bool started = false;
    if (g_traceMode != 10 || !g_sitesOk || started || !inRadioVehicle()) return;
    started = true;
    std::string t = iniGet("RadioWheel", "WatchText", "");
    if (t.size() < 3) {
        logf("watch10: set WatchText= to the song now playing");
        return;
    }
    snprintf(g_watch10Text, sizeof g_watch10Text, "%s", t.c_str());
    g_watch10Own = t;
    if (HANDLE th = CreateThread(nullptr, 0, watch10Thread, nullptr, 0, nullptr)) CloseHandle(th);
}


// ---- Trace=11: who points at the song's title and artist in the music text block? ---------------------------
const char* const kRefText[] = {"Winners", "STANLEY CLARKE & GEORGE DUKE", "Vanity Kills", "ABC"};
constexpr int kRefTextCount = sizeof kRefText / sizeof kRefText[0];

bool refTextInRegion(const MEMORY_BASIC_INFORMATION& mbi, const unsigned char** found) {
    __try {
        auto b = static_cast<const unsigned char*>(mbi.BaseAddress);
        size_t n = mbi.RegionSize;
        for (size_t i = 1; i + 64 < n && !g_stopWork; ++i) {
            if (b[i - 1] != 0) continue;
            for (int k = 0; k < kRefTextCount; ++k) {
                if (found[k]) continue;
                size_t len = strlen(kRefText[k]);
                if (memcmp(b + i, kRefText[k], len) == 0 && b[i + len] == 0) found[k] = b + i;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return true;
}

struct RefHit {
    const unsigned char* at;
    int which;
};

void refsInRegion(const MEMORY_BASIC_INFORMATION& mbi, const uint64_t* targets, std::vector<RefHit>& hits) {
    __try {
        auto q = static_cast<const uint64_t*>(mbi.BaseAddress);
        size_t n = mbi.RegionSize / 8;
        for (size_t i = 0; i < n && hits.size() < 60 && !g_stopWork; ++i) {
            uint64_t v = q[i];
            if ((v >> 36) != 1) continue;  // 0x10_0000_0000..0x1F_FFFF_FFFF
            for (int k = 0; k < kRefTextCount; ++k)
                if (targets[k] && v == targets[k]) hits.push_back({reinterpret_cast<const unsigned char*>(q + i), k});
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

DWORD WINAPI refs11Thread(LPVOID) {
    Worker worker;
    const unsigned char* found[kRefTextCount] = {};
    auto p = reinterpret_cast<unsigned char*>(0x1800000000ull);
    MEMORY_BASIC_INFORMATION mbi;
    while (VirtualQuery(p, &mbi, sizeof mbi) && reinterpret_cast<uintptr_t>(p) < 0x1900000000ull && !g_stopWork) {
        unsigned char* next = static_cast<unsigned char*>(mbi.BaseAddress) + mbi.RegionSize;
        bool ok = mbi.State == MEM_COMMIT &&
                  !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE)) &&
                  (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY));
        if (ok) refTextInRegion(mbi, found);
        if (next <= p) break;
        p = next;
    }
    uint64_t targets[kRefTextCount] = {};
    for (int k = 0; k < kRefTextCount; ++k) {
        targets[k] = reinterpret_cast<uint64_t>(found[k]);
        logf("refs11: \"%s\" at %p", kRefText[k], static_cast<const void*>(found[k]));
    }
    std::vector<RefHit> hits;
    p = reinterpret_cast<unsigned char*>(0x10000ull);
    while (VirtualQuery(p, &mbi, sizeof mbi) && reinterpret_cast<uintptr_t>(p) < 0x7FF000000000ull && !g_stopWork) {
        unsigned char* next = static_cast<unsigned char*>(mbi.BaseAddress) + mbi.RegionSize;
        bool ok = mbi.State == MEM_COMMIT && mbi.AllocationBase != g_module &&
                  !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE)) &&
                  (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY));
        if (ok) refsInRegion(mbi, targets, hits);
        if (next <= p) break;
        p = next;
    }
    logf("refs11: %zu pointers", hits.size());
    for (auto& h : hits) {
        logf("refs11: \"%s\" from %p", kRefText[h.which], static_cast<const void*>(h.at));
        for (int k = -2; k < 2; ++k) logf("    %+4d %s", k * 48, hexAround(h.at + k * 48, 0, 48).c_str());
    }
    return 0;
}

void refs11Tick() {
    static bool started = false;
    if (g_traceMode != 11 || !g_sitesOk || started || !inRadioVehicle()) return;
    started = true;
    if (HANDLE th = CreateThread(nullptr, 0, refs11Thread, nullptr, 0, nullptr)) CloseHandle(th);
}

void dumpTracks() {
    Radio r;
    if (!findRadio(0, r)) return;
    auto st = *reinterpret_cast<unsigned char**>(r.emitter + 0x1C0);
    if (!st || !readable(st, 0x40)) return;
    logf("tracks: station %d, index field %u", stationNumber(reinterpret_cast<uint64_t>(st)),
         *reinterpret_cast<uint32_t*>(st + 0x14));
    for (int k = 0; k < 4; ++k) {
        auto tr = *reinterpret_cast<unsigned char**>(st + 0x20 + 8 * k);
        logf("tracks: slot %d -> %p", k, static_cast<void*>(tr));
        if (!tr) continue;
        for (int off = 0; off < 0x100; off += 0x40) logf("    tr+%03X %s", off, hexAround(tr + off, 0, 0x40).c_str());
        for (int off = 0; off < 0x100; off += 4) {
            uint32_t v;
            if (!safeCopy(&v, tr + off, 4) || v < 0x10000) continue;
            std::string t = lookupText(v);
            if (!t.empty()) logf("    tr+%03X key %08X = \"%s\"", off, v, t.c_str());
        }
    }
}

void solveTick() {
    static bool started = false;
    static DWORD tracksAt = 0;
    if (g_traceMode != 4 || !g_sitesOk) return;
    if (!started && inRadioVehicle()) {
        started = true;
        int count = AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS();
        for (int i = 0; i < count && i < 64; ++i)
            g_scanKeys.push_back(static_cast<uint32_t>(AUDIO::GET_RADIO_STATION_NAME(i)));
        if (HANDLE t = CreateThread(nullptr, 0, solveThread, nullptr, 0, nullptr)) CloseHandle(t);
        tracksAt = GetTickCount() + 40000;
    }
    if (tracksAt && GetTickCount() > tracksAt) {
        tracksAt = 0;
        dumpTracks();
    }
}

// ---- mouse capture -----------------------------------------------------------------------------------------

LRESULT CALLBACK mouseProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && g_capture.load()) {
        if (wp == WM_MOUSEMOVE) {
            auto* m = reinterpret_cast<MSLLHOOKSTRUCT*>(lp);
            POINT cur;
            if (GetCursorPos(&cur)) {
                g_dx += m->pt.x - cur.x;
                g_dy += m->pt.y - cur.y;
            }
            return 1;  // the cursor stays put; holdCamera keeps the move from the camera
        }
        if (wp == WM_MOUSEWHEEL && g_scroll.load()) {
            const short turn = static_cast<short>(HIWORD(reinterpret_cast<MSLLHOOKSTRUCT*>(lp)->mouseData));
            if (turn) g_scrolled = turn < 0 ? 1 : -1;
            return 1;
        }
        if ((wp == WM_LBUTTONDOWN || wp == WM_RBUTTONDOWN) && g_podKeys.load()) {
            const int b = wp == WM_RBUTTONDOWN;
            g_button[b] = true;
            ++g_clicks[b];
            return 1;
        }
    }
    // the release of a press the game never saw, also after the wheel has closed
    if (code == HC_ACTION && (wp == WM_LBUTTONUP || wp == WM_RBUTTONUP) && g_button[wp == WM_RBUTTONUP].exchange(false)) return 1;
    return CallNextHookEx(g_hook, code, wp, lp);
}

// This process's window has the focus.
bool gameInFront() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

// Space, Shift and Ctrl on the On Demand page, taken before Windows hands them to anyone. blockGameKey alone isn't
// enough: vodka also notes keys from its window's WM_KEYDOWN.
LRESULT CALLBACK keyProc(int code, WPARAM wp, LPARAM lp) {
    static const struct { DWORD vk; std::atomic<int>* presses; } keys[] = {
        {VK_SPACE, &g_spaces},    {VK_LSHIFT, &g_shifts}, {VK_RSHIFT, &g_shifts},
        {VK_LCONTROL, &g_ctrls}, {VK_RCONTROL, &g_ctrls},
    };
    static bool down[5], ours[5];  // held; its press was kept from the game
    if (code == HC_ACTION) {
        const DWORD vk = reinterpret_cast<KBDLLHOOKSTRUCT*>(lp)->vkCode;
        for (int i = 0; i < 5; ++i) {
            if (keys[i].vk != vk) continue;
            if (wp == WM_KEYUP || wp == WM_SYSKEYUP) {
                // the game gets the release of every press it saw, and of no other, also after the wheel has closed
                const bool keep = ours[i];
                down[i] = ours[i] = false;
                if (keep) return 1;
                break;
            }
            const bool page = g_podKeys.load() && gameInFront();
            if (!down[i] && page) {  // a key already held when the page comes up (the handbrake) isn't a press
                ours[i] = true;
                ++*keys[i].presses;
            }
            down[i] = true;
            if (ours[i] || page) return 1;
        }
    }
    return CallNextHookEx(g_keyHook, code, wp, lp);
}

DWORD WINAPI hookThread(LPVOID) {
    MSG msg;
    PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);  // make the queue before anyone posts to it
    g_hookThreadId = GetCurrentThreadId();
    // The exe as the module: given this DLL, Windows would load a second copy of it by the path that ViceHook
    // reports for its temp copy (the mods folder), and run it beside the first.
    g_hook = SetWindowsHookExW(WH_MOUSE_LL, mouseProc, GetModuleHandleW(nullptr), 0);
    g_keyHook = SetWindowsHookExW(WH_KEYBOARD_LL, keyProc, GetModuleHandleW(nullptr), 0);
    if (!g_keyHook) logf("no keyboard hook (error %lu): Space, Shift and Ctrl won't work on the On Demand page", GetLastError());
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (g_hook) UnhookWindowsHookEx(g_hook);
    if (g_keyHook) UnhookWindowsHookEx(g_keyHook);
    g_hook = g_keyHook = nullptr;
    return 0;
}

void stopHookThread() {
    g_capture = false;
    if (DWORD id = g_hookThreadId.exchange(0)) PostThreadMessageW(id, WM_QUIT, 0, 0);
    if (g_hookThread) {
        WaitForSingleObject(g_hookThread, 2000);
        CloseHandle(g_hookThread);
        g_hookThread = nullptr;
    }
}

// Runs on the script thread before a hot reload unloads the plugin, outside the loader lock.
void slowDown(bool on);
void stopFilter();
void podSave();

void onUnload() {
    podSave();
    slowDown(false);
    stopFilter();
    g_stopWork = true;
    for (int i = 0; i < 400 && g_workers.load(); ++i) Sleep(25);
    traceStop();
    releaseCamera();
    stopHookThread();
}

// ---- keyboard ----------------------------------------------------------------------------------------------

void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL, BOOL isUpNow) {
    if (static_cast<int>(key) == g_key) g_keyDown = !isUpNow;
}

// ---- the wheel ---------------------------------------------------------------------------------------------

struct Slot {
    int station;  // index, or kOff
    std::string label;
    int logo = -1;  // texture, or -1: none, its number is shown
    int show = -1;  // On Demand: index into kShowNumber
    std::string file{};  // the logo's name, for RingColor=logo
};

float g_num[kNumbers];  // percentages as 0..1, FadeTime in milliseconds, SkipLength in seconds
uint32_t g_ringRgb = 0x2B70C2, g_textRgb = 0xFFFFFF;  // RingColor, TextColor
bool g_ringLogo = false;  // RingColor=logo
WheelFont g_font;  // Font
bool g_slowed = false;  // the game runs at GameSpeed, not 1
int g_texBadge = -1, g_texOff = -1;

float windowAspect() {  // width / height of the game window
    HWND w = GetForegroundWindow();
    RECT r;
    if (w && GetClientRect(w, &r) && r.bottom > 0 && r.right > 0) return float(r.right) / float(r.bottom);
    return 16.0f / 9.0f;
}

// ---- the game's own text ----------------------------------------------------------------------------------------
// The radio list's text objects carry a table id (+0x20, the same for every label seen) and a text hash (+0x28,
// for a station the hash GET_RADIO_STATION_NAME returns). rva 0xC3F5D0(&copy, hash, &table) finds the text
// source under the text lock; its vtable[1](source, 0, &result) puts the string at result+0x18.
constexpr uint64_t kTextTable = 0x000003C4DB982272ull;
constexpr uint64_t kNoTable = 0xFFFFFFFF00000000ull;  // the lookup then searches all loaded tables
constexpr uint32_t kTurnOffText = 0x9D0E24FD;  // "Turn Off" in the radio list
using TextSourceFn = void* (*)(uint64_t*, uint32_t, uint64_t*);
using TextGetFn = bool (*)(void*, uint8_t, void*);

bool textSiteOk() {
    static int ok = -1;
    if (ok < 0) {
        static const unsigned char a[] = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x4C, 0x8D, 0x35};
        static const unsigned char b[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53};
        // Another mod's hook on the inner lookup (VISE's text hook, a jmp at its start) is fine: the game's own
        // calls go through it too, and its answers (such as GTA6 Custom Radio's names) are what we want.
        const unsigned char* inner = g_base + 0x37580D0;
        const bool hooked = (inner[0] == 0xFF && inner[1] == 0x25) || inner[0] == 0xE9;
        ok = memcmp(g_base + 0xC3F5D0, a, sizeof a) == 0 && (hooked || memcmp(inner, b, sizeof b) == 0);
        if (ok && hooked) logf("text lookup is hooked by another mod (VISE?); going through its hook");
        if (!ok) logf("text lookup code isn't the expected one; using plain station labels");
    }
    return ok == 1;
}

// anyTable: search every loaded text table (song texts are in their own one) instead of the main one.
bool gameTextRaw(uint32_t hash, char* out, size_t n, bool anyTable = false) {
    __try {
        uint64_t table = kTextTable, copy = anyTable ? kNoTable : kTextTable;
        void* src = reinterpret_cast<TextSourceFn>(g_base + 0xC3F5D0)(&copy, hash, anyTable ? nullptr : &table);
        if (!src) return false;
        alignas(16) unsigned char result[0x20] = {};
        auto get = reinterpret_cast<TextGetFn>((*reinterpret_cast<void***>(src))[1]);
        if (!get(src, 0, result)) return false;
        const char* t = *reinterpret_cast<const char**>(result + 0x18);
        if (!t) return false;
        size_t i = 0;
        for (; i + 1 < n && t[i]; ++i) out[i] = t[i];
        out[i] = 0;
        return i > 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Looked up once per hash on the script thread; "" when the game has no text for it.
std::string gameText(uint32_t hash) {
    static std::vector<std::pair<uint32_t, std::string>> cache;
    for (auto& c : cache)
        if (c.first == hash) return c.second;
    std::string text;
    char buf[128];
    if (textSiteOk() && gameTextRaw(hash, buf, sizeof buf)) {
        for (char* q = buf; *q; ++q)
            if (static_cast<unsigned char>(*q) < 0x20) *q = ' ';
        text = buf;
        if (text.find('~') != std::string::npos) text.clear();  // a format string, not a label
    }
    logf("text %08X = \"%s\"", hash, text.c_str());
    cache.push_back({hash, text});
    return text;
}

// ---- the song a station is playing ------------------------------------------------------------------------------
// As the game's radio list does it (rva 0x4C0BBD0 title, 0x4C0BD00 artist): rva 0x5103000(station) is the track
// now playing, rva 0x2462C30(track) its text number at the current play position (0 or 1: none), and the texts
// are the hashes of "<number>S" (title) and "<number>A" (artist). Talk shows have only one of the two.
struct Song {
    std::string title, artist;
};

bool songSiteOk() {
    static int ok = -1;
    if (ok < 0) {
        static const unsigned char a[] = {0xE9, 0x2B, 0x00, 0x00, 0x00};
        static const unsigned char b[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC,
                                          0x28, 0x48, 0x8D, 0xB1, 0x58, 0x01, 0x00, 0x00};
        static const unsigned char c[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x01,
                                          0x48, 0x89, 0xCE, 0xFF, 0x90, 0x88, 0x00, 0x00, 0x00};
        ok = memcmp(g_base + 0x5103000, a, sizeof a) == 0 && memcmp(g_base + 0x5103080, b, sizeof b) == 0 &&
             memcmp(g_base + 0x2462C30, c, sizeof c) == 0;
        if (!ok) logf("current song code isn't the expected one; no track info");
    }
    return ok == 1;
}

uint32_t songNumber(void* station) {
    __try {
        void* track = reinterpret_cast<void* (*)(void*)>(g_base + 0x5103000)(station);
        return track ? reinterpret_cast<uint32_t (*)(void*)>(g_base + 0x2462C30)(track) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

uint32_t textHash(const std::string& s) {
    uint32_t h = 0;
    for (char ch : s) {
        h += static_cast<unsigned char>(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}

// Capitals, accented letters included, as the game's radio list shows song texts.
std::string upper(const char* utf8) {
    wchar_t w[256];
    char out[768];
    if (!MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w, 256)) return utf8;
    CharUpperW(w);
    if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, out, sizeof out, nullptr, nullptr)) return utf8;
    return out;
}

// Looked up again every quarter second, or at once for another station.
// The Custom station of kunaiss's GTA6 Custom Radio (github.com/kunaiss/GTA-6-Custom-Radio-Station, a VISE plugin):
// a copy of a station it appends to the wheel's list, its asset carrying joaat("VIP_RADIO_CUSTOM") (wheel_inject.cpp).
constexpr uint32_t kCustomStation = 0xF60CF1EA;

bool isCustom(int station) {
    unsigned char* g = g_sitesOk ? audioGlobal() : nullptr;
    if (!g || station < 0) return false;
    const uint32_t count = (std::min)(*reinterpret_cast<uint32_t*>(g + 0x840), 0x100u);
    if (static_cast<uint32_t>(station) >= count) return false;
    auto st = *reinterpret_cast<unsigned char**>(g + 0x40 + 8 * static_cast<size_t>(station));
    if (!st || !readable(st, 0x400)) return false;
    auto def = *reinterpret_cast<unsigned char**>(st + 0x360);
    return def && readable(def, 12) && *reinterpret_cast<uint32_t*>(def + 8) == kCustomStation;
}

// Custom has no game track. The mod answers the game's song and artist lines of the vehicle playing it (natives
// 2698153DBC2B0B9A and 4561E0BA4D1CE9CA, rva 0x4BF3A10 / 0x4BF39B0, its song_hook.cpp) with labels of its own, and
// their text with the playing file's title and artist (text_hook.cpp). Without a vehicle there is nothing to ask.
Song customSong() {
    Song s;
    const Entity veh = PED::GET_VEHICLE_PED_IS_USING(PLAYER::PLAYER_PED_ID(), false);
    if (veh.a == 0 && veh.b == 0) return s;
    char buf[256];
    const uint32_t title = static_cast<uint32_t>(vh::invoke<int>(0x2698153DBC2B0B9Aull, veh));
    const uint32_t artist = static_cast<uint32_t>(vh::invoke<int>(0x4561E0BA4D1CE9CAull, veh));
    if (title && gameTextRaw(title, buf, sizeof buf, true)) s.title = buf;
    if (artist && gameTextRaw(artist, buf, sizeof buf, true)) s.artist = buf;
    return s;
}

const Song& songOn(int station) {
    static Song song;
    static int last = -2;
    static uint32_t lastNumber = 0;
    static ULONGLONG next = 0;
    ULONGLONG now = GetTickCount64();
    if (station == last && now < next) return song;
    next = now + 250;
    if (isCustom(station)) {
        // The natives answer for whatever the vehicle plays: another station's song unless it's on Custom.
        Song s = heardStation() == station ? customSong() : Song{};
        if (station != last || s.title != song.title || s.artist != song.artist)
            logf("song: station %d (Custom) \"%s\" / \"%s\"", station + 1, s.title.c_str(), s.artist.c_str());
        last = station;
        lastNumber = 0;
        song = std::move(s);
        return song;
    }
    uint32_t number = 0;
    Radio r;
    if (g_sitesOk && station != kOff && songSiteOk() && textSiteOk() && findRadio(station, r) && r.station)
        number = songNumber(r.station);
    if (station == last && number == lastNumber) return song;
    last = station;
    lastNumber = number;
    song = Song{};
    if (number > 1) {
        char buf[256];
        std::string n = std::to_string(number);
        if (gameTextRaw(textHash(n + "S"), buf, sizeof buf, true)) song.title = buf;
        if (gameTextRaw(textHash(n + "A"), buf, sizeof buf, true)) song.artist = buf;
    }
    logf("song: station %d number %u \"%s\" / \"%s\"", station + 1, number, song.title.c_str(), song.artist.c_str());
    return song;
}

// ---- On Demand -----------------------------------------------------------------------------------------------------
// See ondemand.h. The natives used have no names in the list; their code, build 1.0.2.1:
//   B48309D0B2155BB0(station, list, now, front)  rva 0x2460D90: queue a track list; now: drop what plays
//   B5F36A8274590B89(station, seconds)           rva 0x2460B30: go to a position in the current track. It adds the
//                                                distance to the station's +0x3A8, which its next update takes
//   9F04FC8DDB7DC4CA, BD161DCEA2827A85(station)  position and length of the current track, in seconds
//   82C12348BE8EF532(station)                    the current track's name hash
//   F1FD815062F68265(station, list)              for this station: the episode isn't released yet
// Switching the radio off pauses the episode: this station's clock only runs while it is heard.

// The station's index in the audio global's list, or -1.
int podStation() {
    static int at = -1;
    unsigned char* g = g_sitesOk ? audioGlobal() : nullptr;
    if (!g) return -1;
    const uint32_t count = (std::min)(*reinterpret_cast<uint32_t*>(g + 0x840), 0x100u);
    auto is = [&](uint32_t i) {
        auto st = *reinterpret_cast<unsigned char**>(g + 0x40 + 8 * static_cast<size_t>(i));
        if (!st || !readable(st, 0x400)) return false;
        auto def = *reinterpret_cast<unsigned char**>(st + 0x360);
        return def && readable(def, 12) && *reinterpret_cast<uint32_t*>(def + 8) == kPodStation;
    };
    if (at >= 0 && static_cast<uint32_t>(at) < count && is(at)) return at;
    static ULONGLONG next = 0;  // all of them are only gone through now and then
    const ULONGLONG now = GetTickCount64();
    if (now < next) return at = -1;
    next = now + 2000;
    at = -1;
    for (uint32_t i = 0; i < count && at < 0; ++i)
        if (is(i)) at = static_cast<int>(i);
    return at;
}

bool podsOk() {
    static int ok = -1;
    if (ok < 0 && g_base) {
        static const Site sites[] = {
            {0x4C10370, {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x89, 0xD5, 0x89, 0xCA, 0x48, 0x8B, 0x0D, 0x73, 0xCA, 0xF4, 0x05, 0x44, 0x89, 0xCB}},
            {0x2460D90, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0xC8, 0x00, 0x00, 0x00, 0xC5, 0xF8, 0x29, 0xBC, 0x24, 0xB0, 0x00, 0x00, 0x00, 0xC5, 0xF8, 0x29, 0xB4}},
            {0x4C02A60, {0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20, 0x89, 0xCA, 0x48, 0x8B, 0x0D, 0x85, 0xA3, 0xF5, 0x05, 0xC5, 0xF8, 0x28, 0xF1, 0xE8}},
            {0x2460B30, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20, 0xC5, 0xF9, 0x28, 0xF1, 0x48, 0x89, 0xCE, 0xE8, 0xE8, 0x3A, 0xC1, 0xFD}},
            {0x243D2D0, {0x8A, 0x81, 0x50, 0x06, 0x00, 0x00, 0x84, 0xC0, 0x75, 0x10, 0xC5, 0xF3, 0x58, 0x81, 0xA8, 0x03, 0x00, 0x00, 0xC5, 0xFB, 0x11, 0x81, 0xA8, 0x03, 0x00, 0x00}},
            {0x4C06480, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x89, 0xD6, 0x89, 0xCA, 0x48, 0x8B, 0x0D, 0x68, 0x69, 0xF5, 0x05}},
            {0x51C3BB0, {0x48, 0x85, 0xC9, 0x74, 0x0B, 0x81, 0x79, 0x08, 0x26, 0x8C, 0x54, 0x48, 0x0F, 0x94, 0xC0, 0xC3}},
            {0x4C08F20, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCE, 0x48, 0x8B, 0x0D, 0xC8, 0x3E, 0xF5, 0x05}},
            {0x4C08F70, {0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20, 0x89, 0xCA, 0x48, 0x8B, 0x0D, 0x75}},
            {0x4C08E80, {0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20, 0x89, 0xCA, 0x48, 0x8B, 0x0D, 0x65}},
        };
        ok = 1;
        for (auto& s : sites)
            if (!readable(g_base + s.rva, s.code.size()) || memcmp(g_base + s.rva, s.code.data(), s.code.size()) != 0) ok = 0;
        if (!ok) logf("the podcast code isn't the expected one; no On Demand page");
    }
    return ok == 1 && podStation() >= 0;
}

struct PodMem {
    float at = 0, len = 0;  // where it was left, how long it is (0: not known until it has been loaded)
    bool done = false;      // heard to the end once
    bool live = false;      // played since the game started, so the game knows its place
    std::string saved{};    // as it is in podcasts.ini
} g_podMem[kEpisodes];
int g_podPick[kShows] = {-1, -1, -1, -1, -1};  // the episode chosen of each show
struct {
    int ep = -1;  // -1: none
    float to = 0;
    ULONGLONG sent = 0;  // 0: waits for that episode to play
    ULONGLONG asked = 0;
} g_podSeek;
int g_podAsked = -1;  // the episode last started here, taken as current until the game has loaded it
ULONGLONG g_podAskedAt = 0;

struct PodNow {
    int ep = -1;  // the one loaded, playing or paused
    bool playing = false;
    float at = 0, len = 0;
};

PodNow podNow() {
    PodNow p;
    if (!podsOk()) return p;
    const uint32_t sound = static_cast<uint32_t>(vh::invoke<int>(0x82C12348BE8EF532ull, static_cast<int>(kPodStation)));
    for (int i = 0; sound && i < kEpisodes; ++i)
        if (kEpisode[i].sound == sound) p.ep = i;
    p.playing = heardStation() == podStation();
    if (p.ep >= 0) {
        p.at = vh::invoke<float>(0x9F04FC8DDB7DC4CAull, static_cast<int>(kPodStation));
        p.len = vh::invoke<float>(0xBD161DCEA2827A85ull, static_cast<int>(kPodStation));
        if (!(p.at >= 0 && p.at < 1e6f)) p.at = 0;
        if (!(p.len >= 0 && p.len < 1e6f)) p.len = 0;
    }
    // loaded by the game but not heard yet: its place is the one kept from last time
    if (p.ep >= 0 && !p.playing && !g_podMem[p.ep].live && g_podMem[p.ep].at > 0) p.at = g_podMem[p.ep].at;
    if (g_podAsked >= 0 && (p.ep == g_podAsked || GetTickCount64() - g_podAskedAt > 4000)) g_podAsked = -1;
    if (g_podAsked >= 0) p = {g_podAsked, true, g_podMem[g_podAsked].at, g_podMem[g_podAsked].len};
    return p;
}

// RadioWheel\podcasts.ini: [Episodes] number=place length finished, [Shows] number=the episode last played.
std::string podFile() { return g_dir + "RadioWheel\\podcasts.ini"; }

void podRestore() {
    if (!g_on[kRemember]) return;
    char b[96];
    for (int i = 0; i < kEpisodes; ++i) {
        PodMem& m = g_podMem[i];
        float at = 0, len = 0;
        int done = 0;
        GetPrivateProfileStringA("Episodes", std::to_string(kEpisode[i].number).c_str(), "", b, sizeof b, podFile().c_str());
        if (sscanf(b, "%f %f %d", &at, &len, &done) != 3 || !(len > 0 && len < 1e6f) || !(at >= 0 && at < len)) continue;
        m.at = at;
        m.len = len;
        m.done = done != 0;
        m.saved = b;
    }
    for (int s = 0; s < kShows; ++s) {
        const int number = static_cast<int>(GetPrivateProfileIntA("Shows", std::to_string(kShowNumber[s]).c_str(), 0, podFile().c_str()));
        for (int i = 0; i < kEpisodes; ++i)
            if (kEpisode[i].number == number && number / 1000 == kShowNumber[s]) g_podPick[s] = i;
    }
}

void podSave() {
    if (!g_on[kRemember]) return;
    for (int i = 0; i < kEpisodes; ++i) {
        PodMem& m = g_podMem[i];
        if (m.len <= 0) continue;
        char b[96];
        snprintf(b, sizeof b, "%.0f %.0f %d", m.at, m.len, m.done ? 1 : 0);
        if (m.saved == b) continue;
        m.saved = b;
        WritePrivateProfileStringA("Episodes", std::to_string(kEpisode[i].number).c_str(), b, podFile().c_str());
    }
}

// Keeps each episode's place, and takes a skip to the game. Each frame; looks ten times a second.
void podTick() {
    static ULONGLONG next = 0;
    const ULONGLONG now = GetTickCount64();
    if (now < next) return;
    next = now + 100;
    const PodNow p = podNow();
    static ULONGLONG saveAt = 0;
    static bool played = false;
    if (now >= saveAt || (played && !p.playing)) {  // every ten seconds, and when it stops
        saveAt = now + 10000;
        podSave();
    }
    played = p.playing;
    if (p.ep < 0 || g_podAsked >= 0) return;
    static int told = -1;
    if (told != p.ep && p.len > 0) {
        told = p.ep;
        logf("podcast: episode %d, %.0f of %.0f s, %s", kEpisode[p.ep].number, p.at, p.len, p.playing ? "playing" : "paused");
    }
    PodMem& m = g_podMem[p.ep];
    if (p.len > 0) m.len = p.len;
    // started by the game, not by the wheel, for the first time since the game came up: on from where it was left
    if (g_on[kRemember] && p.playing && !m.live && g_podSeek.ep != p.ep && p.at < 5 && m.at > 30) g_podSeek = {p.ep, m.at, 0, now};
    static int last = -1;
    if (g_on[kRemember] && p.playing && last != p.ep) {
        last = p.ep;
        WritePrivateProfileStringA("Shows", std::to_string(kEpisode[p.ep].number / 1000).c_str(),
                                   std::to_string(kEpisode[p.ep].number).c_str(), podFile().c_str());
    }
    if (g_podSeek.ep == p.ep) {
        Radio r;
        if (g_podSeek.sent) {
            const bool there = std::fabs(p.at - g_podSeek.to) < 3;
            if (there || now - g_podSeek.sent > 2000) {
                if (!there) logf("podcast: went to %.0f s, the game says %.0f s", g_podSeek.to, p.at);
                g_podSeek.ep = -1;
            }
        } else if (p.playing && p.len > 0 && findRadio(podStation(), r) &&
                   *reinterpret_cast<double*>(r.station + 0x3A8) == 0) {  // the last skip has been taken
            const float to = (std::min)(g_podSeek.to, (std::max)(p.len - 2, 0.0f));
            if (vh::invoke<BOOL>(0xB5F36A8274590B89ull, static_cast<int>(kPodStation), to)) {
                g_podSeek.to = to;
                g_podSeek.sent = now;
            }
        }
        return;
    }
    if (g_podSeek.ep >= 0 && p.playing && now - g_podSeek.asked > 8000) g_podSeek.ep = -1;  // another one plays instead
    if (p.playing) m.live = true;
    if (p.playing && p.len > 60 && p.at > p.len - 30) m.done = true;  // the credits needn't be heard
    m.at = p.len > 0 && p.at > p.len - 5 ? 0 : p.at;  // heard to the end: from the start next time
}

float podAt(int ep, const PodNow& p) {
    if (g_podSeek.ep == ep) return g_podSeek.to;
    return p.ep == ep ? p.at : g_podMem[ep].at;
}

void podSkip(int ep, float seconds) {
    const PodNow p = podNow();
    const float len = p.ep == ep ? p.len : g_podMem[ep].len;
    if (len <= 0) return;  // never loaded: nothing to skip in yet
    const float to = (std::min)((std::max)(podAt(ep, p) + seconds, 0.0f), (std::max)(len - 2, 0.0f));
    if (p.ep == ep) {
        g_podSeek.ep = ep;
        g_podSeek.to = to;
        g_podSeek.sent = 0;
        g_podSeek.asked = GetTickCount64();
    } else {
        g_podMem[ep].at = to;
    }
}

// Makes the episode the one the station plays next. The radio still has to be tuned there.
void podLoad(int ep) {
    if (podNow().ep == ep) {  // goes on where it is, or where it was before the game was closed
        if (!g_podMem[ep].live && g_podMem[ep].at > 5 && g_podSeek.ep != ep) g_podSeek = {ep, g_podMem[ep].at, 0, GetTickCount64()};
        return;
    }
    const int station = static_cast<int>(kPodStation);
    vh::invoke<void>(0xB48309D0B2155BB0ull, station, static_cast<int>(kEpisode[ep].list), TRUE, TRUE);
    logf("podcast: start episode %d at %.0f s", kEpisode[ep].number, g_podMem[ep].at);
    g_podAsked = ep;
    g_podAskedAt = GetTickCount64();
    g_podSeek.ep = -1;
    if (g_podMem[ep].at > 5) {
        g_podSeek.ep = ep;
        g_podSeek.to = g_podMem[ep].at;
        g_podSeek.sent = 0;
        g_podSeek.asked = g_podAskedAt;
    }
}

bool podReleased(int ep) {
    return !vh::invoke<BOOL>(0xF1FD815062F68265ull, static_cast<int>(kPodStation), static_cast<int>(kEpisode[ep].list));
}

std::vector<int> podEpisodes(int show) {  // the released ones
    std::vector<int> v;
    for (int i = 0; i < kEpisodes; ++i)
        if (kEpisode[i].number / 1000 == kShowNumber[show] && podReleased(i)) v.push_back(i);
    return v;
}

std::string podTextOf(int ep, char kind) {  // 'S': the episode's title, 'A': the show's name
    char buf[256];
    if (textSiteOk() && gameTextRaw(textHash(std::to_string(kEpisode[ep].number) + kind), buf, sizeof buf, true)) return buf;
    return kind == 'S' ? "Episode " + std::to_string(kEpisode[ep].number % 1000) : "Podcast";
}

std::string offLabel() {
    std::string t = gameText(kTurnOffText);
    return t.empty() ? "Radio off" : t;
}

std::string stationLabel(int i) {
    int key = AUDIO::GET_RADIO_STATION_NAME(i);
    char hex[16];
    snprintf(hex, sizeof hex, "0x%08X", static_cast<unsigned>(key));
    std::string name = iniGet("Names", hex, "");
    if (!name.empty()) return name;
    name = gameText(static_cast<uint32_t>(key));
    if (!name.empty()) return name;
    if (isCustom(i)) return "Custom";  // the mod names it through its own text label; this is for until it does
    static std::vector<int> logged;
    bool seen = false;
    for (int k : logged) seen |= (k == key);
    if (!seen) {
        logged.push_back(key);
        logf("station %d has name key %s (give it a name under [Names] in RadioWheel.ini)", i, hex);
    }
    return "Station " + std::to_string(i + 1);
}

// How much larger the ring's outer edge is than its hole. At 100 % the hole is 72 and the ring 79.
float ringGrowth() { return 1 + g_num[kRingThickness] * 7 / 72; }

int ringTexture(bool round, uint32_t rgb) {
    if (g_num[kRingThickness] <= 0) return -1;
    static std::map<std::string, int> made;
    char file[64];
    snprintf(file, sizeof file, "RadioWheel\\ring_%s_%06X_%d.png", round ? "round" : "square", rgb,
             static_cast<int>(g_num[kRingThickness] * 100 + 0.5f));
    const auto known = made.find(file);
    if (known != made.end()) return known->second;
    std::string path = g_dir + file;
    const bool there = GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES || writeRing(path, round, rgb, 79 / ringGrowth());
    return made[file] = there ? createTexture(path.c_str()) : -1;
}

uint32_t iniColor(const char* key, const char* name, uint32_t def) {
    std::string color = iniGet("RadioWheel", key, name);
    uint32_t rgb = def;
    if (!ringColor(color, &rgb)) logf("%s=%s is neither a colour name nor RRGGBB; using %s", key, color.c_str(), name);
    return rgb;
}

// Read at the start and whenever RadioWheel.ini changes.
void loadLook() {
    for (int i = 0; i < kSwitches; ++i) {
        const Switch& w = kSwitch[i];
        const std::string v = iniGet("RadioWheel", w.key, "");
        g_on[i] = _stricmp(v.c_str(), w.on) == 0 || (w.def && _stricmp(v.c_str(), w.off) != 0);
    }
    for (int i = 0; i < kNumbers; ++i) {
        const Number& v = kNumber[i];
        const std::string t = iniGet("RadioWheel", v.key, "");
        char* end = nullptr;
        double d = strtod(t.c_str(), &end);
        if (end == t.c_str() || !(d >= -1e6 && d <= 1e6)) d = v.def;
        d = (std::min)((std::max)(d, static_cast<double>(v.min)), static_cast<double>(v.max));
        g_num[i] = static_cast<float>(i == kFadeTime || i == kSkip ? d : d / 100);
    }
    std::string dir = g_dir + "RadioWheel\\";
    g_texBadge = createTexture((dir + (g_on[kRound] ? "badge_round.png" : "badge_square.png")).c_str());
    g_ringLogo = _stricmp(iniGet("RadioWheel", "RingColor", "").c_str(), "logo") == 0;
    g_ringRgb = g_ringLogo ? 0x2B70C2 : iniColor("RingColor", "blue", 0x2B70C2);
    g_textRgb = iniColor("TextColor", "white", 0xFFFFFF);
    const std::string font = iniGet("RadioWheel", "Font", "game");
    if (_stricmp(font.c_str(), "game") == 0) g_font = gameFont(dir);
    else if (!findFont(dir, font, &g_font)) {
        logf("Font=%s is neither a TrueType file in RadioWheel\\fonts nor a font installed in Windows; using the game's", font.c_str());
        g_font = gameFont(dir);
    }
    g_texOff = createTexture((dir + "off.png").c_str());
}

// RadioWheel\logos\<round or square, _bw for black and white>\<name hash>.png (tools/cut_logos.py, grey_logos.py)
int logoFile(const std::string& file) {
    return createTexture((g_dir + "RadioWheel\\logos\\" + (g_on[kRound] ? "round" : "square") + (g_on[kColor] ? "\\" : "_bw\\") + file).c_str());
}
std::string stationFile(int i) {
    if (isCustom(i)) return "custom.png";
    char file[32];
    snprintf(file, sizeof file, "%08x.png", static_cast<unsigned>(AUDIO::GET_RADIO_STATION_NAME(i)));
    return file;
}
// tools/cut_podcasts.py
std::string showFile(int show) { return "pod_" + std::to_string(kShowNumber[show]) + ".png"; }

// The ring's colour on this slot. With RingColor=logo that of its logo, in black and white looks too; RingColor's
// default where there is no logo.
uint32_t ringRgb(const Slot& s) {
    if (!g_ringLogo) return g_ringRgb;
    if (s.station == kOff) return 0xFFFFFF;
    static std::map<std::string, uint32_t> known;
    const auto k = known.find(s.file);
    if (k != known.end()) return k->second;
    uint32_t rgb = g_ringRgb;
    if (!mainColor(g_dir + "RadioWheel\\logos\\round\\" + s.file, &rgb)) mainColor(g_dir + "RadioWheel\\logos\\square\\" + s.file, &rgb);
    return known[s.file] = rgb;
}

// One line of text, its capitals centred on (x, y): in the chosen font, in the game's, or in the overlay's
// own where that can't draw it. size: the em, as a fraction of window height; room: its longest width, likewise.
void wheelText(const std::string& t, float x, float y, float size, float room, float opacity) {
    struct Line {
        TextImage image;
        int tex = -1;
        ULONGLONG tried = 0;
    };
    static std::map<std::string, Line> lines;
    RECT c{};
    HWND w = GetForegroundWindow();
    if (!w || !GetClientRect(w, &c) || c.bottom < 400) c = {0, 0, 1920, 1080};
    const float W = static_cast<float>(c.right), H = static_cast<float>(c.bottom);
    const int em = static_cast<int>(size * H + 0.5f), most = static_cast<int>(room * H);
    const std::string key = std::to_string(em) + "/" + std::to_string(most) + "/" + std::to_string(g_textRgb) +
                            (g_on[kTextOutline] ? "" : "n") + g_font.tag + "/" + t;
    Line& l = lines[key];
    if (l.tex < 0 && (!l.tried || GetTickCount64() - l.tried > 1000)) {  // failed: again a second later
        const std::string dir = g_dir + "RadioWheel\\";
        l.image = renderText(dir, g_font, t, em, most, g_textRgb, g_on[kTextOutline]);
        if (l.image.path.empty() && !g_font.tag.empty())  // a character the chosen font doesn't have
            l.image = renderText(dir, gameFont(dir), t, em, most, g_textRgb, g_on[kTextOutline]);
        if (!l.image.path.empty()) l.tex = createTexture(l.image.path.c_str());
        l.tried = GetTickCount64();
    }
    if (l.tex >= 0) {  // on whole pixels, as it was rendered
        drawImage(l.tex, std::round(x * W - l.image.w / 2.0f) / W, std::round(y * H - l.image.h / 2.0f) / H,
                  l.image.w / W, l.image.h / H, opacity);
        return;
    }
    const float wide = getTextWidth(t.c_str(), size) * W / H;
    if (wide > room) size *= (std::max)(room / wide, 0.5f);
    y -= size * 0.67f;
    const bool dark = (g_textRgb >> 16 & 255) + (g_textRgb >> 8 & 255) + (g_textRgb & 255) < 200;
    const float o = 0.0013f;
    for (int k = 0; k < 4 && g_on[kTextOutline]; ++k)
        drawText(t.c_str(), x + (k & 1 ? o : -o) * H / W, y + (k & 2 ? o : -o), size,
                 (dark ? 0xFFFFFF00 : 0) | static_cast<uint32_t>(0xB0 * opacity), 1);
    drawText(t.c_str(), x, y, size, g_textRgb << 8 | static_cast<uint32_t>(255 * opacity), 1);
}

// After GTA V's wheel: badges straight on the scene, radio off at the bottom, the rest clockwise from there.
// shown: 0..1 while it fades in.
// "01:05" drawn one character at a time, as a whole line would be a new image every second.
void clockText(float seconds, float x, float y, float size, float opacity) {
    char t[16];
    const int s = static_cast<int>((std::max)(seconds, 0.0f));
    if (s >= 3600) snprintf(t, sizeof t, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    else snprintf(t, sizeof t, "%02d:%02d", s / 60, s % 60);
    auto wide = [&](char c) { return size * (c == ':' ? g_font.colon : g_font.digit); };
    float all = 0;
    for (const char* c = t; *c; ++c) all += wide(*c);
    const float aspect = windowAspect();
    float at = x * aspect - all / 2;
    for (const char* c = t; *c; ++c) {
        wheelText(std::string(1, *c), (at + wide(*c) / 2) / aspect, y, size, size, opacity);
        at += wide(*c);
    }
}

// The middle of the wheel on the On Demand page: show, episode, seek bar, buttons.
void podText(const Slot& s, float cx, float cy, float room, float shown, bool pad) {
    const int ep = g_podPick[s.show];
    if (ep < 0) return;
    static std::string title;
    static int titleOf = -1;
    if (titleOf != ep) {
        title = podTextOf(ep, 'S');
        titleOf = ep;
    }
    const PodNow p = podNow();
    const float at = podAt(ep, p), len = p.ep == ep ? p.len : g_podMem[ep].len;
    const bool playing = p.ep == ep && p.playing;
    const std::vector<int> all = podEpisodes(s.show);
    const float size = 0.032f * g_num[kTextSize], step = 0.037f * g_num[kTextSize] * g_num[kTextSpacing];
    const float fine = size * 0.66f, opacity = shown * g_num[kTextOpacity], aspect = windowAspect();

    std::vector<std::string> lines, hints;
    if (g_on[kShowStation]) lines.push_back(g_on[kStationCaps] ? upper(s.label.c_str()) : s.label);
    if (g_on[kShowTitle]) lines.push_back(g_on[kTitleCaps] ? upper(title.c_str()) : title);
    if (g_on[kHints]) {
        if (all.size() > 1) {
            size_t n = 0;
            while (n < all.size() && all[n] != ep) ++n;
            hints.push_back((pad ? "Y: Next Episode (" : "CTRL / SPACE: Episode (") + std::to_string(n + 1) + " of " +
                            std::to_string(all.size()) + ")");
        }
        hints.push_back(std::string(pad ? "X" : "SHIFT") + (playing ? ": Pause" : ": Play") +
                        (len > 0 ? pad ? "     B / A: Skip" : "     RMB / LMB: Skip" : ""));
    }
    if (g_podMem[ep].done) hints.insert(hints.begin(), "Finished");
    const float bar = len > 0 ? step * 1.15f : 0, hint = fine * 1.25f;
    float y = cy - (step * static_cast<float>(lines.size()) + bar + hint * static_cast<float>(hints.size())) / 2 + step / 2;
    for (auto& t : lines) {
        wheelText(t, cx, y, size, room, opacity);
        y += step;
    }
    if (len > 0) {
        const float w = room * 0.52f, h = 0.011f * g_num[kTextSize], line = 0.002f, x = cx - w / 2 / aspect;
        auto tone = [&](uint32_t rgb, float a) { return rgb << 8 | static_cast<uint32_t>(255 * a * opacity); };
        const float done = (std::min)((std::max)(at / len, 0.0f), 1.0f);
        drawRect(x - line / aspect, y - h / 2 - line, (w + 2 * line) / aspect, h + 2 * line, tone(0x000000, 0.75f));
        drawRect(x, y - h / 2, w / aspect, h, tone(0x606060, 0.8f));
        if (done > 0) drawRect(x, y - h / 2, w * done / aspect, h, tone(ringRgb(s), playing ? 1.0f : 0.6f));
        const float side = (w / 2 + size * 1.35f) / aspect;
        clockText(at, cx - side, y, size * 0.85f, opacity);
        clockText(len, cx + side, y, size * 0.85f, opacity);
        y += bar;
    }
    y += (hint - step) / 2;
    for (auto& t : hints) {
        wheelText(t, cx, y, fine, room, opacity * 0.85f);
        y += hint;
    }
}

void drawWheel(const std::vector<Slot>& slots, int sel, float shown, bool pods, bool pad) {
    const float aspect = windowAspect();
    const float cx = g_num[kWheelX], cy = g_num[kWheelY], scale = g_num[kWheelSize];
    const bool round = g_on[kRound];
    // ring radius and badge sizes, as fractions of window height
    const float R = scale * (round ? 0.32f : 0.345f);
    // more stations can be picked up in the game: past 24 the badges shrink to stay clear of each other
    const int n = static_cast<int>(slots.size());
    const float gap = 2 * R / scale * std::sin(kPi / n);
    const float fit = scale * (std::min)(pods ? 1.6f : 1.0f, round ? gap / 0.080f : gap * 0.7071f / 0.0635f);
    const float badgeH = fit * g_num[kUnselectedSize] * (round ? 0.078f : 0.064f);
    const float selH = fit * g_num[kSelectedSize] * (round ? 0.090f : 0.080f);
    auto toX = [&](float hfrac) { return hfrac / aspect; };  // height units -> width units

    drawRect(0, 0, 1, 1, static_cast<uint32_t>(255 * g_num[kDim] * shown));  // the scene a little darker, so the text reads in daylight

    auto badge = [&](int i) {
        float a = kPi / 2 + 2 * kPi * i / n;
        float x = cx + toX(R * std::cos(a)), y = cy + R * std::sin(a);
        bool isSel = i == sel;
        float h = isSel ? selH : badgeH;
        const float opacity = shown * g_num[isSel ? kSelectedOpacity : kUnselectedOpacity];
        auto image = [&](int tex, float size) {
            drawImage(tex, x - toX(size / 2), y - size / 2, toX(size), size, opacity);
        };
        int tex = slots[i].station == kOff ? g_texOff : slots[i].logo;
        if (tex >= 0) {
            image(tex, h);
        } else {
            if (g_texBadge >= 0) image(g_texBadge, h);
            const bool show = slots[i].show >= 0;
            wheelText(slots[i].station == kOff ? "OFF" : show ? slots[i].label : std::to_string(slots[i].station + 1), x, y,
                      h * (show ? 0.2f : 0.36f), h, opacity);
        }
        // the cancel sign is round in both looks
        const int ring = isSel ? ringTexture(round || slots[i].station == kOff, ringRgb(slots[i])) : -1;
        if (ring >= 0) {  // its hole stays the same size, so a thicker one grows outwards
            const float size = (h + 0.010f * fit) * ringGrowth() * 72 / 79;
            drawImage(ring, x - toX(size / 2), y - size / 2, toX(size), size, shown);
        }
    };
    for (int i = 0; i < n; ++i)
        if (i != sel) badge(i);
    badge(sel);  // larger, so over its neighbours

    // the picked station's name, song and artist in the middle, one size, shrunk to fit inside the ring
    const Slot& s = slots[sel];
    if (s.show >= 0) return podText(s, cx, cy, 2 * (R - selH / 2) - 0.03f, shown, pad);
    const Song none;
    const Song& song = s.station == kOff ? none : songOn(s.station);
    std::vector<std::string> lines;
    auto add = [&](const std::string& t, bool caps) {
        if (!t.empty()) lines.push_back(caps ? upper(t.c_str()) : t);
    };
    if (g_on[kShowStation]) add(s.station == kOff ? offLabel() : s.label, g_on[kStationCaps]);
    for (bool artist : {g_on[kArtistFirst], !g_on[kArtistFirst]}) {
        if (artist && g_on[kShowArtist]) add(song.artist, g_on[kArtistCaps]);
        if (!artist && g_on[kShowTitle]) add(song.title, g_on[kTitleCaps]);
    }
    const float step = 0.037f * g_num[kTextSize] * g_num[kTextSpacing], room = 2 * (R - selH / 2) - 0.03f;
    float y = cy - step * (static_cast<float>(lines.size()) - 1) / 2;
    for (auto& t : lines) {
        wheelText(t, cx, y, 0.032f * g_num[kTextSize], room, shown * g_num[kTextOpacity]);
        y += step;
    }
}

// Slow motion while the wheel is open. At 100 % the game's speed is never touched, so it stays as another mod set it.
void slowDown(bool on) {
    const bool want = on && g_num[kGameSpeed] < 0.995f;
    if (want) MISC::SET_TIME_SCALE(g_num[kGameSpeed]);
    else if (g_slowed) MISC::SET_TIME_SCALE(1.0f);
    g_slowed = want;
}

// The game's Focus look over the scene while the wheel is open: its screen effect "player_focusmode" (one of the 642 in
// the table at rva 0xAB76118; FilterEffect in the ini names another). The natives take the joaat of the name. If Focus
// itself is on, its effect is already playing: it is left alone, and not stopped with the wheel.
const Hash kFocusEffect = 0x0CCBB65B;
Hash g_filterOn = 0;  // the effect started here, 0: none
Hash g_filterEnding = 0;  // the effect told to finish here; it plays its ending for about a second

Hash filterEffect() {
    const std::string name = iniGet("RadioWheel", "FilterEffect", "");
    if (name.empty()) return kFocusEffect;
    uint32_t h = 0;
    for (char c : name) {
        h += static_cast<unsigned char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}

// Ends the effect the way Focus ends: the game plays the effect's own ending, then removes it. The native list calls this
// one FORCE_EXPOSURE_READBACK (a guess there); its code at rva 0x3C088B0 queues the effect player's "finish" command (3).
// _ANIMPOSTFX_STOP_STACKHASH_POSTFX and _ANIMPOSTFX_STOP_TAG remove the effect at once instead, and turning its strength
// down makes the colours jump before the brightness follows: a flash.
void stopFilter() {
    if (!g_filterOn) return;
    vh::invoke<void>(0x03A0BBFA38903B3Dull, g_filterOn);
    g_filterEnding = g_filterOn;
    g_filterOn = 0;
}

// Called each frame.
void filterScreen(bool on) {
    static ULONGLONG started = 0;
    static float sent = 1;  // the strength the game has; starting the effect sets it to 1
    if (g_filterEnding && !GRAPHICS::_ANIMPOSTFX_IS_STACKHASH_PLAYING(g_filterEnding)) g_filterEnding = 0;
    if (!on) return stopFilter();
    if (!g_filterOn) {
        const Hash effect = filterEffect();
        // Playing already: Focus itself is on, unless it is the ending of the wheel's last one, which starts over.
        if (effect != g_filterEnding && GRAPHICS::_ANIMPOSTFX_IS_STACKHASH_PLAYING(effect)) return;
        GRAPHICS::_ANIMPOSTFX_PLAY_TAG(effect);
        g_filterOn = effect;
        g_filterEnding = 0;
        started = GetTickCount64();
        sent = 1;
    }
    if (g_num[kFilterStrength] != sent) {
        sent = g_num[kFilterStrength];
        GRAPHICS::_ANIMPOSTFX_SET_STRENGTH(static_cast<int>(g_filterOn), sent);
    }
    static bool told = false;
    if (!told && GetTickCount64() - started > 500) {
        told = true;
        logf("filter: effect %08X %s", static_cast<unsigned>(g_filterOn),
             GRAPHICS::_ANIMPOSTFX_IS_STACKHASH_PLAYING(g_filterOn) ? "plays" : "was started but isn't playing");
    }
}

// The controller's way in: hold LB, then D-pad Left. Alone, LB is the game's weapon wheel and D-pad Left its radio menu,
// so the combo is kept from the game until both are let go, and the right stick until it's back in the middle.
// blockGamePad is a addition to ViceHook (patches/vicehook-block-game-pad.patch); without it the combo is off.
class PadCombo {
public:
    bool held = false;       // the combo is down: the wheel should be open
    VhPad pad{};
    WORD pressed = 0;  // of the wheel's own buttons below, since the last frame

    void tick(bool open, bool pods) {
        static const auto block = reinterpret_cast<void (*)(WORD, BOOL)>(
            GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "blockGamePad"));
        static bool told = false;
        if (!block && !told) logf("this ViceHook.dll has no blockGamePad: LB + D-pad Left is off");
        told = true;
        if (!getPadState(&pad)) pad = {};
        const bool lb = pad.buttons & kLB, left = pad.buttons & kLeft;
        const ULONGLONG now = GetTickCount64();
        if (!lb) armed_ = false;
        else if (!left) armed_ = true;  // LB first: D-pad Left first is the game's own menu
        const bool usable = block && g_on[kPadCombo];
        held = usable && armed_ && left;
        const WORD mine = !open ? 0 : pods ? kSection | kPlay | kNext | kBack | kAhead : held ? kSection : 0;
        pressed = block ? pad.buttons & ~last_ & mine : 0;
        last_ = pad.buttons;
        if (!block) return;
        kept_ = mine | (kept_ & pad.buttons);  // until let go, also after the wheel has closed
        if (open) {
            blocking_ = lb || left;
            closedAt_ = now;
        }
        if (!lb && !left) blocking_ = false;
        // a stick still pushed as the wheel closes would jerk the camera
        if (!open && (std::abs(static_cast<int>(pad.thumbRX)) + std::abs(static_cast<int>(pad.thumbRY)) < 9000 ||
                      now - closedAt_ > 1000))
            closedAt_ = 0;
        WORD buttons = kept_ | (blocking_ ? kLB | kLeft : 0);
        // ahead of the press, so that the game never sees its first frame
        if (usable && armed_ && wheelUsable()) buttons |= kLeft;
        if (buttons || closedAt_) block(buttons, closedAt_ != 0);
    }

    // XINPUT_GAMEPAD_RIGHT_THUMB, _X, _Y, _B, _A
    static constexpr WORD kSection = 0x0080, kPlay = 0x4000, kNext = 0x8000, kBack = 0x2000, kAhead = 0x1000;

private:
    WORD last_ = 0, kept_ = 0;
    static constexpr WORD kLB = 0x0100, kLeft = 0x0004;  // XINPUT_GAMEPAD_LEFT_SHOULDER, _DPAD_LEFT
    bool armed_ = false;
    bool blocking_ = false;
    ULONGLONG closedAt_ = 0;  // last time the wheel was open; 0: the stick is the game's
};

// RadioWheel.ini was saved since the last look (by hand, or by the Menyoo page, menyoo/menu.cpp).
bool settingsChanged() {
    static ULONGLONG next = 0;
    static FILETIME seen{};
    const ULONGLONG now = GetTickCount64();
    if (now < next) return false;
    next = now + 300;
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExA(iniPath().c_str(), GetFileExInfoStandard, &d)) return false;
    const bool first = !seen.dwLowDateTime && !seen.dwHighDateTime;
    const bool changed = CompareFileTime(&d.ftLastWriteTime, &seen) != 0;
    seen = d.ftLastWriteTime;
    return changed && !first;
}

void scriptMain() {
    loadLook();
    g_sitesOk = checkSites();
    podRestore();
    logf("loaded: key 0x%02X, method %s, radio code %s, images %s", g_key,
         g_method == 0 ? "auto" : g_method == 1 ? "none" : "list", g_sitesOk ? "matches 1.0.2.1" : "unknown",
         g_texBadge >= 0 && g_texOff >= 0 ? "found" : "missing");

    bool open = false;
    ULONGLONG opened = 0;
    std::vector<Slot> slots;
    int sel = 0, current = kOff;
    float px = 0, py = 0;
    PadCombo combo;
    bool pods = false;             // the On Demand page is up
    int lastStation = 0;           // picked when the Radio page comes up from On Demand
    bool aimed = false;            // the mouse or stick has chosen since the wheel opened
    int touched = -1;              // the episode whose play or pause button was pressed since the wheel opened
    ULONGLONG skipAt[2] = {0, 0};  // when a held skip button skips again

    // Fills the ring and picks what is playing. False: nothing to show on that page.
    auto page = [&](bool podPage) {
        std::vector<Slot> next{{kOff, offLabel()}};
        size_t pick = 0;
        if (podPage) {
            if (!g_on[kOnDemand] || !podsOk()) return false;
            const PodNow p = podNow();
            for (int i = 0; i < kShows; ++i) {
                const std::vector<int> all = podEpisodes(i);
                if (all.empty()) continue;
                int& ep = g_podPick[i];
                if (std::find(all.begin(), all.end(), ep) == all.end()) ep = all.front();
                if (std::find(all.begin(), all.end(), p.ep) != all.end()) {
                    ep = p.ep;
                    pick = next.size();
                }
                next.push_back({-1, podTextOf(all.front(), 'A'), logoFile(showFile(i)), i, showFile(i)});
            }
            if (next.size() < 2) return false;
            static bool told = false;
            if (!told) {
                told = true;
                for (int i = 0; i < kEpisodes; ++i)
                    logf("podcast %d: %s, \"%s\" / \"%s\"", kEpisode[i].number, podReleased(i) ? "released" : "not yet",
                         podTextOf(i, 'S').c_str(), podTextOf(i, 'A').c_str());
            }
        } else {
            const int count = AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS();
            if (count <= 0 || count >= 64) return false;
            for (int i = 0; i < count; ++i) next.push_back({i, stationLabel(i), logoFile(stationFile(i)), -1, stationFile(i)});
            // from On Demand: the station before it, as "off" would switch the radio off on letting go
            const int want = current == kOff || (current >= 0 && current < count) ? current : lastStation;
            for (size_t i = 0; i < next.size(); ++i)
                if (next[i].station == want) pick = i;
        }
        slots = std::move(next);
        sel = static_cast<int>(pick);
        pods = podPage;
        g_podKeys = podPage;
        // Space held since before: vodka thinks it held until its window hears of a release (blockGameKey does the rest)
        if (podPage && gameInFront()) PostMessageW(GetForegroundWindow(), WM_KEYUP, VK_SPACE, static_cast<LPARAM>(0xC0390001));
        px = py = 0;
        return true;
    };

    for (;;) {
        if (settingsChanged()) {
            const int key = g_key;
            loadSettings();
            loadLook();
            if (g_key != key) g_keyDown = false;  // the old key's release won't be seen
            for (Slot& slot : slots)
                if (slot.station != kOff) slot.logo = logoFile(slot.file);
        }
        combo.tick(open, pods);
        if (g_on[kOnDemand]) podTick();
        if (g_on[kQuickTap] && !open) heardTick();
        bool want = g_keyDown.load() || combo.held;
        if (!open && want) {
            if (wheelUsable()) {
                current = heardStation();
                if (current != kOff && current != podStation()) lastStation = current;
                touched = -1;
                aimed = false;
                if ((current == podStation() && page(true)) || page(false)) {
                    g_scrolled = g_spaces = g_shifts = g_ctrls = 0;
                    g_clicks[0] = g_clicks[1] = 0;
                    g_scroll = g_on[kOnDemand] && podsOk();
                    g_dx = 0;
                    g_dy = 0;
                    g_capture = true;
                    static bool told = false;
                    if (!holdCamera(true) && !told) {
                        told = true;
                        logf("vodka's raw mouse window wasn't found: the mouse may turn the camera while the wheel is open");
                    }
                    open = true;
                    opened = GetTickCount64();
                    static bool foot = false;
                    if (!foot && !inRadioVehicle()) {
                        foot = true;
                        logf("open on foot, station %d", current);
                    }
                }
            }
        }
        if (open) {
            blockGameKey(g_key);
            const int turn = g_scrolled.exchange(0);
            if (turn > 0 && !pods) page(true);
            else if (turn < 0 && pods) page(false);
            else if (combo.pressed & PadCombo::kSection) page(!pods);
            float dx = static_cast<float>(g_dx.exchange(0)), dy = static_cast<float>(g_dy.exchange(0));
            px += dx * g_mouseScale;
            py += dy * g_mouseScale;
            float sx = combo.pad.thumbRX / 32767.0f, sy = -combo.pad.thumbRY / 32767.0f;
            if (sx * sx + sy * sy > 0.35f * 0.35f) {
                px = sx * 100;
                py = sy * 100;
            }
            float len = std::sqrt(px * px + py * py);
            if (len > 100) {
                px = px / len * 100;
                py = py / len * 100;
                len = 100;
            }
            if (len > 35) {
                aimed = true;
                float a = std::atan2(py, px) - kPi / 2;  // 0 at the bottom, clockwise
                if (a < 0) a += 2 * kPi;
                int n = static_cast<int>(slots.size());
                sel = static_cast<int>(std::floor(a / (2 * kPi) * n + 0.5f)) % n;
            }
            if (pods) {
                // those held since before the page came up; keyProc keeps new presses
                for (int vk : {VK_SPACE, VK_SHIFT, VK_LSHIFT, VK_RSHIFT, VK_CONTROL, VK_LCONTROL, VK_RCONTROL}) blockGameKey(vk);
                const int show = slots[sel].show;
                const bool next = g_spaces.exchange(0) > 0 || (combo.pressed & PadCombo::kNext);
                const bool play = g_shifts.exchange(0) > 0 || (combo.pressed & PadCombo::kPlay);
                const bool back = g_ctrls.exchange(0) > 0;
                if (next != back && show >= 0) {
                    const std::vector<int> all = podEpisodes(show);
                    const size_t n = all.size(), at = std::find(all.begin(), all.end(), g_podPick[show]) - all.begin();
                    if (n) g_podPick[show] = at == n ? all.front() : all[(at + (next ? 1 : n - 1)) % n];
                }
                const int ep = show >= 0 ? g_podPick[show] : -1;
                if (play && ep >= 0) {
                    const PodNow p = podNow();
                    Asked a;
                    if (p.playing && p.ep == ep) {
                        g_podAsked = -1;
                        ask(kOff, a);
                    } else {
                        podLoad(ep);
                        ask(podStation(), a);
                    }
                    touched = ep;
                }
                for (int b = 0; b < 2; ++b) {  // left button or A: ahead; right button or B: back
                    const ULONGLONG now = GetTickCount64();
                    const bool press = g_clicks[b].exchange(0) > 0 || (combo.pressed & (b ? PadCombo::kBack : PadCombo::kAhead));
                    const bool hold = g_button[b].load() || (combo.held && combo.pad.buttons & (b ? PadCombo::kBack : PadCombo::kAhead));
                    if (ep < 0 || !(press || (hold && now >= skipAt[b]))) continue;
                    skipAt[b] = now + (press ? 500 : 250);
                    podSkip(ep, b ? -g_num[kSkip] : g_num[kSkip]);
                }
            }
            slowDown(true);
            const float fade = g_num[kFadeTime];
            drawWheel(slots, sel, fade > 0 ? (std::min)((GetTickCount64() - opened) / fade, 1.0f) : 1.0f, pods, combo.held);
            if (!want || !wheelUsable()) {
                g_capture = false;
                g_scroll = false;
                g_podKeys = false;
                holdCamera(false);
                open = false;
                slowDown(false);
                const int show = slots[sel].show, ep = show >= 0 ? g_podPick[show] : -1;
                current = heardStation();  // the play button may have changed it
                // off: back on; else to the station before this one
                const int before = current == kOff || current != g_lastHeard ? g_lastHeard : g_heardBefore;
                if (g_on[kQuickTap] && !want && !aimed && touched < 0 && GetTickCount64() - opened < 250) {
                    if (before != kOff && before != current) {
                        const int loaded = before == podStation() ? podNow().ep : -1;
                        if (loaded >= 0) podLoad(loaded);  // at its place
                        tuneTo(before);
                    }
                } else if (!want && ep >= 0) {
                    const PodNow p = podNow();
                    if (touched != ep && !(p.playing && p.ep == ep)) {
                        podLoad(ep);
                        if (current != podStation()) tuneTo(podStation());
                    }
                } else if (!want && slots[sel].station != current) {
                    tuneTo(slots[sel].station);
                }
                pods = false;
            }
        }
        filterScreen(open && g_on[kFilter]);
        traceTick();
        scanTick();
        solveTick();
        solve5Tick();
        solve6Tick();
        watch7Tick();
        text8Tick();
        songs9Tick();
        watch10Tick();
        refs11Tick();
        WAIT(0);
    }
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        char path[MAX_PATH];
        GetModuleFileNameA(module, path, MAX_PATH);  // the mods folder, not ViceHook's temp copy
        g_dir = path;
        g_dir.resize(g_dir.find_last_of("\\/") + 1);
        loadSettings();
        g_hookThread = CreateThread(nullptr, 0, hookThread, nullptr, 0, nullptr);
        scriptRegister(module, scriptMain);
        keyboardHandlerRegister(onKey);
        unloadHandlerRegister(module, onUnload);
    } else if (reason == DLL_PROCESS_DETACH) {
        // A hot reload already stopped the hook thread in onUnload. Waiting for a thread here, under the
        // loader lock, would deadlock, so on game exit only ask it to stop.
        g_capture = false;
        keyboardHandlerUnregister(onKey);
        scriptUnregister(module);
        if (DWORD id = g_hookThreadId.exchange(0)) PostThreadMessageW(id, WM_QUIT, 0, 0);
    }
    return TRUE;
}
