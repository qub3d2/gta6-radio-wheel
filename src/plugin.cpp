// Radio Wheel: a round radio station selector for GTA VI (build 1.0.2.1) on ViceHook.
//
// Hold the wheel key (Z by default) in a vehicle with a radio. The stations sit on a ring with "Radio off" at
// the top; move the mouse (or the right stick) toward one and let go of the key to tune to it. While the wheel
// is open the mouse is kept from the game, so the camera stays still.
//
// How it switches. Build 1.0.2.1 has no native for it: the game's own radio list goes straight to the engine.
// Each vehicle's radio emitter holds the current station (+0x1C0) and a requested one (+0x1D0); the emitter's
// update (rva 0x2432340) sees them differ, checks the station can take it and retunes, the same path the
// game's list uses. +0x200 asks for the radio on (1) or off (2), copied into +0x3D7 by that same update.
// The plugin asks for the emitter the player hears the way GET_PLAYER_RADIO_STATION_INDEX does (rva 0x4FD4560
// on the audio global found from rva 0x4C083B0: the vehicle's emitter when its radio is on, else the player's
// own) and takes the station
// pointer from the audio global's list (+0x40, count +0x840; GET_RADIO_STATION_NAME's index, rva 0x5335960).
// Every one of those code sites is compared byte for byte with build 1.0.2.1 before anything is read or
// written. If the station doesn't change within a few seconds the old values are written back.
// The first switch that works sets Method=emitter in RadioWheel.ini; one that fails sets Method=none.
//
// Station names: GET_RADIO_STATION_NAME returns a 32-bit key, not text. The wheel shows "Station N" unless
// RadioWheel.ini's [Names] section gives the key a name; the keys are written to RadioWheel.log.

#include "natives.h"

#include <atomic>
#include <cstdarg>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr int kOff = 255;  // GET_PLAYER_RADIO_STATION_INDEX's answer with the radio off

constexpr uint64_t kGetIndex = 0x3F95236C1750883Bull;

HMODULE g_module;
std::string g_dir;  // the folder of RadioWheel.asi, with a trailing backslash

// Settings (RadioWheel.ini)
int g_key = 'Z';
float g_mouseScale = 1.0f;
int g_method = 0;  // 0: not tried yet; 1: doesn't work; 2: emitter works
// Input, shared between the keyboard handler / mouse hook thread and the script fiber
std::atomic<bool> g_keyDown{false};
std::atomic<bool> g_capture{false};
std::atomic<long> g_dx{0}, g_dy{0};
std::atomic<DWORD> g_hookThreadId{0};
HANDLE g_hookThread;
HHOOK g_hook;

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
    int k = keyFromName(iniGet("RadioWheel", "Key", "Z"));
    g_key = k ? k : 'Z';
    g_mouseScale = static_cast<float>(atof(iniGet("RadioWheel", "MouseScale", "1.0").c_str()));
    if (!(g_mouseScale > 0.05f && g_mouseScale < 20.0f)) g_mouseScale = 1.0f;
    std::string m = iniGet("RadioWheel", "Method", "auto");
    g_method = 0;
    if (_stricmp(m.c_str(), "none") == 0) g_method = 1;
    if (_stricmp(m.c_str(), "emitter") == 0) g_method = 2;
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
    // player vehicle radio on?: rax = [audio global]; ecx = [rax+0xFA0]; rdx = [rax+0xFA8]; call lookup;
    // al = [result+0x3D7]
    {0x4C083B0, {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0x3D, 0x4A, 0xF5, 0x05, 0x8B, 0x88, 0xA0, 0x0F, 0x00,
                 0x00, 0x48, 0x8B, 0x90, 0xA8, 0x0F, 0x00, 0x00, 0xE8, 0xE3, 0xC1, 0x3C, 0x00, 0x48, 0x85, 0xC0,
                 0x74, 0x08, 0x8A, 0x80, 0xD7, 0x03, 0x00, 0x00}},
    // the emitter the player hears, the one GET_PLAYER_RADIO_STATION_INDEX reads (+0x1C0): the vehicle's when
    // its radio is on (+0x3D7), otherwise one on the entity at audio global +0xF90 (the player)
    {0x4FD4560, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE, 0x8B, 0x89, 0xA0, 0x0F, 0x00, 0x00, 0x48, 0x8B,
                 0x96, 0xA8, 0x0F, 0x00, 0x00, 0xE8, 0x36, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x09, 0x80,
                 0xB8, 0xD7, 0x03, 0x00, 0x00, 0x00, 0x75, 0x11, 0x48, 0x8B, 0x8E, 0x90, 0x0F, 0x00, 0x00}},
    // the vehicle emitter lookup
    {0x4FD45B0, {0x4C, 0x8B, 0x05, 0x81, 0x28, 0xB8, 0x05, 0xE9, 0x64, 0x00, 0x00, 0x00}},
    // station by index: count at +0x840, pointers at +0x40
    {0x5335960, {0x39, 0x91, 0x40, 0x08, 0x00, 0x00, 0x76, 0x08, 0x89, 0xD0, 0x48, 0x8B, 0x44, 0xC1, 0x40, 0xC3}},
    // emitter update: current +0x1C0 against requested +0x1D0
    {0x2432456, {0x48, 0x8B, 0x86, 0xC0, 0x01, 0x00, 0x00, 0x48, 0x8B, 0xBE, 0xD0, 0x01, 0x00, 0x00}},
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
    unsigned char* vehicle;  // the vehicle's emitter, for the log
    unsigned char* emitter;  // the one the player hears
    unsigned char* station;  // the target station's object; nullptr for "off"
};

// Finds the player vehicle's emitter and the station object for `target`.
bool findRadio(int target, Radio& r) {
    unsigned char* g = audioGlobal();
    if (!g) return false;
    uint32_t handle = *reinterpret_cast<uint32_t*>(g + 0xFA0);
    void* ref = *reinterpret_cast<void**>(g + 0xFA8);
    r.vehicle = reinterpret_cast<LookupFn>(g_base + 0x4FD45B0)(handle, ref);
    r.emitter = reinterpret_cast<HeardFn>(g_base + 0x4FD4560)(g);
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

// Waits up to `ms` for the station to read `want`.
bool waitForStation(int want, DWORD ms) {
    for (DWORD t = 0; t < ms; t += 50) {
        if (stationIndex() == want) return true;
        WAIT(50);
    }
    return stationIndex() == want;
}

void tuneTo(int target) {
    if (g_method == 1) {
        showNotification("Radio Wheel: switching didn't work on this game (see RadioWheel.log)");
        return;
    }
    if (!g_sitesOk) {
        showNotification("Radio Wheel: this game build's radio code isn't the one it knows");
        return;
    }
    Radio r;
    if (!findRadio(target, r)) {
        logf("tune to %d: the vehicle's radio or that station wasn't found", target);
        return;
    }
    auto requested = reinterpret_cast<unsigned char**>(r.emitter + 0x1D0);
    auto onOff = reinterpret_cast<int32_t*>(r.emitter + 0x200);
    unsigned char* oldRequested = *requested;
    int32_t oldOnOff = *onOff;
    int from = stationIndex();
    if (g_method == 0)
        logf("first switch: %d -> %d, heard emitter %p (vehicle's %p), current %p, requested %p, on/off request "
             "%d, on %d, state %d, station object %p",
             from, target, static_cast<void*>(r.emitter), static_cast<void*>(r.vehicle),
             *reinterpret_cast<void**>(r.emitter + 0x1C0), static_cast<void*>(oldRequested), oldOnOff,
             r.emitter[0x3D7], *reinterpret_cast<int32_t*>(r.emitter + 0x38C), static_cast<void*>(r.station));
    if (target == kOff) {
        *onOff = 2;
    } else {
        if (from == kOff) *onOff = 1;
        *requested = r.station;
    }
    if (waitForStation(target, g_method == 2 ? 1500 : 3000)) {
        if (g_method == 0) {
            g_method = 2;
            iniSet("RadioWheel", "Method", "emitter");
            logf("the station is now %d: switching works", target);
            showNotification("Radio Wheel: ready");
        }
        return;
    }
    int now = stationIndex();
    if (now == from) {  // nothing happened: put the fields back
        *requested = oldRequested;
        *onOff = oldOnOff;
    }
    logf("tune to %d: the station reads %d (was %d)%s", target, now, from, now == from ? ", values restored" : "");
    if (g_method == 0 && target != kOff && now == from) {
        g_method = 1;
        iniSet("RadioWheel", "Method", "none");
        showNotification("Radio Wheel: switching didn't work (see RadioWheel.log)");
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
            return 1;  // keep the move from the game: the camera stays put while choosing
        }
    }
    return CallNextHookEx(g_hook, code, wp, lp);
}

DWORD WINAPI hookThread(LPVOID) {
    MSG msg;
    PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);  // make the queue before anyone posts to it
    g_hookThreadId = GetCurrentThreadId();
    // The exe as the module: given this DLL, Windows would load a second copy of it by the path that ViceHook
    // reports for its temp copy (the mods folder), and run it beside the first.
    g_hook = SetWindowsHookExW(WH_MOUSE_LL, mouseProc, GetModuleHandleW(nullptr), 0);
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (g_hook) UnhookWindowsHookEx(g_hook);
    g_hook = nullptr;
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
void onUnload() { stopHookThread(); }

// ---- keyboard ----------------------------------------------------------------------------------------------

void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL, BOOL isUpNow) {
    if (static_cast<int>(key) == g_key) g_keyDown = !isUpNow;
}

// ---- the wheel ---------------------------------------------------------------------------------------------

struct Slot {
    int station;  // index, or kOff
    std::string label;
};

int g_texDisc = -1, g_texSlot = -1, g_texSel = -1;

float windowAspect() {  // width / height of the game window
    HWND w = GetForegroundWindow();
    RECT r;
    if (w && GetClientRect(w, &r) && r.bottom > 0 && r.right > 0) return float(r.right) / float(r.bottom);
    return 16.0f / 9.0f;
}

std::string stationLabel(int i) {
    int key = AUDIO::GET_RADIO_STATION_NAME(i);
    char hex[16];
    snprintf(hex, sizeof hex, "0x%08X", static_cast<unsigned>(key));
    std::string name = iniGet("Names", hex, "");
    if (!name.empty()) return name;
    static std::vector<int> logged;
    bool seen = false;
    for (int k : logged) seen |= (k == key);
    if (!seen) {
        logged.push_back(key);
        logf("station %d has name key %s (give it a name under [Names] in RadioWheel.ini)", i, hex);
    }
    return "Station " + std::to_string(i + 1);
}

void drawWheel(const std::vector<Slot>& slots, int sel, int current) {
    const float aspect = windowAspect();
    const float cy = 0.5f, cx = 0.5f;
    const float R = 0.30f;                   // ring radius, as a fraction of window height
    const float discH = 0.86f;               // disc diameter, fraction of height
    const float badgeH = 0.085f, selH = 0.11f;
    auto toX = [&](float hfrac) { return hfrac / aspect; };  // height units -> width units

    if (g_texDisc >= 0) drawImage(g_texDisc, cx - toX(discH / 2), cy - discH / 2, toX(discH), discH, 1.0f);
    else drawRect(cx - toX(discH / 2), cy - discH / 2, toX(discH), discH, 0x0A0C14C0);

    const int n = static_cast<int>(slots.size());
    for (int i = 0; i < n; ++i) {
        float a = -kPi / 2 + 2 * kPi * i / n;
        float x = cx + toX(R * std::cos(a)), y = cy + R * std::sin(a);
        bool isSel = i == sel;
        float h = isSel ? selH : badgeH;
        int tex = isSel ? g_texSel : g_texSlot;
        if (tex >= 0) drawImage(tex, x - toX(h / 2), y - h / 2, toX(h), h, 1.0f);
        else drawRect(x - toX(h / 2), y - h / 2, toX(h), h, isSel ? 0xFA548CF0 : 0x282E3CD0);
        // short label inside the badge: the station's number, or OFF
        std::string tag = slots[i].station == kOff ? "OFF" : std::to_string(slots[i].station + 1);
        drawText(tag.c_str(), x, y - 0.016f, isSel ? 0.030f : 0.024f, 0xFFFFFFFF, 1);
        if (slots[i].station == current) drawRect(x - toX(0.012f), y + h / 2 + 0.006f, toX(0.024f), 0.005f, 0xFFFFFFC0);
    }
    // the picked station's name in the middle
    const Slot& s = slots[sel];
    std::string name = s.station == kOff ? "Radio off" : s.label;
    drawText(name.c_str(), cx, cy - 0.03f, 0.042f, 0xFFFFFFFF, 1);
    const char* hint = s.station == current ? "playing now" : "release to tune";
    drawText(hint, cx, cy + 0.025f, 0.022f, 0xD0D4E0D0, 1);
}

void scriptMain() {
    std::string assets = g_dir + "RadioWheel\\";
    g_texDisc = createTexture((assets + "disc.png").c_str());
    g_texSlot = createTexture((assets + "slot.png").c_str());
    g_texSel = createTexture((assets + "slot_sel.png").c_str());
    g_sitesOk = checkSites();
    logf("loaded: key 0x%02X, method %s, radio code %s, images %s", g_key,
         g_method == 0 ? "auto" : g_method == 1 ? "none" : "emitter", g_sitesOk ? "matches 1.0.2.1" : "unknown",
         g_texDisc >= 0 ? "found" : "missing");

    bool open = false;
    std::vector<Slot> slots;
    int sel = 0, current = kOff;
    float px = 0, py = 0;

    for (;;) {
        bool want = g_keyDown.load();
        if (!open && want) {
            if (inRadioVehicle()) {
                int count = AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS();
                if (count > 0 && count < 64) {
                    slots.clear();
                    slots.push_back({kOff, "Radio off"});
                    for (int i = 0; i < count; ++i) slots.push_back({i, stationLabel(i)});
                    current = stationIndex();
                    sel = 0;
                    for (size_t i = 0; i < slots.size(); ++i)
                        if (slots[i].station == current) sel = static_cast<int>(i);
                    px = py = 0;
                    g_dx = 0;
                    g_dy = 0;
                    g_capture = true;
                    open = true;
                }
            }
        }
        if (open) {
            blockGameKey(g_key);
            float dx = static_cast<float>(g_dx.exchange(0)), dy = static_cast<float>(g_dy.exchange(0));
            px += dx * g_mouseScale;
            py += dy * g_mouseScale;
            VhPad pad;
            if (getPadState(&pad)) {
                float sx = pad.thumbRX / 32767.0f, sy = -pad.thumbRY / 32767.0f;
                if (sx * sx + sy * sy > 0.35f * 0.35f) {
                    px = sx * 100;
                    py = sy * 100;
                }
            }
            float len = std::sqrt(px * px + py * py);
            if (len > 100) {
                px = px / len * 100;
                py = py / len * 100;
                len = 100;
            }
            if (len > 35) {
                float a = std::atan2(py, px) + kPi / 2;  // 0 at the top, clockwise
                if (a < 0) a += 2 * kPi;
                int n = static_cast<int>(slots.size());
                sel = static_cast<int>(std::floor(a / (2 * kPi) * n + 0.5f)) % n;
            }
            drawWheel(slots, sel, current);
            if (!want || !inRadioVehicle()) {
                g_capture = false;
                open = false;
                if (!want && slots[sel].station != current) tuneTo(slots[sel].station);
            }
        }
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
