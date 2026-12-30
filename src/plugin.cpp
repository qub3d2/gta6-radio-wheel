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
// Scroll up for the favorites. On these two pages a left click (or Y) stars a station, and holding the right button
// (or X) moves it along the ring; the order is kept in RadioWheel\stations.txt, see stations.h.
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

#include "gamepad.h"
#include "padkind.h"
#include "camera.h"
#include "gametext.h"
#include "hints.h"
#include "ondemand.h"
#include "ring.h"
#include "seekbar.h"
#include "wheelshape.h"
#include "lang.h"
#include "settings.h"
#include "stations.h"
#include "radiolink.h"
#include "nowplaying.h"
#include "gamefont.h"
#include "gamelogos.h"
#include "spotify.h"
#include "natives.h"
#include "vehicle.h"

#include <tlhelp32.h>

#include <atomic>
#include <cstdarg>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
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
int g_hintAlign = 1;  // ControlsAlign: -1 left, 0 center, 1 right
float g_mouseScale = 1.0f;
int g_method = 0;  // 0: not tried yet; 1: doesn't work; 2: the request list works
// Input, shared between the keyboard handler / mouse hook thread and the script fiber
std::atomic<bool> g_keyDown{false};
std::atomic<bool> g_capture{false};
std::atomic<long> g_dx{0}, g_dy{0};
std::atomic<bool> g_scroll{false};   // the mouse wheel is ours: it changes between Radio and On Demand
std::atomic<bool> g_podKeys{false};  // the On Demand page is up: its three keys and the two mouse buttons are ours
std::atomic<int> g_scrolled{0};
// The On Demand page's keys (KeyNextEpisode, KeyPrevEpisode, KeyPlayPause) and their presses
enum PodKey { kNextKey, kPrevKey, kPlayKey, kPodKeys };
std::atomic<int> g_podVk[kPodKeys] = {VK_SPACE, VK_CONTROL, VK_SHIFT};
std::atomic<int> g_podPresses[kPodKeys];
std::string g_podKeyName[kPodKeys] = {"SPACE", "CTRL", "SHIFT"};
// The RadioVolume mod's keys, volume up and down (radiovolume.h): 0 while there is nothing for them to do
std::atomic<bool> g_volKeys{false};  // the wheel is up: they are ours
std::atomic<int> g_volVk[2];
std::atomic<int> g_volPresses[2];
std::atomic<bool> g_volHeld[2];

// Marks for the icons in a hint line (hints.h); empty for a key or button that isn't set.
std::string keyIcon(const std::string& name) { return name.empty() ? "" : "{k:" + name + "}"; }
// The controller's prompts. PadStyle: auto (the controller that was used last, padkind.h), xbox, playstation, keyboard.
int g_padStyle = 0;
std::atomic<bool> g_psPad{false};
// Whether the controls show the controller's buttons. PadStyle xbox and playstation: always. keyboard: never.
// auto: while the wheel was opened with the controller.
bool padPrompts(bool padInUse) { return g_padStyle == 1 || g_padStyle == 2 || (g_padStyle == 0 && padInUse); }
std::string padIcon(const std::string& name) {
    if (name.empty()) return "";
    if (g_psPad.load()) {
        static const char* const ps[][2] = {{"A", "Cross"}, {"B", "Circle"}, {"X", "Square"}, {"Y", "Triangle"}, {"LB", "L1"}, {"RB", "R1"}, {"LT", "L2"},
                                            {"RT", "R2"},   {"LS", "L3"},    {"RS", "R3"},    {"Back", "Create"}, {"Start", "Options"}};
        for (auto& p : ps)
            if (_stricmp(name.c_str(), p[0]) == 0) return std::string("{p:") + p[1] + "}";
    }
    return "{p:" + name + "}";
}
std::string mouseIcon(char which) { return std::string("{m:") + which + "}"; }
// A key or a combination of them as another mod's ini names it: LB+RIGHT
std::string comboIcons(bool pad, const std::string& v) {
    std::string out;
    for (size_t a = 0; a < v.size();) {
        size_t b = v.find('+', a + 1);  // a lone + is a key
        if (b == std::string::npos) b = v.size();
        const std::string one = v.substr(a, b - a);
        out += (out.empty() ? "" : " + ") + (pad ? padIcon(one) : keyIcon(one));
        a = b + 1;
    }
    return out;
}
// The controller's buttons (XInput bits): the combo that opens the wheel, then those of the On Demand page
struct PadKeys {
    WORD hold = 0x0100, press = 0x0004;  // LB, then D-pad Left
    WORD next = 0x8000, prev = 0x0200, play = 0x4000, back = 0x2000, ahead = 0x1000, page = 0x0080;  // Y RB X B A RS
    WORD star = 0x8000, move = 0x4000;  // on the radio pages: Y X
    WORD power = 0x2000;  // on the radio pages: the radio on or off, B
    std::string starName = "Y", moveName = "X", powerName = "B";
    std::string name[8] = {"LB", "Left", "Y", "RB", "X", "B", "A", "RS"};
} g_pad;
std::atomic<bool> g_editing{false};  // a radio page is up and can be edited: the two mouse buttons are ours
std::atomic<bool> g_button[2];  // left, right: held, and its press was kept from the game
std::atomic<int> g_clicks[2];
std::atomic<int> g_power{0};        // middle clicks on the open wheel: the radio on or off
std::atomic<bool> g_powerHeld{false};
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
        {"Mouse3", VK_MBUTTON}, {"Mouse4", VK_XBUTTON1}, {"Mouse5", VK_XBUTTON2}, {"Space", VK_SPACE},
        {"Enter", VK_RETURN}, {"Backspace", VK_BACK}, {"Up", VK_UP}, {"Down", VK_DOWN}, {"Left", VK_LEFT},
        {"Right", VK_RIGHT}, {"PageUp", VK_PRIOR}, {"PageDown", VK_NEXT}, {"Home", VK_HOME}, {"End", VK_END},
        {"Delete", VK_DELETE},
    };
    for (auto& n : named)
        if (_stricmp(s.c_str(), n.name) == 0) return n.vk;
    if (s.rfind("0x", 0) == 0) return static_cast<int>(strtol(s.c_str(), nullptr, 16));
    return 0;
}

// A controller button by name (XInput bits), 0 for none or an unknown name.
WORD padFromName(const std::string& s) {
    static const struct { const char* name; WORD bit; } names[] = {
        {"A", 0x1000}, {"B", 0x2000}, {"X", 0x4000}, {"Y", 0x8000}, {"LB", 0x0100}, {"RB", 0x0200}, {"LS", 0x0040},
        {"RS", 0x0080}, {"Back", 0x0020}, {"View", 0x0020}, {"Start", 0x0010}, {"Menu", 0x0010}, {"Up", 0x0001},
        {"Down", 0x0002}, {"Left", 0x0004}, {"Right", 0x0008},
    };
    for (auto& n : names)
        if (_stricmp(s.c_str(), n.name) == 0) return n.bit;
    return 0;
}

// The controller and On Demand keys. Unknown names, and buttons used twice, keep the defaults.
void loadKeys() {
    static const char* const padKeys[8][2] = {{"PadComboHold", "LB"},   {"PadComboPress", "Left"}, {"PadNextEpisode", "Y"},
                                              {"PadPrevEpisode", "RB"}, {"PadPlayPause", "X"},     {"PadSkipBack", "B"},
                                              {"PadSkipAhead", "A"},    {"PadPage", "RS"}};
    PadKeys pad;
    WORD* bits[8] = {&pad.hold, &pad.press, &pad.next, &pad.prev, &pad.play, &pad.back, &pad.ahead, &pad.page};
    WORD used = 0;
    bool ok = true;
    for (int i = 0; i < 8; ++i) {
        std::string v = iniGet("RadioWheel", padKeys[i][0], "");
        if (v.empty()) iniSet("RadioWheel", padKeys[i][0], (v = padKeys[i][1]).c_str());
        const bool none = _stricmp(v.c_str(), "none") == 0 && i >= 2 && i != 7;  // an On Demand button can be left out
        const WORD b = none ? 0 : padFromName(v);
        if (!none && (!b || (used & b))) {
            logf("%s=%s: %s; the controller keeps its default buttons", padKeys[i][0], v.c_str(),
                 b ? "that button is used twice" : "not a button (A, B, X, Y, LB, RB, LS, RS, Back, Start, Up, Down, Left, Right)");
            ok = false;
        }
        used |= b;
        *bits[i] = b;
        pad.name[i] = none ? "" : v;
    }
    g_pad = ok ? pad : PadKeys{};
    // Those of the radio pages can be the same as On Demand's, but not as the combo's or the page button.
    WORD taken = g_pad.hold | g_pad.press | g_pad.page;
    static const char* const editKeys[3][2] = {{"PadFavorite", "Y"}, {"PadMove", "X"}, {"PadPower", "B"}};
    for (int i = 0; i < 3; ++i) {
        std::string v = iniGet("RadioWheel", editKeys[i][0], "");
        if (v.empty()) iniSet("RadioWheel", editKeys[i][0], (v = editKeys[i][1]).c_str());
        WORD b = padFromName(v);
        if (taken & b || (!b && _stricmp(v.c_str(), "none") != 0)) {
            logf("%s=%s: %s; it is off", editKeys[i][0], v.c_str(), b ? "that button is used already" : "not a button");
            b = 0;
        }
        taken |= b;
        (i == 2 ? g_pad.power : i ? g_pad.move : g_pad.star) = b;
        (i == 2 ? g_pad.powerName : i ? g_pad.moveName : g_pad.starName) = b ? v : "";
    }
    static const char* const podKeys[kPodKeys][2] = {{"KeyNextEpisode", "Space"}, {"KeyPrevEpisode", "Ctrl"}, {"KeyPlayPause", "Shift"}};
    int vk[kPodKeys];
    ok = true;
    for (int i = 0; i < kPodKeys; ++i) {
        std::string v = iniGet("RadioWheel", podKeys[i][0], "");
        if (v.empty()) iniSet("RadioWheel", podKeys[i][0], (v = podKeys[i][1]).c_str());
        vk[i] = keyFromName(v);
        bool twice = false;
        for (int k = 0; k < i; ++k) twice |= vk[k] == vk[i];
        if (vk[i] < 8 || twice || vk[i] == g_key) {  // the hook that keeps them from the game only sees the keyboard
            logf("%s=%s: %s; the On Demand page keeps Space, Ctrl and Shift", podKeys[i][0], v.c_str(),
                 vk[i] < 8 ? "not a keyboard key" : "that key is used twice");
            ok = false;
        }
        g_podKeyName[i] = v;
        for (char& c : g_podKeyName[i]) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    }
    static const int defVk[kPodKeys] = {VK_SPACE, VK_CONTROL, VK_SHIFT};
    static const char* const defName[kPodKeys] = {"SPACE", "CTRL", "SHIFT"};
    for (int i = 0; i < kPodKeys; ++i) {
        g_podVk[i] = ok ? vk[i] : defVk[i];
        if (!ok) g_podKeyName[i] = defName[i];
    }
}

// Once, when the plugin starts: where ViceHook.ini doesn't say how the overlay is drawn, in the game's frame it is.
// A line that is there, 0 or 1, is the player's (or the Wheel page's) and stays.
void preferInFrame() {
    const std::string ini = hookIniPath();
    if (ini.empty() || hookInFrame(ini) >= 0) return;
    if (hookInFrameSet(ini, true))
        logf("ViceHook.ini: [overlay] in_frame=1 set, so mods are drawn in the game's own frame from the next start of the game "
             "(the window over the game cost frame rate while the wheel was open). in_frame=0 there turns it off");
    else logf("ViceHook.ini could not be written: mods stay drawn in a window over the game, which costs frame rate while the wheel is open");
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
    if (iniGet("RadioWheel", "TextEffect", "").empty() && !iniGet("RadioWheel", "TextOutline", "").empty())
        iniSet("RadioWheel", "TextEffect", effectFromOutline(iniGet("RadioWheel", "TextOutline", "")));
    for (int i = 0; i < kLookTexts; ++i)
        if (iniGet("RadioWheel", kLookText[i], "").empty()) iniSet("RadioWheel", kLookText[i], kLookTextDef[i]);
    if (iniGet("RadioWheel", "GameFolder", "").empty()) iniSet("RadioWheel", "GameFolder", "auto");  // where the logos are read from
    if (iniGet("RadioWheel", "Language", "").empty()) iniSet("RadioWheel", "Language", "auto");  // of the settings pages
    int k = keyFromName(iniGet("RadioWheel", "Key", "Z"));
    g_key = k ? k : 'Z';
    g_mouseScale = static_cast<float>(atof(iniGet("RadioWheel", "MouseScale", "1.0").c_str()));
    if (!(g_mouseScale > 0.05f && g_mouseScale < 20.0f)) g_mouseScale = 1.0f;
    loadKeys();
    std::string m = iniGet("RadioWheel", "Method", "auto");
    g_method = 0;
    if (_stricmp(m.c_str(), "none") == 0) g_method = 1;
    if (_stricmp(m.c_str(), "list") == 0) g_method = 2;
}

// ---- the player vehicle's radio emitter ---------------------------------------------------------------------

// VirtualQuery measures the whole region around an address, which takes over a millisecond inside the layer's huge
// blocks of game memory: dozens of these checks made the wheel stall the game as it opened. The regions found
// readable are remembered for a second (these blocks stay for the whole session).
bool readable(const void* p, size_t n) {
    struct Known {
        const char* from = nullptr;
        const char* to = nullptr;
        ULONGLONG until = 0;
    };
    thread_local Known known[8];
    thread_local unsigned turn = 0;
    const char* at = static_cast<const char*>(p);
    const ULONGLONG now = GetTickCount64();
    for (Known& k : known) {
        if (at < k.from || at + n > k.to) continue;
        if (now < k.until) return true;
        // Its second is up. Measuring the region again cost the game a hitch of several milliseconds every second,
        // wheel open or not; reading the bytes asked for is a check too, and takes microseconds.
        static const HANDLE self = GetCurrentProcess();
        char probe[4096];
        bool ok = true;
        for (size_t i = 0; ok && i < n; i += sizeof probe) {
            SIZE_T got = 0;
            const SIZE_T want = (std::min)(n - i, sizeof probe);
            ok = ReadProcessMemory(self, at + i, probe, want, &got) && got == want;
        }
        if (!ok) {
            k = {};
            break;  // gone or changed: measured afresh below
        }
        k.until = now + 1000;
        return true;
    }
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(p, &mbi, sizeof mbi) || mbi.State != MEM_COMMIT) return false;
    if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;
    auto end = static_cast<const char*>(mbi.BaseAddress) + mbi.RegionSize;
    if (at + n > end) return false;
    known[turn++ % 8] = {static_cast<const char*>(mbi.BaseAddress), end, now + 1000};
    return true;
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
// The game's own ways to add a request to an emitter's lists (emitter, record, 0), used when a list is still empty. Apart
// from the sites above, so that a game copy where another mod has changed these still switches the usual way.
const Site kAddStation = {0x173BD90, {0x48, 0x83, 0xEC, 0x38, 0x4C, 0x8B, 0x4A, 0x10, 0x48, 0x8D, 0x44, 0x24, 0x20,
                                      0x48, 0x81, 0xC1, 0x90, 0x02, 0x00, 0x00, 0x4C, 0x89, 0x48, 0x10}};
const Site kAddOnOff = {0xFCE150, {0x48, 0x83, 0xEC, 0x38, 0x44, 0x8B, 0x4A, 0x10, 0x48, 0x8D, 0x44, 0x24, 0x20,
                                   0x48, 0x81, 0xC1, 0xB0, 0x02, 0x00, 0x00, 0x44, 0x89, 0x48, 0x10}};
// The audio lock the game's radio natives hold meanwhile, at kAudioLock. kLocking is the start of one of them
// (turn the player's radio on), whose bytes name both the lock and the function that takes it.
constexpr uint32_t kAudioLock = 0xAAD44E0, kTakeLock = 0x4B40;
const Site kLocking = {0x4BFA6D0, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x35, 0x48,
                                   0x8D, 0x3D, 0xFA, 0x9D, 0xED, 0x05, 0x48, 0x89, 0xF9, 0xE8, 0x52, 0xA4, 0x40, 0xFB}};
const Site kFreeLock = {0x4D9DAB0, {0x48, 0x8B, 0x01, 0xFF, 0x49, 0x10, 0x75, 0x2A, 0x49, 0xB8, 0x00, 0x00, 0x00, 0x00,
                                    0xFF, 0xFF, 0xFF, 0xFF, 0x44, 0x8D, 0x48, 0xFF, 0x48, 0x89, 0xC2, 0x4D, 0x09, 0xC1}};

// The radio to change (audio global, 1): the one heard, and if the player's vehicle has none yet, one made for it. A
// vehicle nothing has turned a radio on in has none, though DOES_PLAYER_VEH_HAVE_RADIO says yes. The game's radio menu and
// natives all go through this one, under the audio lock; 0x4FD4560 above only looks. kPickRadio is the part behind it,
// whose last bytes jump to the maker.
const Site kRadioToChange = {0x643DB0, {0x56, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCE, 0x89, 0xD3, 0x8B, 0x89, 0xA0, 0x0F, 0x00,
                                        0x00, 0x48, 0x8B, 0x96, 0xA8, 0x0F, 0x00, 0x00, 0xE8, 0x33, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0,
                                        0x74, 0x09, 0x80, 0xB8, 0xD7, 0x03, 0x00, 0x00, 0x00, 0x75, 0x1B, 0x48, 0x8B, 0x8E, 0x90, 0x0F,
                                        0x00, 0x00, 0x8A, 0x96, 0xFF, 0x0F, 0x00, 0x00}};
const Site kPickRadio = {0x643E10, {0x48, 0x83, 0xEC, 0x28, 0x48, 0x85, 0xC9, 0x75, 0x07, 0x31, 0xC0, 0x48, 0x83, 0xC4, 0x28, 0xC3,
                                    0xF6, 0xC2, 0x01, 0x74, 0xF4, 0x45, 0x84, 0xC0, 0x75, 0x34}};

unsigned char* g_base;
bool g_sitesOk;
bool g_canMake;  // the two sites above are this build's

bool siteOk(const Site& s) {
    unsigned char* p = g_base + s.rva;
    return readable(p, s.code.size()) && memcmp(p, s.code.data(), s.code.size()) == 0;
}

bool checkSites() {
    g_base = static_cast<unsigned char*>(getGameBase());
    if (!g_base) return false;
    for (auto& s : kSites) {
        if (!siteOk(s)) {
            logf("code at rva 0x%X isn't build 1.0.2.1's: switching is off", s.rva);
            return false;
        }
    }
    g_canMake = siteOk(kRadioToChange) && siteOk(kPickRadio) && siteOk(kLocking) && siteOk(kFreeLock);
    if (!g_canMake) logf("the code that makes a vehicle's radio isn't build 1.0.2.1's: a vehicle without one waits for the game");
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
bool g_selfNoRadio = false;  // the self-test's stand-in for a vehicle whose radio isn't there yet

bool findRadio(int target, Radio& r) {
    r = {};
    unsigned char* g = audioGlobal();
    if (!g || g_selfNoRadio) return false;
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

// Adds a request the way the game's radio list does: priority 8, for the player (the number at audio global +0xF54), to be
// kept. A radio that has had no station asked of it yet has an empty list, and there the wheel has nothing to rewrite.
// The game sorts the list, grows it if need be and gives the request its time (sequence -1 = now).
struct StationRequest {
    unsigned char* station;
    uint32_t seq, owner;
    int32_t priority;
    unsigned char flag, kept;
};
struct OnOffRequest {
    int32_t value;  // 1 on, 2 off
    uint32_t seq, owner;
    int32_t priority;
    unsigned char flag, kept;
};
static_assert(sizeof(StationRequest) == 0x18 && sizeof(OnOffRequest) == 0x14);

bool addRequest(const Radio& r, int onOff) {  // onOff 0: the station of `r`
    unsigned char* g = audioGlobal();
    const Site& s = onOff ? kAddOnOff : kAddStation;
    if (!g || !siteOk(s) || !siteOk(kLocking) || !siteOk(kFreeLock) || (!onOff && !r.station)) return false;
    using LockFn = void(__fastcall*)(void*);
    void* const lock = g_base + kAudioLock;
    const uint32_t player = *reinterpret_cast<uint32_t*>(g + 0xF54);
    reinterpret_cast<LockFn>(g_base + kTakeLock)(lock);
    if (onOff) {
        OnOffRequest q{onOff, 0xFFFFFFFF, player, 8, 0, 1};
        reinterpret_cast<void(__fastcall*)(unsigned char*, OnOffRequest*, char)>(g_base + s.rva)(r.emitter, &q, 0);
    } else {
        StationRequest q{r.station, 0xFFFFFFFF, player, 8, 0, 1};
        reinterpret_cast<void(__fastcall*)(unsigned char*, StationRequest*, char)>(g_base + s.rva)(r.emitter, &q, 0);
    }
    reinterpret_cast<LockFn>(g_base + kFreeLock.rva)(lock);
    return true;
}

// Has the game make the radio of the player's vehicle, if it has none. False: it wouldn't (a passenger, say), or can't here.
bool makeRadio() {
    unsigned char* g = audioGlobal();
    if (!g || !g_canMake || g_selfNoRadio || !inRadioVehicle()) return false;
    using LockFn = void(__fastcall*)(void*);
    void* const lock = g_base + kAudioLock;
    reinterpret_cast<LockFn>(g_base + kTakeLock)(lock);
    const bool made = reinterpret_cast<unsigned char*(__fastcall*)(unsigned char*, int)>(g_base + kRadioToChange.rva)(g, 1) != nullptr;
    reinterpret_cast<LockFn>(g_base + kFreeLock.rva)(lock);
    return made;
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
    } else if (g_sitesOk) {
        return kOff;  // no radio there (yet): the native could still name a station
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

// A pick made while the vehicle's radio isn't there: the game may have no emitter for the vehicle for some seconds (the
// lookup at rva 0x4FD4560 then finds none) and refuse to make one. It is kept and asked for once the radio has been there for half a second, so
// that the game's own start of the radio comes first. Dropped with another pick, another vehicle or on foot.
struct {
    int target;
    ULONGLONG until, readyAt;  // until 0: nothing waits
    Vehicle vehicle;
} g_later{};

// The station picked last, though the radio may not be on it yet; else the one heard.
int wantedStation() { return g_later.until ? g_later.target : heardStation(); }

// Asks the game for a station, or for the radio off, and returns at once. False: it couldn't be asked, or not yet.
bool ask(int target, Asked& a) {
    a = {};
    g_later = {};
    if (g_method == 1) {
        showNotification(tr("Radio Wheel: switching didn't work on this game (see RadioWheel.log)"));
        return false;
    }
    if (!g_sitesOk) {
        showNotification(tr("Radio Wheel: this game build's radio code isn't the one it knows"));
        return false;
    }
    Radio r;
    bool found = findRadio(target, r), fresh = false;
    if (!found && !r.emitter) {
        if (target == kOff && inRadioVehicle()) return true;  // no radio: as off as it gets
        fresh = makeRadio();
        found = findRadio(target, r);
        logf("tune to %d: the vehicle had no radio yet, %s", target, !fresh ? "and the game made none" : found ? "made one" : "made one, not found yet");
    }
    if (!found) {
        const Ped me = PLAYER::PLAYER_PED_ID();
        const bool wait = PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) != FALSE;
        logf("tune to %d: the radio or that station wasn't found (own radio %p, radio heard %p, station %p), %s", target,
             static_cast<void*>(r.personal), static_cast<void*>(r.emitter), static_cast<void*>(r.station),
             wait ? "waiting for it" : "on foot");
        if (wait) g_later = {target, GetTickCount64() + 30000, 0, PED::GET_VEHICLE_PED_IS_USING(me, FALSE)};
        else showNotification(tr("Radio Wheel: the station didn't change (see RadioWheel.log)"));
        return false;
    }
    Entry st = firstEntry(r.emitter, 0x294, 0x298, 0x18);
    Entry on = firstEntry(r.emitter, 0x2B4, 0x2B8, 0x14);
    // a radio just made may hold requests of its own, below the player's: the wheel adds its own, as the game's menu does
    const bool needStation = target != kOff && (!st.rec || fresh), needOnOff = !on.rec || fresh;
    if (needStation || needOnOff) {
        a.from = heardStation();
        const bool ok = (!needOnOff || addRequest(r, target == kOff ? 2 : 1)) && (!needStation || addRequest(r, 0));
        if (!fresh || !ok) logf("tune to %d: %s%s%s list was empty, %s", target, needStation ? "the station" : "", needStation && needOnOff ? " and " : "",
             needOnOff ? "the on/off" : "", ok ? "request added" : "and this game copy's code to add to it isn't the one the wheel knows");
        if (!ok) {
            showNotification(tr("Radio Wheel: the station didn't change (see RadioWheel.log)"));
            return false;
        }
        st = firstEntry(r.emitter, 0x294, 0x298, 0x18);
        on = firstEntry(r.emitter, 0x2B4, 0x2B8, 0x14);
        if ((target != kOff && !st.rec) || !on.rec) return false;
    }
    if (target == kOff && !st.rec) st.rec = on.rec;  // not read below: turning off asks no station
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
            showNotification(tr("Radio Wheel: ready"));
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
        showNotification(tr("Radio Wheel: switching didn't work (see RadioWheel.log)"));
    } else if (now != target) {
        showNotification(tr(target == kOff ? "Radio Wheel: the radio didn't turn off (see RadioWheel.log)" : "Radio Wheel: the station didn't change (see RadioWheel.log)"));
    }
}

// Each frame with the wheel closed: the pick that waits for the radio.
void laterTick() {
    if (!g_later.until) return;
    const Ped me = PLAYER::PLAYER_PED_ID();
    const int target = g_later.target;
    if (!PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) || PED::GET_VEHICLE_PED_IS_USING(me, FALSE) != g_later.vehicle) {
        logf("tune to %d: no longer in that vehicle, dropped", target);
        g_later = {};
        return;
    }
    const ULONGLONG now = GetTickCount64();
    Radio r{};
    if (!inRadioVehicle() || !findRadio(target, r)) {
        g_later.readyAt = 0;
        static ULONGLONG tried = 0;
        if (!r.emitter && now - tried >= 1000) {
            tried = now;
            if (makeRadio()) logf("tune to %d: the vehicle's radio is made", target);
        }
        if (now < g_later.until) return;
        logf("tune to %d: still no radio after 30 seconds, dropped", target);
        g_later = {};
        showNotification(tr(target == kOff ? "Radio Wheel: the radio didn't turn off (see RadioWheel.log)" : "Radio Wheel: the station didn't change (see RadioWheel.log)"));
        return;
    }
    if (!g_later.readyAt) g_later.readyAt = now;
    if (now - g_later.readyAt < 500) return;
    g_later = {};
    logf("tune to %d: the radio is there now", target);
    if (heardStation() != target) tuneTo(target);
}

// ---- mouse capture -----------------------------------------------------------------------------------------

LRESULT CALLBACK mouseProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION) (wp == WM_MOUSEMOVE ? gamepad::g_mouseAt : gamepad::g_keyAt) = GetTickCount64();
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
        if (wp == WM_MBUTTONDOWN) {
            g_powerHeld = true;
            ++g_power;
            return 1;
        }
        if ((wp == WM_LBUTTONDOWN || wp == WM_RBUTTONDOWN) && (g_podKeys.load() || g_editing.load())) {
            const int b = wp == WM_RBUTTONDOWN;
            g_button[b] = true;
            ++g_clicks[b];
            return 1;
        }
    }
    // the release of a press the game never saw, also after the wheel has closed
    if (code == HC_ACTION && (wp == WM_LBUTTONUP || wp == WM_RBUTTONUP) && g_button[wp == WM_RBUTTONUP].exchange(false)) return 1;
    if (code == HC_ACTION && wp == WM_MBUTTONUP && g_powerHeld.exchange(false)) return 1;
    return CallNextHookEx(g_hook, code, wp, lp);
}

// This process's window has the focus.
bool gameInFront() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

// The On Demand page's three keys, taken before Windows hands them to anyone. blockGameKey alone isn't enough: vodka also
// notes keys from its window's WM_KEYDOWN. Shift, Ctrl and Alt are either one, left or right.
bool sameKey(int want, DWORD vk) {
    switch (want) {
        case VK_SHIFT: return vk == VK_LSHIFT || vk == VK_RSHIFT || vk == VK_SHIFT;
        case VK_CONTROL: return vk == VK_LCONTROL || vk == VK_RCONTROL || vk == VK_CONTROL;
        case VK_MENU: return vk == VK_LMENU || vk == VK_RMENU || vk == VK_MENU;
        default: return static_cast<DWORD>(want) == vk;
    }
}

LRESULT CALLBACK keyProc(int code, WPARAM wp, LPARAM lp) {
    static bool down[256], ours[256];  // held; its press was kept from the game
    if (code == HC_ACTION) {
        gamepad::g_keyAt = GetTickCount64();
        const DWORD vk = reinterpret_cast<KBDLLHOOKSTRUCT*>(lp)->vkCode & 0xFF;
        int which = -1, vol = -1;
        for (int i = 0; i < kPodKeys; ++i)
            if (sameKey(g_podVk[i].load(), vk)) which = i;
        for (int i = 0; i < 2; ++i)
            if (sameKey(g_volVk[i].load(), vk)) vol = i;
        if (which >= 0 || vol >= 0) {
            if (wp == WM_KEYUP || wp == WM_SYSKEYUP) {
                // the game gets the release of every press it saw, and of no other, also after the wheel has closed
                const bool keep = ours[vk];
                down[vk] = ours[vk] = false;
                if (vol >= 0) g_volHeld[vol] = false;
                if (keep) return 1;
            } else {
                const bool page = which >= 0 && g_podKeys.load() && gameInFront();
                const bool volume = !page && vol >= 0 && g_volKeys.load() && gameInFront();
                if (!down[vk] && volume) {
                    ours[vk] = g_volHeld[vol] = true;
                    ++g_volPresses[vol];
                }
                if (!down[vk] && page) {  // a key already held when the page comes up (the handbrake) isn't a press
                    ours[vk] = true;
                    ++g_podPresses[which];
                }
                down[vk] = true;
                if (ours[vk] || page || volume) return 1;
            }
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
    if (!g_keyHook) logf("no keyboard hook (error %lu): the On Demand page's keys won't work", GetLastError());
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

#include "soundprobe.h"
#include "menusound.h"
#include "muffle.h"
#include "radiovolume.h"
#include "controlprobe.h"
#include "padreader.h"
#include "srcblock.h"
#include "menus.h"

void onUnload() {
    probe::stop();
    padreader::stop();
    srcblock::releaseAll(g_base);
    nowplaying::stop();
    gamelogos::stop();
    gamefont::stop();
    podSave();
    muffle::frame(false);
    slowDown(false);
    stopFilter();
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
    std::string file{};  // the logo's name, for the station's own colour
    uint32_t id = 0;     // a station's name hash
    bool favorite = false;
    int car = -1;  // the Vehicle page: one of vehicle::Item
};

float g_num[kNumbers];  // percentages as 0..1, FadeTime in milliseconds, SkipLength in seconds
uint32_t g_ringRgb = 0x2B70C2, g_textRgb = 0xFFFFFF, g_seekRgb = 0xFFFFFF;  // RingColor, TextColor, SeekBarColor
bool g_ringLogo = false;  // RingColor=station: each station's own colour
bool g_seekRing = true;   // SeekBarColor=station
int g_shape = 0;          // WheelShape: 0 circle, 1 rounded square, 2 square
// TextEffectColor, WheelBackgroundColor, WheelBorderColor=station; and the selected station's colour, set as the wheel is drawn
bool g_fxStation = false, g_backStation = false, g_borderStation = false;
uint32_t g_stationNow = 0x2B70C2;
uint32_t g_backRgb = 0x000000, g_borderRgb = 0xFFFFFF;  // WheelBackgroundColor, WheelBorderColor
int g_barShape = 0, g_barFx = 1;  // SeekBarShape (0 rectangle, 1 rounded, 2 round) and SeekBarEffect's bits
TextFx g_fx;               // TextEffect and TextEffectColor, as the wheel is drawn
bool g_fxAuto = true;      // TextEffectColor=auto: black, or white around dark text
uint32_t g_fxRgb = 0;      // TextEffectColor otherwise
bool g_textRing = false;  // TextColor=station: g_textRgb is the selected station's colour, set as the wheel is drawn
WheelFont g_font;  // Font
bool g_slowed = false;  // the game runs at GameSpeed, not 1
int g_texBadge = -1, g_texOff = -1, g_texStar = -1;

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

// A station that is one long mix (Worldwide FM) has one track with a list of its songs: {start in ms, text number}
// at track + 0xC0, their count at + 0xBC, which rva 0x2462C30 looks the play position up in. Gives the start of the
// song at ms and of the one after it (0: it is the last), false for a track that is a single song.
bool mixSpan(void* station, uint32_t ms, uint32_t& from, uint32_t& to) {
    __try {
        auto track = reinterpret_cast<unsigned char* (*)(void*)>(g_base + 0x5103000)(station);
        if (!track) return false;
        const uint32_t count = *reinterpret_cast<uint32_t*>(track + 0xBC);
        auto list = *reinterpret_cast<uint32_t**>(track + 0xC0);
        if (count < 2 || count > 1024 || !list || list[0] > ms) return false;
        uint32_t i = 0;
        while (i + 1 < count && list[2 * (i + 1)] <= ms) ++i;
        from = list[2 * i];
        to = i + 1 < count ? list[2 * (i + 1)] : 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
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

// c4k3ss's GTA VI Spotify Radio adds its station the same way, under the same name hash. Which mod's it is shows in the
// game's own table of names: rva 0x4C07E20(hash, &row) copies the station's row there, its text at row + 4. The Spotify
// mod answers that lookup, and its texts, by itself (its setup.rs and songs.rs).
uint32_t rowText(uint32_t station) {
    __try {
        static const unsigned char code[] = {0x48, 0x8B, 0x05, 0xD1, 0x4F, 0xF5, 0x05, 0x49, 0x89, 0xD1, 0x0F, 0xB7, 0x50, 0x10};
        if (memcmp(g_base + 0x4C07E20, code, sizeof code) != 0) return 0;
        alignas(16) uint32_t row[8] = {};
        reinterpret_cast<void (*)(uint32_t, void*)>(g_base + 0x4C07E20)(station, row);
        return row[1];
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool isSpotify(int station) {
    static bool spotify = false;
    static ULONGLONG next = 0;
    if (!isCustom(station)) return false;
    if (GetTickCount64() < next) return spotify;
    next = GetTickCount64() + 1000;
    char buf[8];
    const uint32_t text = rowText(kCustomStation);
    // without a row of its own (the mod couldn't add it) its song texts still say that it is there
    const bool now = text == spotify::kNameText || (text != kCustomStation && textSiteOk() && !gameTextRaw(kCustomStation, buf, sizeof buf) &&
                                                    gameTextRaw(textHash("vi_radio_song_title"), buf, sizeof buf, true));
    if (now != spotify) logf(now ? "the added station is Spotify's (GTA VI Spotify Radio)" : "the added station is Custom's (GTA6 Custom Radio)");
    return spotify = now;
}

// Its song's texts can be asked for at any time, on foot too, and also before the station plays: it goes on with that song.
Song spotifySong() {
    Song s;
    char buf[512];
    if (!textSiteOk()) return s;
    if (gameTextRaw(textHash("vi_radio_song_title"), buf, sizeof buf, true)) s.title = buf;
    if (gameTextRaw(textHash("vi_radio_song_artist"), buf, sizeof buf, true)) s.artist = buf;
    if (s.artist.empty() && s.title == "Spotify") s.title.clear();  // what it says before Spotify has played anything
    return s;
}

// The mod reads the controller itself: with D-pad Left held, B is the next song and X the previous one, while its
// station plays. Those two are its own then, or a press would also switch the radio off or move a station.
bool spotifyButtons(WORD held) { return (held & 0x0004) && isSpotify(heardStation()) && spotify::skips(); }

// Custom has no game track. The mod answers the game's song and artist lines of the vehicle playing it (natives
// 2698153DBC2B0B9A and 4561E0BA4D1CE9CA, rva 0x4BF3A10 / 0x4BF39B0, its song_hook.cpp) with labels of its own, and
// their text with the playing file's title and artist (text_hook.cpp). Without a vehicle there is nothing to ask.
Song customSong() {
    Song s;
    const Entity veh = PED::GET_VEHICLE_PED_IS_USING(PLAYER::PLAYER_PED_ID(), false);
    if (veh.a == 0 && veh.b == 0) {  // on foot: the mod gives it through radiolink.h
        radioLinkSong(s.title, s.artist);
        return s;
    }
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
    if (isSpotify(station)) {
        Song s = spotifySong();
        if (station != last || s.title != song.title || s.artist != song.artist)
            logf("song: station %d (Spotify) \"%s\" / \"%s\"", station + 1, s.title.c_str(), s.artist.c_str());
        last = station;
        lastNumber = 0;
        song = std::move(s);
        return song;
    }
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
int g_podPick[kShows] = {-1, -1, -1, -1, -1, -1};  // the episode chosen of each show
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
    static uint32_t unknown = 0;  // something the game added later, or another build's: said once, to add it to ondemand.h
    if (sound && p.ep < 0 && sound != unknown) {
        unknown = sound;
        const Song& now = songOn(podStation());
        logf("On Demand plays something the wheel doesn't know: track %08X (\"%s\" / \"%s\"). Please report this line", sound, now.title.c_str(), now.artist.c_str());
    }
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
    if (kEpisode[ep].number == kAlbum) return kind == 'S' ? "" : kAlbumName;
    if (textSiteOk() && gameTextRaw(textHash(std::to_string(kEpisode[ep].number) + kind), buf, sizeof buf, true)) return buf;
    return kind == 'S' ? "Episode " + std::to_string(kEpisode[ep].number % 1000) : "Podcast";
}

std::string offLabel() {
    std::string t = gameText(kTurnOffText);
    return t.empty() ? tr("Radio off") : t;
}

std::string stationLabel(int i) {
    int key = AUDIO::GET_RADIO_STATION_NAME(i);
    char hex[16];
    snprintf(hex, sizeof hex, "0x%08X", static_cast<unsigned>(key));
    std::string name = iniGet("Names", hex, "");
    if (!name.empty()) return name;
    if (isSpotify(i)) return "Spotify";
    name = gameText(static_cast<uint32_t>(key));
    if (!name.empty()) {
        const std::string mine = iniGet("Names", name.c_str(), "");  // by the game's name for it too: Flash FM=My Station
        return mine.empty() ? name : mine;
    }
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

std::map<std::string, uint32_t> g_ringKnown;  // ringRgb's, by logo file; emptied when the ini changes

// The three pictures that come with the wheel are in the plugin itself, and written where they are missing: the .asi is all
// there is to install.
void ownFiles() {
    const std::string dir = g_dir + "RadioWheel\\";
    CreateDirectoryA(dir.c_str(), nullptr);
    HMODULE me = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(&ownFiles), &me);
    const struct { const char *file, *name; } all[] = {{"badge_round.png", "BADGE_ROUND"}, {"badge_square.png", "BADGE_SQUARE"}, {"off.png", "OFF"}};
    for (const auto& a : all) {
        if (GetFileAttributesA((dir + a.file).c_str()) != INVALID_FILE_ATTRIBUTES) continue;
        const HRSRC r = FindResourceA(me, a.name, MAKEINTRESOURCEA(10));  // RT_RCDATA
        const HGLOBAL h = r ? LoadResource(me, r) : nullptr;
        const void* const p = h ? LockResource(h) : nullptr;
        if (!p) continue;
        if (FILE* f = fopen((dir + a.file).c_str(), "wb")) {
            fwrite(p, 1, SizeofResource(me, r), f);
            fclose(f);
        } else {
            logf("RadioWheel\\%s could not be written: is the mods folder read only?", a.file);
        }
    }
}

// Read at the start and whenever RadioWheel.ini changes.
void loadLook() {
    g_ringKnown.clear();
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
        g_num[i] = static_cast<float>(i == kFadeTime || i == kSkip || i == kPadHold ? d : d / 100);
    }
    std::string dir = g_dir + "RadioWheel\\";
    g_texBadge = createTexture((dir + (g_on[kRound] ? "badge_round.png" : "badge_square.png")).c_str());
    // Up to 0.11.2 the station's colour was RingColor=logo, and text and seek bars could follow the ring with "ring":
    // written as what they come to now, so they look as they did.
    const std::string ringWas = iniGet("RadioWheel", "RingColor", "station");
    if (_stricmp(ringWas.c_str(), "logo") == 0) iniSet("RadioWheel", "RingColor", "station");
    for (const char* key : {"TextColor", "SeekBarColor"})
        if (_stricmp(iniGet("RadioWheel", key, "").c_str(), "ring") == 0) iniSet("RadioWheel", key, stationWord(ringWas) ? "station" : ringWas.c_str());
    g_ringLogo = stationWord(iniGet("RadioWheel", "RingColor", "station"));
    g_ringRgb = g_ringLogo ? 0x2B70C2 : iniColor("RingColor", "blue", 0x2B70C2);
    g_textRing = stationWord(iniGet("RadioWheel", "TextColor", "white"));
    g_textRgb = g_textRing ? 0xFFFFFF : iniColor("TextColor", "white", 0xFFFFFF);
    g_fx.bits = kEffectBits[effectIndex(iniGet("RadioWheel", "TextEffect", lookTextDef("TextEffect")))];
    g_fxAuto = _stricmp(iniGet("RadioWheel", "TextEffectColor", lookTextDef("TextEffectColor")).c_str(), "auto") == 0;
    g_barFx = kEffectBits[effectIndex(iniGet("RadioWheel", "SeekBarEffect", lookTextDef("SeekBarEffect")))];
    g_barShape = shapeIndex(iniGet("RadioWheel", "SeekBarShape", lookTextDef("SeekBarShape")));
    g_shape = wheelShapeIndex(iniGet("RadioWheel", "WheelShape", "circle"));
    g_backStation = stationWord(iniGet("RadioWheel", "WheelBackgroundColor", lookTextDef("WheelBackgroundColor")));
    g_backRgb = g_backStation ? 0 : iniColor("WheelBackgroundColor", "black", 0x000000);
    g_borderStation = stationWord(iniGet("RadioWheel", "WheelBorderColor", "white"));
    g_borderRgb = g_borderStation ? 0xFFFFFF : iniColor("WheelBorderColor", "white", 0xFFFFFF);
    g_fxStation = stationWord(iniGet("RadioWheel", "TextEffectColor", lookTextDef("TextEffectColor")));
    g_fxRgb = g_fxAuto || g_fxStation ? 0 : iniColor("TextEffectColor", "black", 0);
    g_seekRing = stationWord(iniGet("RadioWheel", "SeekBarColor", "station"));
    g_seekRgb = g_seekRing ? 0xFFFFFF : iniColor("SeekBarColor", "white", 0xFFFFFF);
    {
        const std::string style = iniGet("RadioWheel", "PadStyle", "auto");
        g_padStyle = padStyleIndex(style);  // 0 auto, 1 Xbox, 2 PlayStation, 3 keys and mouse buttons
        const std::string a = iniGet("RadioWheel", "ControlsAlign", "right");
        g_hintAlign = _stricmp(a.c_str(), "left") == 0 ? -1 : _stricmp(a.c_str(), "center") == 0 || _stricmp(a.c_str(), "centre") == 0 ? 0 : 1;
    }
    const std::string font = iniGet("RadioWheel", "Font", "game");
    if (_stricmp(font.c_str(), "game") == 0) g_font = gameFont(dir);
    else if (!findFont(dir, font, &g_font)) {
        logf("Font=%s is neither a TrueType file in RadioWheel\\fonts nor a font installed in Windows; using the game's", font.c_str());
        g_font = gameFont(dir);
    }
    g_texOff = createTexture((dir + "off.png").c_str());
    const std::string star = dir + "star.png";
    if (GetFileAttributesA(star.c_str()) != INVALID_FILE_ATTRIBUTES || writeStar(star)) g_texStar = createTexture(star.c_str());
}

// RadioWheel\logos\<round or square, _bw for black and white>\<name hash>.png (gamelogos.h)
const char* const kSpotifyFile = "spotify.png";

// The cover of Spotify's song, where the Spotify mod is set to show covers. Asks for it, so to be called while it is
// wanted; open: the wheel is on screen.
nowplaying::Cover spotifyCover(bool open) {
    if (!spotify::covers()) return {};
    nowplaying::wantCover(g_dir + "RadioWheel\\", g_on[kRound], g_on[kColor], g_on[kCoverFlip], open);
    const nowplaying::Cover c = nowplaying::cover();
    static std::string shown;
    if (c.file != shown) {
        shown = c.file;
        g_ringKnown.erase(kSpotifyFile);  // the ring takes the cover's colour
        logf("Spotify's cover: %s", shown.empty() ? "none, its icon instead" : shown.substr(shown.find_last_of('\\') + 1).c_str());
    }
    return c;
}

int logoFile(const std::string& file, bool open = true) {
    if (file == kSpotifyFile) {
        static std::string last;
        static int id = -1;
        const std::string cover = spotifyCover(open).file;
        if (cover != last) id = cover.empty() ? -1 : createTexture(cover.c_str());
        last = cover;
        if (id >= 0) return id;
    }
    // createTexture takes milliseconds on ViceHook 0.13, and a path keeps its id: asked once
    static std::map<std::string, std::pair<int, ULONGLONG>> made;  // the id, and when one that failed is tried again
    const std::string path = g_dir + "RadioWheel\\logos\\" + (g_on[kRound] ? "round" : "square") + (g_on[kColor] ? "\\" : "_bw\\") + gamelogos::own(file);
    const auto known = made.find(path);
    if (known != made.end() && (known->second.first >= 0 || GetTickCount64() < known->second.second)) return known->second.first;
    int id = createTexture(path.c_str());
    if (id < 0 && file == kSpotifyFile) {  // no logo of the player's for it: the mod's own icon
        const std::string icon = spotify::icon(g_dir + "RadioWheel\\", g_on[kRound], g_on[kColor]);
        if (!icon.empty()) id = createTexture(icon.c_str());
    }
    made[path] = {id, GetTickCount64() + 3000};
    return id;
}
std::string stationFile(int i) {
    if (isSpotify(i)) return kSpotifyFile;
    if (isCustom(i)) return "custom.png";
    char file[32];
    snprintf(file, sizeof file, "%08x.png", static_cast<unsigned>(AUDIO::GET_RADIO_STATION_NAME(i)));
    return file;
}
// tools/cut_podcasts.py
std::string showFile(int show) { return "pod_" + std::to_string(kShowNumber[show]) + ".png"; }

// The ring's colour on this slot. With RingColor=station that of its logo, in black and white looks too; RingColor's
// default where there is no logo.
// A station can have its own under [RingColors] in the ini, by the name the wheel shows: Afro Bank FM=green.
uint32_t stationRgb(const Slot& s);
// The colour of a station's ring.
uint32_t ringRgb(const Slot& s) { return g_ringLogo ? stationRgb(s) : g_ringRgb; }
// A station's own colour: the one [RingColors] gives it, or the main colour of its logo.
uint32_t stationRgb(const Slot& s) {
    if (s.station == kOff || s.car >= 0) return 0xFFFFFF;
    const auto k = g_ringKnown.find(s.file);
    if (k != g_ringKnown.end()) return k->second;
    uint32_t rgb = 0x2B70C2;
    const std::string own = iniGet("RingColors", s.label.c_str(), "");
    if (!own.empty() && ringColor(own, &rgb)) return g_ringKnown[s.file] = rgb;
    if (s.file == kSpotifyFile) {
        const nowplaying::Cover c = spotifyCover(true);
        if (c.hasRgb) return g_ringKnown[s.file] = c.rgb;
    }
    if (!own.empty()) logf("[RingColors] %s=%s is neither a colour name nor RRGGBB", s.label.c_str(), own.c_str());
    // Afro Bank FM: the green of its map, which the white and grey around it outweigh
    if (_stricmp(gamelogos::own(s.file).c_str(), "f3992334.png") == 0) return g_ringKnown[s.file] = 0x399B48;
    const std::string logo = gamelogos::own(s.file);
    if (!mainColor(g_dir + "RadioWheel\\logos\\round\\" + logo, &rgb) && !mainColor(g_dir + "RadioWheel\\logos\\square\\" + logo, &rgb) &&
        s.file == kSpotifyFile)
        mainColor(spotify::icon(g_dir + "RadioWheel\\", true, true), &rgb);
    return g_ringKnown[s.file] = rgb;
}

// Logos the wheel makes from the game's files (gamelogos.h) show up by themselves, as logoFile() tries again; the ring
// colours found before they were there are forgotten.
void logoNews() {
    static int known = 0;
    for (std::string line; gamelogos::news(&line) || gamefont::news(&line);) logf("%s", line.c_str());
    if (gamelogos::written() == known) return;
    known = gamelogos::written();
    g_ringKnown.clear();
}

// ViceHook decodes an image when it is first drawn and keeps the last 64 decoded, Kerosene's and other plugins' among
// them, so opening the wheel could stall while two dozen logos were read again. This has the logos decoded ahead, on
// ViceHook's worker thread (preloadTextures, ViceHook 0.11 or so and later; without it nothing changes). Called now
// and then while the wheel is closed: what is decoded already costs nothing.
void warmLogos() {
    static const auto preload = reinterpret_cast<void (*)(const int*, int)>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "preloadTextures"));
    static bool told = false;
    if (!told) {
        told = true;
        logf(preload ? "logos are decoded ahead of the wheel opening" : "this ViceHook.dll has no preloadTextures: the logos are decoded when the wheel opens");
    }
    if (!preload) return;
    const int count = AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS();
    if (count <= 0 || count >= 64) return;
    std::vector<int> ids{g_texBadge, g_texOff, g_texStar, g_ringLogo ? -1 : ringTexture(g_on[kRound], g_ringRgb)};
    for (int i = 0; i < count; ++i) ids.push_back(logoFile(stationFile(i), false));
    if (g_on[kOnDemand])
        for (int i = 0; i < kShows; ++i) ids.push_back(logoFile(showFile(i)));
    if (const Vehicle v = g_on[kCarPageOn] ? vehicle::mine() : Vehicle{}; v.valid())
        for (int i = vehicle::kEngine; i < vehicle::kItems; ++i)
            if (vehicle::has(v, i)) ids.push_back(logoFile(vehicle::state(v, i).file));
    ids.erase(std::remove_if(ids.begin(), ids.end(), [](int id) { return id < 0; }), ids.end());
    if (!ids.empty()) preload(ids.data(), static_cast<int>(ids.size()));
}

// One line of text, its capitals centred on (x, y): in the chosen font, in the game's, or in the overlay's
// own where that can't draw it. size: the em, as a fraction of window height; room: its longest width, likewise.
// align: 0 centred on x, -1 from x to the right, 1 up to x.
// plain: with the plain outline whatever TextEffect says, as the lines of controls are.
// Fonts that come with every Windows, for letters neither the chosen font nor the game's has.
const std::vector<WheelFont>& worldFonts() {
    static const std::vector<WheelFont> all = [] {
        std::vector<WheelFont> v;
        for (const char* name : {"Segoe UI Semibold", "Microsoft YaHei UI", "Microsoft YaHei"}) {
            WheelFont f;
            if (!findFont(g_dir + "RadioWheel\\", name, &f)) continue;
            if (strstr(name, "YaHei")) f.style = Gdiplus::FontStyleBold, f.tag += "b";  // as heavy as the game's
            v.push_back(f);
        }
        return v;
    }();
    return all;
}
void wheelText(const std::string& t, float x, float y, float size, float room, float opacity, int align = 0, bool plain = false) {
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
    const bool dark = (g_textRgb >> 16 & 255) + (g_textRgb >> 8 & 255) + (g_textRgb & 255) < 200;
    g_fx.rgb = g_fxAuto ? (dark ? 0xFFFFFF : 0) : g_fxStation ? g_stationNow : g_fxRgb;
    TextFx fx = g_fx;
    if (plain) fx.bits = kFxOutline, fx.rgb = dark ? 0xFFFFFF : 0;
    hint::g_mono = !g_on[kColorPrompts];
    const std::string key = std::to_string(em) + "/" + std::to_string(most) + "/" + std::to_string(g_textRgb) +
                            fx.tag(g_textRgb) + g_font.tag + (hint::g_mono ? "/m" : "") + (gamefont::made() ? "/f/" : "/") + t;
    Line& l = lines[key];
    if (l.tex < 0 && (!l.tried || GetTickCount64() - l.tried > 1000)) {  // failed: again a second later
        const std::string dir = g_dir + "RadioWheel\\";
        const auto render = t.find('{') == std::string::npos ? renderText : renderHint;  // with icons in it (hints.h)
        l.image = render(dir, g_font, t, em, most, g_textRgb, fx);
        if (l.image.path.empty() && !g_font.tag.empty())  // a character the chosen font doesn't have
            l.image = render(dir, gameFont(dir), t, em, most, g_textRgb, fx);
        if (l.image.path.empty() && render == renderHint)  // Russian or Chinese controls: in one of Windows' fonts, to keep the icons
            for (const WheelFont& f : worldFonts())
                if (l.image.path.empty()) l.image = render(dir, f, t, em, most, g_textRgb, fx);
        if (!l.image.path.empty()) l.tex = createTexture(l.image.path.c_str());
        l.tried = GetTickCount64();
    }
    if (l.tex >= 0) {  // on whole pixels, as it was rendered
        const float left = align < 0 ? x * W : align > 0 ? x * W - l.image.w : x * W - l.image.w / 2.0f;
        drawImage(l.tex, std::round(left) / W, std::round(y * H - l.image.h / 2.0f) / H,
                  l.image.w / W, l.image.h / H, opacity);
        return;
    }
    const std::string words = plainHint(t);
    const float wide = getTextWidth(words.c_str(), size) * W / H;
    if (wide > room) size *= (std::max)(room / wide, 0.5f);
    y -= size * 0.67f;
    const float o = 0.0013f;
    for (int k = 0; k < 4 && fx.bits; ++k)
        drawText(words.c_str(), x + (k & 1 ? o : -o) * H / W, y + (k & 2 ? o : -o), size,
                 fx.rgb << 8 | static_cast<uint32_t>(0xB0 * opacity), align + 1);
    drawText(words.c_str(), x, y, size, g_textRgb << 8 | static_cast<uint32_t>(255 * opacity), align + 1);
}

// After GTA V's wheel: badges straight on the scene, radio off at the bottom, the rest clockwise from there.
// shown: 0..1 while it fades in.
// "01:05" drawn one character at a time, as a whole line would be a new image every second.
// align: 0 centred on x, 1 starting at x, -1 ending at x.
void clockText(float seconds, float x, float y, float size, float opacity, int align = 0) {
    char t[16];
    const int s = static_cast<int>((std::max)(seconds, 0.0f));
    if (s >= 3600) snprintf(t, sizeof t, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    else snprintf(t, sizeof t, "%02d:%02d", s / 60, s % 60);
    auto wide = [&](char c) { return size * (c == ':' ? g_font.colon : g_font.digit); };
    float all = 0;
    for (const char* c = t; *c; ++c) all += wide(*c);
    const float aspect = windowAspect();
    float at = x * aspect - (align > 0 ? 0 : align < 0 ? all : all / 2);
    for (const char* c = t; *c; ++c) {
        wheelText(std::string(1, *c), (at + wide(*c) / 2) / aspect, y, size, size, opacity);
        at += wide(*c);
    }
}

// How large the seek bars are, 1 being their size at 100 %: Seek Bar Size, times Text Size with SeekBarScale on.
float seekScale() { return g_num[kSeekSize] * (g_on[kSeekScale] ? g_num[kTextSize] : 1.0f); }
// The room a seek bar takes among the lines of text.
float seekRoom() { return 0.037f * seekScale() * g_num[kTextSpacing] * 1.15f; }

// A picture of the seek bar (seekbar.h), made once and kept as a file beside the rings. -1: it can't be made.
int barTexture(const std::string& name, const std::function<bool(const std::string&)>& write) {
    static std::map<std::string, int> made;
    const auto known = made.find(name);
    if (known != made.end()) return known->second;
    const std::string path = g_dir + "RadioWheel\\" + name;
    const bool there = GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES || write(path);
    return made[name] = there ? createTexture(path.c_str()) : -1;
}

// A seek bar centred on (cx, y) with the time on either side, if `times`.
void seekBar(float cx, float y, float room, float at, float len, uint32_t rgb, bool playing, float opacity, bool times = true) {
    const float aspect = windowAspect(), size = 0.032f * seekScale();
    const float w = (std::min)(room * 0.52f * g_num[kSeekSize], room * 0.9f) * g_num[kSeekLength], h = 0.011f * seekScale(), line = 0.002f, x = cx - w / 2 / aspect;
    auto tone = [&](uint32_t c, float a) { return c << 8 | static_cast<uint32_t>(255 * a * opacity); };
    // In whole steps of about a pixel: a bar a hair longer each frame had ViceHook repaint its overlay every frame.
    const float steps = (std::max)(std::round(w * 2160), 1.0f);
    const float done = std::floor((std::min)((std::max)(at / len, 0.0f), 1.0f) * steps) / steps;
    bool drawn = false;
    if (g_barShape != 0 || (g_barFx & ~1)) {  // a shape or an effect that takes pictures, on whole pixels
        RECT c{};
        HWND win = GetForegroundWindow();
        if (!win || !GetClientRect(win, &c) || c.bottom < 400) c = {0, 0, 1920, 1080};
        const float W = static_cast<float>(c.right), H = static_cast<float>(c.bottom);
        const int wp = (std::max)(static_cast<int>(w * H + 0.5f), 8), hp = (std::max)(static_cast<int>(h * H + 0.5f), 4);
        const float linePx = (std::max)(line * H, 1.0f);
        const int m = barMargin(g_barFx, linePx), cap = barCapWidth(g_barShape, hp);
        const float x0 = std::round(cx * W - wp / 2.0f), y0 = std::round(y * H - hp / 2.0f);
        char name[96];
        snprintf(name, sizeof name, "bar1_%dx%d_%d_%d_%d.png", wp, hp, g_barShape, g_barFx, static_cast<int>(linePx * 10 + 0.5f));
        const int shape = g_barShape, fx = g_barFx;
        const int back = barTexture(name, [=](const std::string& p) { return writeBarBack(p, wp, hp, shape, fx, linePx); });
        int ends[2] = {-1, -1};
        for (int i = 0; i < 2 && cap > 0; ++i) {
            snprintf(name, sizeof name, "bar1_%s_%d_%d_%06X.png", i ? "right" : "left", hp, g_barShape, rgb);
            ends[i] = barTexture(name, [=](const std::string& p) { return writeBarCap(p, hp, shape, rgb, i == 1); });
        }
        if (back >= 0 && (cap == 0 || (ends[0] >= 0 && ends[1] >= 0))) {
            drawImage(back, (x0 - m) / W, (y0 - m) / H, (wp + 2 * m) / W, (hp + 2 * m) / H, opacity);
            const float fill = std::floor(done * wp + 0.001f), strength = (playing ? 1.0f : 0.6f) * opacity;
            if (fill > 0) {  // the filled part has the bar's shape at both of its ends; shorter than two ends, they are squeezed
                const float end = (std::min)(static_cast<float>(cap), fill / 2);
                if (cap > 0) drawImage(ends[0], x0 / W, y0 / H, end / W, hp / H, strength);
                if (fill - 2 * end > 0) drawRect((x0 + end) / W, y0 / H, (fill - 2 * end) / W, hp / H, tone(rgb, playing ? 1.0f : 0.6f));
                if (cap > 0) drawImage(ends[1], (x0 + fill - end) / W, y0 / H, end / W, hp / H, strength);
            }
            drawn = true;
        }
    }
    if (!drawn) {  // a rectangle, with an outline or nothing around it; also where the pictures can't be made
        if (g_barFx & 1) drawRect(x - line / aspect, y - h / 2 - line, (w + 2 * line) / aspect, h + 2 * line, tone(0x000000, 0.75f));
        drawRect(x, y - h / 2, w / aspect, h, tone(0x606060, 0.8f));
        if (done > 0) drawRect(x, y - h / 2, w * done / aspect, h, tone(rgb, playing ? 1.0f : 0.6f));
    }
    if (!times) return;
    const float side = (w / 2 + size * 0.4f) / aspect;  // from the bar outwards, so "1:02:03" keeps the same gap
    clockText(at, cx - side, y, size * 0.85f * g_num[kSeekText], opacity, -1);
    clockText(len, cx + side, y, size * 0.85f * g_num[kSeekText], opacity, 1);
}

// The volume, for a moment after it changed (RadioVolume): under the text in the middle, whose lower end is y.
int g_volShown = -1;  // what is shown, -1 for nothing
void volumeBar(float cx, float y, float room, uint32_t rgb, float shown) {
    if (g_volShown < 0) return;
    const float size = 0.032f * g_num[kTextSize] * 0.8f, line = size * 1.3f;
    wheelText(tr("Volume ") + std::to_string(g_volShown * 10) + "%", cx, y + line * 0.8f, size, room, shown * g_num[kTextOpacity]);
    seekBar(cx, y + line * 1.3f + seekRoom() / 2, room, static_cast<float>(g_volShown), static_cast<float>(radiovolume::kMost), rgb, true, shown * g_num[kSeekOpacity], false);
}

// A line of the text in the middle. size: its own size beside Text Size (Station Name Size and the like), 1 at 100 %.
struct MidLine {
    std::string text;
    float size;
};
// How high the lines are together. step: a line's height at 100 %.
float midHeight(const std::vector<MidLine>& lines, float step) {
    float all = 0;
    for (const MidLine& l : lines) all += step * l.size;
    return all;
}

// The middle of the wheel on the On Demand page: show, episode, seek bar, buttons.
// controls: gets the lines of controls, which the wheel draws with its own.
void podText(const Slot& s, float cx, float cy, float room, float shown, bool pad, std::vector<std::string>* controls) {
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
    const float fine = size * 0.66f, opacity = shown * g_num[kTextOpacity];

    std::vector<MidLine> lines;
    std::vector<std::string> hints;
    if (g_on[kShowStation]) lines.push_back({g_on[kStationCaps] ? upper(s.label.c_str()) : s.label, g_num[kStationSize]});
    if (kEpisode[ep].number == kAlbum) {  // the song the album is at, once the game has it loaded
        const Song none;
        const Song& song = p.ep == ep ? songOn(podStation()) : none;
        for (bool artist : {g_on[kArtistFirst], !g_on[kArtistFirst]}) {
            const std::string& t = artist ? song.artist : song.title;
            if (!t.empty() && g_on[artist ? kShowArtist : kShowTitle])
                lines.push_back({g_on[artist ? kArtistCaps : kTitleCaps] ? upper(t.c_str()) : t, g_num[artist ? kArtistSize : kTitleSize]});
        }
    } else if (g_on[kShowTitle]) lines.push_back({g_on[kTitleCaps] ? upper(title.c_str()) : title, g_num[kTitleSize]});
    if (g_on[kHints]) {
        if (all.size() > 1) {
            size_t n = 0;
            while (n < all.size() && all[n] != ep) ++n;
            const std::string prev = pad ? padIcon(g_pad.name[3]) : keyIcon(g_podKeyName[kPrevKey]);
            const std::string next = pad ? padIcon(g_pad.name[2]) : keyIcon(g_podKeyName[kNextKey]);
            const std::string keys = prev.empty() ? next : next.empty() ? prev : prev + " / " + next;
            if (!keys.empty())
                hints.push_back(keys + tr(prev.empty() ? ": Next Episode (" : next.empty() ? ": Previous Episode (" : ": Episode (") +
                                std::to_string(n + 1) + tr(" of ") + std::to_string(all.size()) + ")");
        }
        const std::string play = pad ? padIcon(g_pad.name[4]) : keyIcon(g_podKeyName[kPlayKey]);
        std::string skip = pad ? padIcon(g_pad.name[5]) + " / " + padIcon(g_pad.name[6]) : mouseIcon('R') + " / " + mouseIcon('L');
        if (pad && (g_pad.name[5].empty() || g_pad.name[6].empty())) skip = padIcon(g_pad.name[5]) + padIcon(g_pad.name[6]);
        std::string line = play.empty() ? "" : play + tr(playing ? ": Pause" : ": Play");
        if (len > 0 && !skip.empty()) line += (line.empty() ? "" : "     ") + skip + tr(": Skip");
        if (!line.empty()) hints.push_back(line);
    }
    controls->insert(controls->begin(), hints.begin(), hints.end());
    hints.clear();
    if (g_podMem[ep].done) hints.push_back(tr("Finished"));
    const bool seek = len > 0 && g_on[kSeekBar];
    const float bar = seek ? seekRoom() : 0, hint = fine * 1.25f;
    // y: the top of what comes next
    float y = cy - (midHeight(lines, step) + bar + hint * static_cast<float>(hints.size())) / 2;
    for (auto& l : lines) {
        wheelText(l.text, cx, y + step * l.size / 2, size * l.size, room, opacity);
        y += step * l.size;
    }
    if (seek) {
        seekBar(cx, y + bar / 2 - step * 0.075f, room, at, len, g_seekRing ? stationRgb(s) : g_seekRgb, playing, shown * g_num[kSeekOpacity]);
        y += bar;
    }
    y += hint / 2;
    for (auto& t : hints) {
        wheelText(t, cx, y, fine, room, opacity * 0.85f);
        y += hint;
    }
    volumeBar(cx, y - hint / 2, room, g_seekRing ? stationRgb(s) : g_seekRgb, shown);
}

// The custom radio's own keys for Custom (its radio.ini, [keys] of any section), as "Home / End: Song" lines.
// Only those that work anywhere: its pad_wheel_ buttons are for the game's own wheel.
std::vector<std::string> customKeysNow(bool pad);
std::vector<std::string> customKeys(bool pad) {  // read again every two seconds, not every frame
    static std::vector<std::string> keep[2];
    static ULONGLONG at[2] = {0, 0};
    if (GetTickCount64() >= at[pad]) {
        keep[pad] = customKeysNow(pad);
        at[pad] = GetTickCount64() + 2000;
    }
    return keep[pad];
}
std::vector<std::string> customKeysNow(bool pad) {
    const std::string ini = g_dir + "..\\plugins\\gta6-custom-radio\\radio.ini";
    auto get = [&](const char* key) {
        char buf[64] = {};
        // its keys sit in sections of their own, or none: read the file line by line
        if (FILE* f = fopen(ini.c_str(), "r")) {
            char line[512];
            const size_t n = strlen(key);
            while (fgets(line, sizeof line, f))
                if (!strncmp(line, key, n) && line[n] == '=') {
                    snprintf(buf, sizeof buf, "%s", line + n + 1);
                    buf[strcspn(buf, "\r\n;")] = 0;
                    break;
                }
            fclose(f);
        }
        std::string v = buf;
        while (!v.empty() && v.back() == ' ') v.pop_back();
        static const char* const nice[][2] = {{"PGUP", "PgUp"}, {"PGDN", "PgDn"}, {"HOME", "Home"}, {"END", "End"},
                                              {"PAUSE", "Pause Break"}, {"INSERT", "Insert"}, {"DELETE", "Delete"},
                                              {"NUMPLUS", "Num +"}, {"NUMMINUS", "Num -"}};
        for (auto& k : nice)
            if (v == k[0]) return std::string(k[1]);
        return v;
    };
    const char* const p = pad ? "pad_" : "key_";
    std::vector<std::string> parts;
    // one control each, named as the Custom Radio's own list of controls names them
    static const char* const one[][2] = {{"pause", "Play / Pause"}, {"repeat", "Repeat Song"}, {"next_track", "Next Song"}, {"prev_track", "Previous Song"},
                                         {"scrub_fwd", "Seek Forward"}, {"scrub_back", "Seek Back"}, {"vol_up", "Volume Up"}, {"vol_down", "Volume Down"},
                                         {"next_source", "Next Source"}, {"prev_source", "Previous Source"}};
    for (auto& c : one)
        if (const std::string k = get((std::string(p) + c[0]).c_str()); !k.empty()) parts.push_back(comboIcons(pad, k) + ": " + tr(c[1]));
    std::vector<std::string> lines;
    for (size_t i = 0; i < parts.size(); i += 3) {
        std::string l;
        for (size_t k = i; k < parts.size() && k < i + 3; ++k) l += (l.empty() ? "" : "     ") + parts[k];
        lines.push_back(l);
    }
    return lines;
}

void drawWheel(const std::vector<Slot>& slots, int sel, float shown, bool large, bool pad, const std::vector<std::string>& hints) {
    if (sel >= 0 && sel < static_cast<int>(slots.size())) g_stationNow = stationRgb(slots[sel]);
    if (g_textRing) g_textRgb = g_stationNow;
    const float aspect = windowAspect();
    const float cx = g_num[kWheelX], cy = g_num[kWheelY], scale = g_num[kWheelSize];
    const bool round = g_on[kRound];
    // ring radius and badge sizes, as fractions of window height
    // Station Spacing: how far the stations are from each other. Their line grows and shrinks; the logos keep their
    // size, and overlap when it is set low.
    const float R = scale * (round ? 0.32f : 0.345f) * g_num[kSpacing];
    // the square is as long round as the circle, so the stations are as far apart on both
    const int square = g_shape;
    const float reach = R * squareHalf(square);  // from the middle to the line of stations, straight up or sideways
    // more stations can be picked up in the game: past 24 the badges shrink to stay clear of each other
    const int n = static_cast<int>(slots.size());
    // between two neighbours at 100 % spacing; on the square some sides hold a station more than others, and the closest count
    const float gap = (square == 2 ? wheelGap(2, n) * reach / scale : 2 * R / scale * std::sin(kPi / n)) / (std::max)(g_num[kSpacing], 0.1f);
    // Logo Size: every logo larger or smaller, on a wheel that keeps its size
    const float fit = scale * (std::min)(large ? 1.6f : 1.0f, round ? gap / 0.080f : gap * 0.7071f / 0.0635f) * g_num[kLogoSize];
    const float badgeH = fit * g_num[kUnselectedSize] * (round ? 0.078f : 0.064f);
    const float selH = fit * g_num[kSelectedSize] * (round ? 0.090f : 0.080f);
    auto toX = [&](float hfrac) { return hfrac / aspect; };  // height units -> width units

    drawRect(0, 0, 1, 1, static_cast<uint32_t>(255 * g_num[kDim] * shown));  // the scene a little darker, so the text reads in daylight

    if (g_on[kBack]) {  // the background: the wheel's shape, a little past the logos, and a line around it
        const float half = (reach + selH / 2 + 0.025f * scale) * g_num[kBackSize], past = half - reach;
        // its corners run alongside the stations' line; in hundredths, so a slider doesn't make a picture per step
        const int corner = square == 1 ? static_cast<int>((squareCorner(1) * reach + (std::max)(past, 0.0f)) / half * 50 + 0.5f) * 2 : square ? 0 : 100;
        auto layer = [&](uint32_t rgb, int line, int res, float opacity) {
            if (opacity <= 0) return;
            char name[64];
            snprintf(name, sizeof name, "back2_%d_%d_%06X.png", corner, line, rgb);
            const int tex = barTexture(name, [=](const std::string& p) { return writeWheelBack(p, res, corner / 100.0f, rgb, line / 4.0f * res / 1024); });
            // the picture keeps a pixel clear of its edge on every side
            const float size = 2 * half * res / (res - 2.0f);
            if (tex >= 0) drawImage(tex, cx - toX(size / 2), cy - size / 2, toX(size), size, opacity);
        };
        const uint32_t backRgb = g_backStation ? g_stationNow : g_backRgb, borderRgb = g_borderStation ? g_stationNow : g_borderRgb;
        if (square == 2) {  // sharp corners: plain rectangles, the line inside the edge
            const float line = (std::max)(0.005f * half * g_num[kBorderWidth], 0.001f);
            auto tone = [&](uint32_t c, float a) { return c << 8 | static_cast<uint32_t>(255 * (std::min)(a, 1.0f) * shown); };
            drawRect(cx - toX(half), cy - half, toX(2 * half), 2 * half, tone(backRgb, g_num[kBackOpacity]));
            if (g_num[kBorderOpacity] > 0) {
                const uint32_t c = tone(borderRgb, g_num[kBorderOpacity]);
                drawRect(cx - toX(half), cy - half, toX(2 * half), line, c);
                drawRect(cx - toX(half), cy + half - line, toX(2 * half), line, c);
                drawRect(cx - toX(half), cy - half + line, toX(line), 2 * (half - line), c);
                drawRect(cx + toX(half - line), cy - half + line, toX(line), 2 * (half - line), c);
            }
        } else {
            // small pictures: with Same as Station there is one for each station's colour
            layer(backRgb, 0, 256, shown * g_num[kBackOpacity]);
            // the line is as wide beside the background at any size: 2.5 thousandths of it at 100 %; `line` in quarters of that
            layer(borderRgb, (std::max)(static_cast<int>(10 * g_num[kBorderWidth] + 0.5f), 1), 512, shown * g_num[kBorderOpacity]);
        }
    }

    auto badge = [&](int i) {
        float ux, uy;
        wheelSpot(square, i, n, ux, uy);
        float x = cx + toX(reach * ux), y = cy + reach * uy;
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
            const bool show = slots[i].show >= 0 || slots[i].car >= 0;
            wheelText(slots[i].station == kOff ? "OFF" : show ? slots[i].label : std::to_string(slots[i].station + 1), x, y,
                      h * (show ? 0.2f : 0.36f), h, opacity);
        }
        // the cancel sign is round in both looks
        const int ring = isSel ? ringTexture(round || slots[i].station == kOff, ringRgb(slots[i])) : -1;
        if (ring >= 0) {  // its hole stays the same size, so a thicker one grows outwards
            const float size = (h + 0.010f * fit) * ringGrowth() * 72 / 79;
            drawImage(ring, x - toX(size / 2), y - size / 2, toX(size), size, shown);
        }
        if (slots[i].favorite && g_on[kStars] && g_texStar >= 0) {
            const float size = h * 0.42f, off = h * (round ? 0.36f : 0.42f);
            drawImage(g_texStar, x + toX(off - size / 2), y - off - size / 2, toX(size), size, shown);
        }
    };
    for (int i = 0; i < n; ++i)
        if (i != sel) badge(i);
    badge(sel);  // larger, so over its neighbours

    // the controls: in a bottom corner of the screen, or under the ring (ControlsAlign)
    auto controls = [&](const std::vector<std::string>& list) {
        if (list.empty()) return;
        const float fine = 0.032f * g_num[kTextSize] * 0.66f * g_num[kControlsSize], line = fine * 1.45f, n = static_cast<float>(list.size() - 1);
        RECT c{};
        HWND w = GetForegroundWindow();
        if (!w || !GetClientRect(w, &c) || c.bottom < 400) c = {0, 0, 1920, 1080};
        const float edge = 0.03f * c.bottom / c.right;  // as far from the side as from the bottom
        const float x = g_hintAlign < 0 ? edge : g_hintAlign > 0 ? 1 - edge : cx;
        const float y0 = g_hintAlign ? 0.97f - line / 2 - line * n : (std::min)(cy + reach + selH / 2 + 0.03f, 0.975f - line * n);
        for (size_t i = 0; i < list.size(); ++i)
            wheelText(list[i], x, y0 + line * static_cast<float>(i), fine, 1.5f, shown * g_num[kTextOpacity] * 0.85f, g_hintAlign, true);
    };

    // the picked station's name, song and artist in the middle, one size, shrunk to fit inside the ring
    const Slot& s = slots[sel];
    if (s.show >= 0) {
        std::vector<std::string> all = hints;
        podText(s, cx, cy, 2 * (reach - selH / 2) - 0.03f, shown, pad, &all);
        return controls(all);
    }
    controls(hints);
    if (s.car >= 0) {  // what it is, and how it is now
        std::vector<MidLine> lines{{g_on[kStationCaps] ? upper(s.label.c_str()) : s.label, g_num[kTitleSize]}};
        const Vehicle now = vehicle::mine();
        if (s.car != vehicle::kClose && now.valid()) {
            const char* word = tr(vehicle::state(now, s.car).word);
            lines.push_back({g_on[kArtistCaps] ? upper(word) : word, g_num[kArtistSize]});
        }
        const float step = 0.037f * g_num[kTextSize] * g_num[kTextSpacing], room = 2 * (reach - selH / 2) - 0.03f;
        float y = cy - midHeight(lines, step) / 2;
        for (auto& l : lines) {
            wheelText(l.text, cx, y + step * l.size / 2, 0.032f * g_num[kTextSize] * l.size, room, shown * g_num[kTextOpacity]);
            y += step * l.size;
        }
        return;
    }
    const Song none;
    const Song& song = s.station == kOff ? none : songOn(s.station);
    std::vector<MidLine> lines;
    auto add = [&](const std::string& t, bool caps, float size) {
        if (!t.empty()) lines.push_back({caps ? upper(t.c_str()) : t, size});
    };
    if (g_on[kShowStation]) add(s.station == kOff ? offLabel() : s.label, g_on[kStationCaps], g_num[kStationSize]);
    for (bool artist : {g_on[kArtistFirst], !g_on[kArtistFirst]}) {
        if (artist && g_on[kShowArtist]) add(song.artist, g_on[kArtistCaps], g_num[kArtistSize]);
        if (!artist && g_on[kShowTitle]) add(song.title, g_on[kTitleCaps], g_num[kTitleSize]);
    }
    const float step = 0.037f * g_num[kTextSize] * g_num[kTextSpacing], room = 2 * (reach - selH / 2) - 0.03f;
    // How far into its song the station is: the game keeps each station going, played or not. Custom's comes
    // from the Custom Radio mod, while it plays (the game's is the hidden song Custom's sound replaces).
    float at = 0, len = 0;
    if (g_on[kSeekBar] && s.station != kOff && s.station >= 0) {
        if (isSpotify(s.station)) {  // from Windows' media controls
            nowplaying::want();
            if (song.title.empty() || !nowplaying::time(at, len)) len = 0;
        } else if (isCustom(s.station)) {
            if (heardStation() != s.station || !radioLinkTime(at, len)) len = 0;
        } else if (s.id && (!song.title.empty() || !song.artist.empty())) {  // a song, not the DJ or an ad
            len = vh::invoke<float>(0xBD161DCEA2827A85ull, s.id);  // _GET_CURRENT_TRACK_DURATION
            at = vh::invoke<float>(0x9F04FC8DDB7DC4CAull, s.id);   // _GET_CURRENT_TRACK_TIME
            // in a mix: the song's own part of it
            Radio r;
            uint32_t from = 0, to = 0;
            if (len > 1 && at >= 0 && songSiteOk() && findRadio(s.station, r) && r.station &&
                mixSpan(r.station, static_cast<uint32_t>(at * 1000.0), from, to)) {
                const float end = to ? to / 1000.0f : len;
                at -= from / 1000.0f;
                len = end - from / 1000.0f;
            }
        }
        // up to six hours: should a mix's songs not be found, the bar is for the whole mix (Worldwide FM: two hours)
        if (!(len > 1 && len < 21600 && at >= 0)) len = 0;
    }
    const float bar = len > 0 ? seekRoom() : 0;
    float y = cy - (midHeight(lines, step) + bar) / 2;  // the top of what comes next
    for (auto& l : lines) {
        wheelText(l.text, cx, y + step * l.size / 2, 0.032f * g_num[kTextSize] * l.size, room, shown * g_num[kTextOpacity]);
        y += step * l.size;
    }
    if (len > 0) seekBar(cx, y + bar / 2, room, at, len, g_seekRing ? stationRgb(s) : g_seekRgb, true, shown * g_num[kSeekOpacity]);
    volumeBar(cx, y + bar, room, g_seekRing ? stationRgb(s) : g_seekRgb, shown);
}

// Slow motion while the wheel is open. At 100 % the game's speed isn't touched, so it stays as another mod set it.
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
// The blur behind the game's own radio menu is another of those effects: 0x9BE663D3 (its name isn't known; seen in the
// list of playing effects, head at rva 0xAB76268, while that menu was open). BlurEffect in the ini names another.
const Hash kBlurEffect = 0x9BE663D3;

// The effect named by an ini key: a name (the natives take its joaat) or the hash itself as 0x and 8 hex digits.
Hash effectHash(const char* key, Hash usual) {
    const std::string name = iniGet("RadioWheel", key, "");
    if (name.empty()) return usual;
    if (name.size() > 2 && name[0] == '0' && (name[1] == 'x' || name[1] == 'X')) return static_cast<Hash>(strtoul(name.c_str() + 2, nullptr, 16));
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

// One screen effect played while the wheel is open.
struct ScreenFx {
    const char* what;
    const char* key;  // the ini key that names another effect
    Hash usual;
    int strength;     // index in g_num
    Hash on = 0;      // the effect started here, 0: none
    Hash ending = 0;  // the effect told to finish here; it plays its ending for about a second
    ULONGLONG started = 0;
    float sent = 1;   // the strength the game has; starting the effect sets it to 1
    bool told = false;

    // Ends the effect the way Focus ends: the game plays the effect's own ending, then removes it. The native list calls
    // this one FORCE_EXPOSURE_READBACK (a guess there); its code at rva 0x3C088B0 queues the effect player's "finish"
    // command (3). _ANIMPOSTFX_STOP_STACKHASH_POSTFX and _ANIMPOSTFX_STOP_TAG remove the effect at once instead, and
    // turning its strength down makes the colours jump before the brightness follows: a flash.
    void stop() {
        if (!on) return;
        vh::invoke<void>(0x03A0BBFA38903B3Dull, on);
        ending = on;
        on = 0;
    }
    // Called each frame.
    void frame(bool want) {
        if (ending && !GRAPHICS::_ANIMPOSTFX_IS_STACKHASH_PLAYING(ending)) ending = 0;
        if (!want) return stop();
        if (!on) {
            const Hash effect = effectHash(key, usual);
            // Playing already: the game's own (Focus is on), unless it is the ending of the wheel's last one, which starts over.
            if (effect != ending && GRAPHICS::_ANIMPOSTFX_IS_STACKHASH_PLAYING(effect)) return;
            GRAPHICS::_ANIMPOSTFX_PLAY_TAG(effect);
            on = effect;
            ending = 0;
            started = GetTickCount64();
            sent = 1;
        }
        if (g_num[strength] != sent) {
            sent = g_num[strength];
            GRAPHICS::_ANIMPOSTFX_SET_STRENGTH(static_cast<int>(on), sent);
        }
        if (!told && GetTickCount64() - started > 500) {
            told = true;
            logf("%s: effect %08X %s", what, static_cast<unsigned>(on),
                 GRAPHICS::_ANIMPOSTFX_IS_STACKHASH_PLAYING(on) ? "plays" : "was started but isn't playing");
        }
    }
};
ScreenFx g_filter{"filter", "FilterEffect", kFocusEffect, kFilterStrength};
ScreenFx g_blur{"blur", "BlurEffect", kBlurEffect, kBlurStrength};

void stopFilter() {
    g_filter.stop();
    g_blur.stop();
}

// Which buttons the controls show, each tick
void padStyleTick(WORD sony, WORD all) {
    static padkind::Tracker pad;
    static ULONGLONG next = 0;
    static int told = -1;
    const ULONGLONG now = GetTickCount64();
    pad.tick(sony, all, padreader::live(), now, padkind::devices);
    int kind = pad.kind;
    if (!kind) {  // nothing pressed yet
        static int guess = 0;
        if (now >= next) guess = padkind::guess(), next = now + 3000;
        kind = guess;
    } else if (kind != told) {
        logf("controller: %s in use", (told = kind) == padkind::kPlayStation ? "a PlayStation pad" : "an Xbox pad, or one like it,");
    }
    g_psPad = g_padStyle == 2 || (g_padStyle == 0 && kind == padkind::kPlayStation);
}

// The controller's way in: hold D-pad Left (PadComboPress), which is the game's own radio menu. With LB (PadComboHold)
// held first, D-pad Left is left to the game and its menu comes up instead.
// With ViceHook's blockGamePad (patches/vicehook-block-game-pad.patch) the wheel's buttons are kept from the game, and
// the right stick until it's back in the middle; without it the game sees them too.
class PadCombo {
public:
    bool held = false;       // D-pad Left is down for the wheel, and has been for PadHoldTime: it should be open
    bool tapped = false;     // let go before that, this frame
    bool away = false;       // one of the game's menus is up: the button is the game's
    bool spotify = false;    // X and B change Spotify's song, by the Spotify mod
    VhPad pad{};
    WORD pressed = 0;  // of the wheel's own buttons below, since the last frame
    // The radio pages' buttons as they are now, and the volume's: with the RadioVolume mod its two buttons change the
    // volume, and what the wheel had on them goes to the shoulder buttons.
    WORD star = 0, move = 0, power = 0, volume = 0;
    std::string starName, moveName, powerName;

    void tick(bool open, bool pods) {
        static const auto block = reinterpret_cast<void (*)(WORD, BOOL)>(
            GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "blockGamePad"));
        static bool told = false;
        if (!block && !told) logf("this ViceHook.dll has no blockGamePad: the game sees the wheel's controller buttons too");
        told = true;
        if (!getPadState(&pad)) pad = {};
        const WORD sony = padreader::merge(&pad);
        // The game's own pad comes last. A ViceHook with blockGamePad keeps buttons from it, so it is no guide there.
        if (!block && g_sitesOk) gamepad::merge(g_base, &pad);
        padStyleTick(sony, pad.buttons);
        const bool lb = pad.buttons & g_pad.hold, left = pad.buttons & g_pad.press;
        const ULONGLONG now = GetTickCount64();
        const bool usable = g_on[kPadCombo] && !away;
        tapped = usable && !left && wasLeft_ && !gameMenu_ && !held;
        if (!left) gameMenu_ = false;
        else if (!wasLeft_) gameMenu_ = lb, downAt_ = now;  // LB first: the game's own menu, until D-pad Left is let go
        wasLeft_ = left;
        held = usable && left && !gameMenu_ && now - downAt_ >= static_cast<ULONGLONG>(g_num[kPadHold]);
        const WORD podButtons = g_pad.page | g_pad.play | g_pad.next | g_pad.prev | g_pad.back | g_pad.ahead;
        share(pods, podButtons);
        const WORD mine = !open ? 0 : pods ? podButtons | (held ? volume : 0) : held ? g_pad.page | power | volume | (g_on[kEdit] ? star | move : 0) : 0;
        pressed = pad.buttons & ~last_ & mine;
        spotify = open && !pods && spotifyButtons(pad.buttons);
        if (spotify) pressed &= ~0x6000;  // X and B
        if (spotify && (volume & 0x6000)) volume = 0;
        last_ = pad.buttons;
        // The wheel's own buttons and the four face buttons are kept from the game while the wheel is up (a press
        // meant for the wheel would punch, jump or brake), and each until it is let go, also after the wheel closed.
        const WORD face = open && held ? 0xF000 : 0;
        kept_ = mine | face | (kept_ & pad.buttons);
        if (!block) {
            // Without blockGamePad what the game has mapped to D-pad Left, its radio menu among it, is switched off
            // while the button is the wheel's, and the right stick's (the camera) while the wheel is open and until
            // the stick is back in the middle (srcblock.h). The same for the buttons kept above. Of the d-pad only
            // Left is known there.
            static const bool can = g_sitesOk && memcmp(g_base + 0x1D6990, "\x88\x51\x41\x8B\x41\x1C", 6) == 0;
            static bool said = false;
            if (!can && !said) logf("the game's input table isn't build 1.0.2.1's: the game sees the wheel's controller buttons too");
            said = true;
            if (!can) return;
            if (open && held) closedAt_ = now;
            else if (std::abs(static_cast<int>(pad.thumbRX)) + std::abs(static_cast<int>(pad.thumbRY)) < 9000 || now - closedAt_ > 1000) closedAt_ = 0;
            if (usable && wheelUsable() && left && !gameMenu_ && g_pad.press == 0x0004) srcblock::hold(srcblock::g_left, g_base, srcblock::kPadLeft);
            else srcblock::release(srcblock::g_left, g_base, srcblock::kPadLeft);
            for (auto& b : srcblock::kButtons) {
                if (kept_ & b.pad) srcblock::hold(srcblock::g_button[b.source - 0x3000], g_base, b.source);
                else srcblock::release(srcblock::g_button[b.source - 0x3000], g_base, b.source);
            }
            if (closedAt_) {
                srcblock::hold(srcblock::g_stickX, g_base, srcblock::kRightX);
                srcblock::hold(srcblock::g_stickY, g_base, srcblock::kRightY);
            } else {
                release(false);
            }
            return;
        }
        if (open) {
            blocking_ = left;
            closedAt_ = now;
        }
        if (!left) blocking_ = false;
        // a stick still pushed as the wheel closes would jerk the camera
        if (!open && (std::abs(static_cast<int>(pad.thumbRX)) + std::abs(static_cast<int>(pad.thumbRY)) < 9000 ||
                      now - closedAt_ > 1000))
            closedAt_ = 0;
        WORD buttons = kept_ | (blocking_ ? g_pad.press : 0);
        if (usable && wheelUsable()) {
            // ahead of the press, so that the game never sees its first frame
            if (!lb && !gameMenu_) buttons |= g_pad.press;
            // the game's menu is D-pad Left alone: with LB it would be on its weapon wheel
            if (gameMenu_ || (lb && !left)) buttons |= g_pad.hold;
        }
        if (buttons || closedAt_) block(buttons, closedAt_ != 0);
    }

    // Which button does what with the RadioVolume mod there. The On Demand page and the page button go before it.
    void share(bool pods, WORD podButtons) {
        star = g_pad.star, move = g_pad.move, power = g_pad.power, volume = 0;
        starName = g_pad.starName, moveName = g_pad.moveName, powerName = g_pad.powerName;
        if (radiovolume::level() < 0) return;
        const WORD its = radiovolume::g_keys.pads();
        if (its & (g_pad.press | (pods ? podButtons : g_pad.page))) return;
        volume = its;
        if (pods) return;
        const struct { WORD* bit; std::string* name; } own[] = {{&star, &starName}, {&power, &powerName}, {&move, &moveName}};
        for (auto& o : own) {
            if (!(*o.bit & its)) continue;
            *o.bit = 0;
            o.name->clear();
            for (const char* free : {"LB", "RB"}) {
                const WORD b = padFromName(free);
                if (b & (its | g_pad.press | g_pad.page | star | move | power)) continue;
                *o.bit = b;
                *o.name = free;
                break;
            }
        }
    }

    // Hands back what was switched off for the wheel: on unload too
    void release(bool all = true) {
        if (all) srcblock::release(srcblock::g_left, g_base, srcblock::kPadLeft);
        srcblock::release(srcblock::g_stickX, g_base, srcblock::kRightX);
        srcblock::release(srcblock::g_stickY, g_base, srcblock::kRightY);
    }

private:
    WORD last_ = 0, kept_ = 0;
    bool wasLeft_ = false;
    ULONGLONG downAt_ = 0;
    bool gameMenu_ = false;
    bool blocking_ = false;
    ULONGLONG closedAt_ = 0;  // last time the wheel was open; 0: the stick is the game's
};

// The volume with the RadioVolume mod there, each frame the wheel is up (radiovolume.h)
void volumeTick(const PadCombo& combo, bool pods, bool menu) {
    static ULONGLONG lastFrame = 0, changedAt = 0, stepAt = 0;
    static int was = -1;
    static WORD padWas = 0;
    const ULONGLONG now = GetTickCount64();
    if (now - lastFrame > 500) was = -1, changedAt = 0, padWas = 0xFFFF;  // just opened
    lastFrame = now;
    int level = radiovolume::level();
    const radiovolume::Keys& k = radiovolume::g_keys;
    const int vk[2] = {k.up, k.down};
    // in Kerosene's menu the arrow keys are the menu's
    const bool keys = level >= 0 && !menu && vk[0] != g_key && vk[1] != g_key;
    for (int i = 0; i < 2; ++i) g_volVk[i] = keys ? vk[i] : 0;
    g_volKeys = keys;
    g_volShown = -1;
    if (level < 0) return;
    if (keys)
        for (const int key : vk) blockGameKey(key);

    // On a page where the mod's buttons are the wheel's for something else, what the mod does with them is put back.
    const bool padIsIts = combo.held && radiovolume::padIsIts();
    if (pods && padIsIts && !combo.volume && was >= 0 && level != was) radiovolume::set(level = was);

    const WORD down = combo.held ? combo.pad.buttons & combo.volume : 0, fresh = down & ~padWas;
    padWas = combo.pad.buttons;
    const bool byPad = !padIsIts && down != 0;
    const int up = g_volPresses[0].exchange(0) > 0 || (byPad && (fresh & k.padUp)), low = g_volPresses[1].exchange(0) > 0 || (byPad && (fresh & k.padDown));
    const int holdUp = g_volHeld[0].load() || (byPad && (down & k.padUp)), holdLow = g_volHeld[1].load() || (byPad && (down & k.padDown));
    const bool press = up != low;
    if (press || (holdUp != holdLow && !up && !low && now >= stepAt)) {
        stepAt = now + (press ? 350 : 160);
        const int next = (std::min)((std::max)(level + ((press ? up : holdUp) ? 1 : -1), 0), radiovolume::kMost);
        if (next != level) radiovolume::set(next);
        level = next;
        changedAt = now;  // also at either end, to show that it is one
    }
    if (was >= 0 && level != was) changedAt = now;  // the mod's doing too
    was = level;
    if (changedAt && now - changedAt < 1800 && !radiovolume::sliderIsIts()) g_volShown = level;
}

// ---- the player's order, favorites and hidden stations ------------------------------------------------------------
StationPrefs g_stations;  // stations.txt
FILETIME g_stationsSeen{};

std::string stationsPath() { return g_dir + "RadioWheel\\stations.txt"; }

FILETIME savedAt(const std::string& path) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    return GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &d) ? d.ftLastWriteTime : FILETIME{};
}

void readStations() {
    g_stationsSeen = savedAt(stationsPath());
    g_stations = loadStations(stationsPath());
}

void keepStations() {
    if (!saveStations(stationsPath(), g_stations)) logf("stations.txt could not be written (error %lu)", GetLastError());
    g_stationsSeen = savedAt(stationsPath());
}

// Someone else saved or deleted it: by hand, or the Menyoo page.
bool stationsChanged() {
    static ULONGLONG next = 0;
    const ULONGLONG now = GetTickCount64();
    if (now < next) return false;
    next = now + 300;
    const FILETIME t = savedAt(stationsPath());
    if (CompareFileTime(&t, &g_stationsSeen) == 0) return false;
    readStations();
    return true;
}

bool anyFavorite() {
    for (const StationPref& s : g_stations)
        if (s.state == kFavorite) return true;
    return false;
}

#include "kerosene.h"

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

// ---- self test ---------------------------------------------------------------------------------------------
// With a file RadioWheel\selftest.txt beside the plugin, the wheel tries itself out once the game is in the world:
// it reads the radio, switches to another station and back, and shows itself for a few seconds. Every step goes to
// RadioWheel.log as "selftest: ...", so a game layer can be checked without anyone at the keyboard.

std::atomic<bool> g_selfOpen{false};  // the wheel is shown by the test: closing it tunes nothing

// After the test, for screenshots: while a file RadioWheel\show.txt is there the wheel stays up, with the settings
// as RadioWheel.ini has them at that moment. A line "tune <n>" in it tunes to that station first, "scroll <n>" turns
// the mouse wheel that many notches (the pages) once the wheel is up.
// Screenshot staging, also only with selftest.txt there: RadioWheel\scene.txt is run once and removed. Lines:
//   goto <x> <y>      to the road nearest that spot, vehicle and all
//   car <model key>   a new vehicle here, the player at its wheel (the one before is deleted if this made it)
//   calm              never wanted, and everyone leaves the player alone
//   switch <n> [<s>]  switches one of vehicle::Item (0: none) and logs how all of them are, 3 or s seconds later
//   model <hash>      SET_PLAYER_MODEL
//   time <h> <m>      the clock
//   turn <degrees>    turns the vehicle on the spot
//   who               logs the player's character, model and place
void selfScene() {
    const std::string path = g_dir + "RadioWheel\\scene.txt";
    FILE* f = fopen(path.c_str(), "r");
    if (!f) return;
    static Vehicle mine{};
    char line[128];
    while (fgets(line, sizeof line, f)) {
        const Ped me = PLAYER::PLAYER_PED_ID();
        float x = 0, y = 0, deg = 0;
        unsigned long long key = 0;
        int h = 0, m = 0;
        if (sscanf(line, "goto %f %f", &x, &y) == 2) {
            const bool riding = PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) != FALSE;
            const Entity what = riding ? PED::GET_VEHICLE_PED_IS_USING(me, FALSE) : me;
            Vector3 at{};
            at.x = x, at.y = y, at.z = 60.0f;
            ENTITY::FREEZE_ENTITY_POSITION(what, TRUE);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(what, at, FALSE, FALSE, FALSE, 0.0f);
            Vector3 node{};
            uint64_t heading = 0;
            bool found = false;
            for (int i = 0; i < 40 && !found; ++i) {  // the roads there load in
                STREAMING::REQUEST_COLLISION_AT_COORD(at);
                WAIT(500);
                for (int type = 0; type < 3 && !found; ++type) {
                    node = {}, heading = 0;
                    found = PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(at, reinterpret_cast<Any>(&node), reinterpret_cast<Any>(&heading), type, 3.0f, FALSE) != FALSE && (node.x != 0 || node.y != 0);
                }
                if (!found) {
                    const int id = PATHFIND::GET_NTH_CLOSEST_VEHICLE_NODE_ID_WITH_HEADING(at, 1, reinterpret_cast<Any>(&node), reinterpret_cast<Any>(&heading), 1, 3.0f, FALSE);
                    if (PATHFIND::IS_VEHICLE_NODE_ID_VALID(id)) {
                        PATHFIND::GET_VEHICLE_NODE_POSITION(id, reinterpret_cast<Any>(&node));
                        found = node.x != 0 || node.y != 0;
                    }
                }
                if (!found && i >= 6) {  // no road answer: the ground itself, from above
                    Vector3 from = at, normal{};
                    from.z = 200.0f;
                    uint64_t z = 0;
                    if (MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(from, reinterpret_cast<Any>(&z), reinterpret_cast<Any>(&normal))) {
                        float gz = 0;
                        memcpy(&gz, &z, sizeof gz);
                        node = at, node.z = gz;
                        found = true;
                        logf("scene: ground at %.1f", gz);
                    }
                }
            }
            float hd = 0;
            memcpy(&hd, &heading, sizeof hd);
            if (found) {
                node.z += 1.0f;
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(what, node, FALSE, FALSE, FALSE, 0.0f);
                ENTITY::SET_ENTITY_HEADING(what, hd);
            }
            WAIT(3000);
            ENTITY::FREEZE_ENTITY_POSITION(what, FALSE);
            if (riding) VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(what, FALSE, 0, FALSE);
            logf("scene: goto %.1f %.1f: %s %.1f %.1f %.1f heading %.0f", x, y, found ? "road at" : "no road near, left at", node.x, node.y, node.z, hd);
        } else if (sscanf(line, "car %llx", &key) == 1) {
            const Vector3 at = ENTITY::GET_ENTITY_COORDS(me, TRUE);
            const bool riding = PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) != FALSE;
            const Entity old = riding ? PED::GET_VEHICLE_PED_IS_USING(me, FALSE) : Entity{};
            const float hd = ENTITY::GET_ENTITY_HEADING(riding ? old : me);
            Vector3 up = at;
            up.z += 30.0f;
            if (riding) {  // out of the way of the new one
                ENTITY::FREEZE_ENTITY_POSITION(old, TRUE);
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(old, up, FALSE, FALSE, FALSE, 0.0f);
            }
            Vehicle v{};
            const BOOL ok = spawnVehicle(key, at, hd, &v);
            if (ok) {
                PED::SET_PED_INTO_VEHICLE(me, v, -1);
                WAIT(500);
                VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE);
                VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(v, FALSE, 0, FALSE);
                VEHICLE::SET_VEHICLE_DIRT_LEVEL(v, 0.0f);
                if (riding && memcmp(&old, &mine, sizeof old) == 0) VEHICLE::DELETE_VEHICLE(reinterpret_cast<Any>(&mine));
                mine = v;
                WAIT(4000);
            } else if (riding) {
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(old, at, FALSE, FALSE, FALSE, 0.0f);
                ENTITY::FREEZE_ENTITY_POSITION(old, FALSE);
            }
            logf("scene: car %llx: %s, radio %s", key, ok ? "made" : "refused", inRadioVehicle() ? "yes" : "no");
        } else if (strncmp(line, "calm", 4) == 0) {
            const Ped player = PLAYER::PLAYER_PED_ID();
            PLAYER::SET_MAX_WANTED_LEVEL(0);
            PLAYER::CLEAR_PLAYER_WANTED_LEVEL(player);
            PLAYER::SET_POLICE_IGNORE_PLAYER(player, TRUE);
            PLAYER::SET_EVERYONE_IGNORE_PLAYER(player, TRUE);
            logf("scene: calm");
        } else if (sscanf(line, "switch %d %f", &h, &y) >= 1) {
            const Vehicle v = vehicle::mine();
            if (h > vehicle::kClose && h < vehicle::kItems && v.valid()) vehicle::turn(v, h);
            for (const ULONGLONG from = GetTickCount64(); GetTickCount64() - from < (y > 0 ? y * 1000 : 3000); WAIT(0)) vehicle::tick();  // doors and the roof take their time
            std::string now;
            for (int i = vehicle::kEngine; i < vehicle::kItems && v.valid(); ++i)
                now += std::string(i == h ? " >" : " ") + vehicle::kName[i] + "=" + (vehicle::has(v, i) ? vehicle::state(v, i).word : "none");
            logf("scene: switch %d:%s", h, v.valid() ? now.c_str() : " no vehicle");
        } else if (sscanf(line, "model %llx", &key) == 1) {
            PLAYER::SET_PLAYER_MODEL(0, static_cast<Hash>(key), FALSE);
            WAIT(2000);
            logf("scene: model %llx asked", key);
        } else if (sscanf(line, "time %d %d", &h, &m) == 2) {
            CLOCK::SET_CLOCK_TIME(h, m, 0, FALSE);
            logf("scene: clock %02d:%02d", h, m);
        } else if (sscanf(line, "at %f %f %f", &x, &y, &deg) == 3) {
            const bool riding = PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) != FALSE;
            const Entity what = riding ? PED::GET_VEHICLE_PED_IS_USING(me, FALSE) : me;
            Vector3 at{};
            at.x = x, at.y = y, at.z = deg;
            ENTITY::FREEZE_ENTITY_POSITION(what, TRUE);  // until the ground there is in
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(what, at, FALSE, FALSE, FALSE, 0.0f);
            for (int i = 0; i < 20; ++i) {
                STREAMING::REQUEST_COLLISION_AT_COORD(at);
                WAIT(500);
            }
            ENTITY::FREEZE_ENTITY_POSITION(what, FALSE);
            if (riding) VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(what, FALSE, 0, FALSE);
            WAIT(1500);
            const Vector3 now = ENTITY::GET_ENTITY_COORDS(what, TRUE);
            logf("scene: at %.1f %.1f %.1f, now %.1f %.1f %.1f", x, y, deg, now.x, now.y, now.z);
        } else if (sscanf(line, "turn %f", &deg) == 1) {
            const bool riding = PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) != FALSE;
            const Entity what = riding ? PED::GET_VEHICLE_PED_IS_USING(me, FALSE) : me;
            ENTITY::SET_ENTITY_HEADING(what, ENTITY::GET_ENTITY_HEADING(what) + deg);
            logf("scene: turned %.0f", deg);
        } else if (!strncmp(line, "who", 3)) {
            const Vector3 at = ENTITY::GET_ENTITY_COORDS(me, TRUE);
            logf("scene: character %08X, model %08X, at %.1f %.1f %.1f heading %.0f, cam %.0f", static_cast<unsigned>(PLAYER::VI_GET_PLAYER_CHARACTER_HASH(0)),
                 static_cast<unsigned>(ENTITY::GET_ENTITY_MODEL(me)), at.x, at.y, at.z, ENTITY::GET_ENTITY_HEADING(me), CAM::GET_GAMEPLAY_CAM_RELATIVE_HEADING());
        }
    }
    fclose(f);
    DeleteFileA(path.c_str());
    logf("scene: done");
}

void selfShow() {
    selfScene();
    static ULONGLONG next = 0, scrollAt = 0;
    static bool shown = false;
    static int scroll = 0;
    const ULONGLONG now = GetTickCount64();
    if (scroll && shown && now >= scrollAt) {
        g_scrolled += scroll > 0 ? 1 : -1;
        scroll += scroll > 0 ? -1 : 1;
        scrollAt = now + 500;
    }
    if (now < next) return;
    next = now + 200;
    const std::string path = g_dir + "RadioWheel\\show.txt";
    const bool there = GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES;
    if (there && !shown) {
        int tune = -1;
        scroll = 0;
        if (FILE* f = fopen(path.c_str(), "r")) {
            char line[64];
            while (fgets(line, sizeof line, f)) {
                sscanf(line, "tune %d", &tune);
                sscanf(line, "scroll %d", &scroll);
            }
            fclose(f);
        }
        if (tune >= 0 && tune < AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS()) {
            tuneTo(tune);
            WAIT(1500);  // its song's name comes up
        }
        logf("selftest: show, station %d, %d notches", heardStation(), scroll);
        scrollAt = now + 2500;
    }
    if (there != shown) g_selfOpen = shown = there;
}

// For the test: the lists of an emitter that has had no request yet, as the game makes them.
void selfEmptyLists(bool station, bool onOff) {
    Radio r;
    if (!siteOk(kLocking) || !siteOk(kFreeLock) || !findRadio(0, r)) return;
    using LockFn = void(__fastcall*)(void*);
    reinterpret_cast<LockFn>(g_base + kTakeLock)(g_base + kAudioLock);
    if (station) memset(r.emitter + 0x290, 0, 16);
    if (onOff) memset(r.emitter + 0x2B0, 0, 16);
    reinterpret_cast<LockFn>(g_base + kFreeLock.rva)(g_base + kAudioLock);
}

void selfTest() {
    static const bool armed = GetFileAttributesA((g_dir + "RadioWheel\\selftest.txt").c_str()) != INVALID_FILE_ATTRIBUTES;
    static int step = armed ? 0 : -1;
    static ULONGLONG at = 0;
    static int from = kOff, fails = 0;
    if (step < 0) {
        if (armed) selfShow();
        return;
    }
    const ULONGLONG now = GetTickCount64();
    auto check = [](bool ok, const char* what) {
        if (!ok) ++fails;
        logf("selftest: %s %s", ok ? "ok  " : "FAIL", what);
        return ok;
    };
    if (step == 0) {  // in the world for ten seconds on end
        const Ped me = PLAYER::PLAYER_PED_ID();
        const bool world = ENTITY::DOES_ENTITY_EXIST(me) && CAM::IS_SCREEN_FADED_IN() && AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS() > 0;
        if (!world) at = 0;
        else if (!at) at = now;
        else if (now - at >= 10000) step = 1;
        return;
    }
    if (step == 1) {
        selfScene();
        logf("selftest: start, game base %p", static_cast<void*>(g_base));
        check(g_sitesOk, "the radio code is build 1.0.2.1's");
        unsigned char* g = g_sitesOk ? audioGlobal() : nullptr;
        check(g != nullptr, "audio global found");
        const int unlocked = AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS();
        logf("selftest: %d stations unlocked, %u in the game's list", unlocked, g ? *reinterpret_cast<uint32_t*>(g + 0x840) : 0);
        if (!inRadioVehicle() && INTERIOR::GET_INTERIOR_FROM_ENTITY(PLAYER::PLAYER_PED_ID()) != 0) {
            logf("selftest: indoors, stays on foot");  // seating the player from in there crashes the game
        } else if (!inRadioVehicle()) {  // on foot the radio is only there with headphones in: take the nearest vehicle's seat
            const Ped me = PLAYER::PLAYER_PED_ID();
            bool found = false;
            // a world still streaming in has no vehicles yet: up to three minutes for one to turn up
            for (int tries = 0; tries < 90 && !inRadioVehicle(); ++tries) {
                const Vehicle v = VEHICLE::GET_CLOSEST_VEHICLE(ENTITY::GET_ENTITY_COORDS(me, TRUE), 400.0f, 0, (tries & 1) ? 0 : 70);
                if (ENTITY::DOES_ENTITY_EXIST(v) == FALSE) {
                    WAIT(2000);
                    continue;
                }
                found = true;
                PED::SET_PED_INTO_VEHICLE(me, v, -1);
                WAIT(500);
                VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE);
                for (int i = 0; i < 100 && !inRadioVehicle(); ++i) WAIT(50);
                if (!inRadioVehicle()) WAIT(2000);
            }
            if (inRadioVehicle()) WAIT(3000);  // the radio comes on
            logf("selftest: on foot, %s", !found ? "no vehicle near" : inRadioVehicle() ? "sat in the nearest vehicle" : "the nearest vehicle has no radio or took no driver");
        }
        Radio r{};
        const bool radio = g && findRadio(0, r);
        check(radio, "radio emitter found");
        const bool car = inRadioVehicle();
        from = radio ? heardStation() : kOff;
        logf("selftest: %s, radio %s, station heard %d", car ? "in a vehicle with a radio" : "on foot", radio && radioOn(r) ? "on" : "off", from);
        const std::string name = stationLabel(0);
        check(!name.empty() && name.rfind("Station ", 0) != 0, ("station 0 is named \"" + name + "\"").c_str());
        const Song& s = songOn(0);
        check(!s.title.empty() || !s.artist.empty(), ("station 0 plays \"" + s.title + "\" / \"" + s.artist + "\"").c_str());
        check(g_texBadge >= 0 && g_texOff >= 0, "wheel images loaded");
        if (radio) {
            const int target = from == kOff || from >= unlocked ? 0 : (from + 1) % unlocked;
            tuneTo(target);
            check(heardStation() == target, ("switched to station " + std::to_string(target)).c_str());
            if (car) {
                const int other = (target + 1) % unlocked;
                selfEmptyLists(true, false);
                tuneTo(other);
                check(heardStation() == other, ("no station asked yet: switched to " + std::to_string(other)).c_str());
                WAIT(2000);
                check(heardStation() == other, "  and it stays");
                selfEmptyLists(true, true);
                tuneTo(kOff);
                check(heardStation() == kOff, "nothing asked yet: radio off");
                selfEmptyLists(true, true);
                tuneTo(target);
                check(heardStation() == target, ("nothing asked yet: radio on at " + std::to_string(target)).c_str());
                tuneTo(other);
                check(heardStation() == other, ("and on to " + std::to_string(other)).c_str());
                tuneTo(target);
                g_selfNoRadio = true;
                tuneTo(other);
                laterTick();
                check(g_later.until && wantedStation() == other, "no radio yet: the pick waits");
                WAIT(1500);
                g_selfNoRadio = false;
                check(heardStation() == target, "  nothing switched meanwhile");
                for (int i = 0; i < 60 && g_later.until; ++i) {
                    laterTick();
                    WAIT(50);
                }
                check(heardStation() == other, ("  the radio is there: switched to " + std::to_string(other)).c_str());
                tuneTo(target);
                // cars new to the player: does one come without a radio, and does a pick bring it on?
                int bare = 0;
                for (int n = 0; n < 3; ++n) {
                    const Ped me = PLAYER::PLAYER_PED_ID();
                    Vector3 by = ENTITY::GET_ENTITY_COORDS(me, TRUE);
                    by.x += 6.0f;
                    Vehicle v{};
                    if (!spawnVehicle(0xc5dfeb180225a12aull, by, 0.0f, &v)) {
                        logf("selftest: no new car");
                        break;
                    }
                    PED::SET_PED_INTO_VEHICLE(me, v, -1);
                    if (n == 2) VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE);
                    const ULONGLONG in = GetTickCount64();
                    bool none = false;
                    Radio c;
                    for (int i = 0; i < 300 && !none; ++i) {
                        WAIT(0);
                        const unsigned char* a = audioGlobal();
                        none = inRadioVehicle() && a && *reinterpret_cast<void* const*>(a + 0xF90) && !findRadio(0, c) && !c.emitter;
                    }
                    if (!none) {
                        logf("selftest: new car %d has a radio from the start", n);
                        continue;
                    }
                    ++bare;
                    if (n) WAIT(3000);
                    logf("selftest: new car %d without a radio after %llu ms, still so now: %s", n, GetTickCount64() - in, findRadio(0, c) ? "no" : "yes");
                    check(heardStation() == kOff || findRadio(0, c), "  no radio reads as off");
                    tuneTo(other);
                    check(heardStation() == other, ("  picked " + std::to_string(other) + " in it").c_str());
                    WAIT(2000);
                    check(heardStation() == other, "  and it stays");
                    tuneTo(target);
                    check(heardStation() == target, "  and on to the next");
                }
                logf("selftest: %d of the new cars had no radio", bare);
            }
        }
        g_selfOpen = true;
        at = GetTickCount64();
        step = 2;
        return;
    }
    if (step == 2 && now - at >= 1500) {
        logf("selftest: wheel shown");  // the moment for a screenshot
        step = 3;
        return;
    }
    if (step == 3 && now - at >= 6000) {
        g_selfOpen = false;
        step = 4;
        return;
    }
    if (step == 4 && now - at >= 7000) {
        Radio r{};
        if (g_sitesOk && findRadio(0, r)) {
            tuneTo(from);
            check(heardStation() == from, from == kOff ? "radio turned off again" : "switched back");
        }
        logf("selftest: done, %s", fails ? (std::to_string(fails) + " FAILED").c_str() : "all passed");
        step = -1;
    }
}

void scriptMain() {
    ownFiles();
    loadLook();
    g_sitesOk = checkSites();
    if (_stricmp(iniGet("RadioWheel", "SoundProbe", "no").c_str(), "yes") == 0) probe::start();
    padreader::g_log = gamepad::g_log = logf;
    if (_stricmp(iniGet("RadioWheel", "ControlProbe", "no").c_str(), "yes") == 0) controlprobe::start(g_base);
    podRestore();
    readStations();
    const std::string gameFolder = iniGet("RadioWheel", "GameFolder", "auto");
    if (g_sitesOk) gamefont::start(g_dir + "RadioWheel\\", g_base);
    gamelogos::start(g_dir + "RadioWheel\\", _stricmp(gameFolder.c_str(), "auto") == 0 ? "" : gameFolder, g_sitesOk ? g_base : nullptr);
    {
        char exe[MAX_PATH] = "";
        GetModuleFileNameA(nullptr, exe, sizeof exe);
        const char* name = strrchr(exe, '\\');
        logf("running in %s", name ? name + 1 : exe);
    }
    logf("loaded: key 0x%02X, method %s, radio code %s, images %s", g_key,
         g_method == 0 ? "auto" : g_method == 1 ? "none" : "list", g_sitesOk ? "matches 1.0.2.1" : "unknown",
         g_texBadge >= 0 && g_texOff >= 0 ? "found" : "missing");

    bool open = false;
    ULONGLONG opened = 0;
    std::vector<Slot> slots;
    int sel = 0, current = kOff;
    float px = 0, py = 0;
    PadCombo combo;
    enum { kFavoritesPage, kRadioPage, kPodPage, kCarPage, kPages };  // in the order of the mouse wheel
    constexpr ULONGLONG kSettleMs = 250;  // after opening, before the mouse or stick can choose
    int pageNow = kRadioPage;
    bool pods = false;             // pageNow is kPodPage
    bool cars = false;             // pageNow is kCarPage
    bool carUsed = false;          // something was switched there: letting go of the wheel switches nothing more
    bool stickRest = false;        // the stick has been let go since that page came up: until then it doesn't choose
    uint32_t carried = 0;          // the station being moved to another place, by its hash
    bool moved = false;            // it has been
    uint32_t dropped = 0;          // just put down and still pointed at: letting go of the wheel doesn't tune to it
    bool edited = false;           // a station was starred or picked up since the wheel opened
    int lastStation = 0;           // picked when the Radio page comes up from On Demand
    bool aimed = false;            // the mouse or stick has chosen since the wheel opened
    bool previewed = false;        // opened by Kerosene's page to show the settings: closing it tunes nothing
    int touched = -1;              // the episode whose play or pause button was pressed since the wheel opened
    ULONGLONG skipAt[2] = {0, 0};  // when a held skip button skips again

    const auto carsOn = [] { return g_on[kCarPageOn] && vehicle::mine().valid(); };
    // Fills the ring and picks what is playing. False: nothing to show on that page.
    auto page = [&](int which) {
        const bool podPage = which == kPodPage;
        std::vector<Slot> next{{kOff, offLabel()}};
        size_t pick = 0;
        if (which == kCarPage) {
            const Vehicle v = g_on[kCarPageOn] ? vehicle::mine() : Vehicle{};
            if (!v.valid()) return false;
            next[0].label = tr(vehicle::kName[vehicle::kClose]);
            next[0].car = vehicle::kClose;
            for (int i = vehicle::kEngine; i < vehicle::kItems; ++i) {
                if (!vehicle::has(v, i)) continue;
                Slot s{-1, tr(vehicle::kName[i])};
                s.car = i;
                s.file = vehicle::state(v, i).file;
                s.logo = logoFile(s.file);
                next.push_back(s);
            }
            if (next.size() < 2) return false;
        } else if (podPage) {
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
            // from On Demand: the station before it, as "off" would switch the radio off on letting go
            const int want = current == kOff || (current >= 0 && current < count) ? current : lastStation;
            std::vector<std::pair<uint32_t, std::string>> game;
            for (int i = 0; i < count; ++i) game.push_back({static_cast<uint32_t>(AUDIO::GET_RADIO_STATION_NAME(i)), stationLabel(i)});
            if (addStations(g_stations, game)) keepStations();
            // What plays is always there, so that letting go without choosing changes nothing.
            auto fill = [&](bool all) {
                for (const StationPref& s : g_stations)
                    for (int i = 0; i < count; ++i)
                        if (game[i].first == s.id && (all || i == want || (which == kFavoritesPage ? s.state == kFavorite : s.state != kHidden)))
                            next.push_back({i, game[i].second, logoFile(stationFile(i)), -1, stationFile(i), s.id, s.state == kFavorite});
            };
            fill(false);
            if (which == kFavoritesPage && std::none_of(next.begin(), next.end(), [](const Slot& s) { return s.favorite; })) return false;
            if (next.size() < 2) fill(true);  // all of them hidden
            for (size_t i = 0; i < next.size(); ++i)
                if (next[i].station == want) pick = i;
        }
        slots = std::move(next);
        sel = static_cast<int>(pick);
        pageNow = which;
        pods = podPage;
        g_podKeys = podPage;
        cars = which == kCarPage;
        carUsed = stickRest = false;
        g_editing = cars || (!podPage && g_on[kEdit]);  // the mouse buttons are the page's
        g_clicks[0] = g_clicks[1] = 0;
        carried = dropped = 0;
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
        if (open && !pods)
            for (Slot& slot : slots)
                if (slot.file == kSpotifyFile) slot.logo = logoFile(slot.file);  // the next song's cover
        if (stationsChanged() && open && !pods && !cars && !page(pageNow)) page(kRadioPage);
        selfTest();
        // Not over the game's own menus: on foot with headphones the wheel's button is also theirs
        static const bool screens = g_sitesOk && memcmp(g_base + 0x1D6990, "\x88\x51\x41\x8B\x41\x1C", 6) == 0;
        const char* const gameScreen = screens ? menus::screen(g_base) : nullptr;
        // there, and in Kerosene's menu, the button is theirs altogether: nothing of it is kept from the game
        combo.away = gameScreen || g_keroMenu.load();
        combo.tick(open, pods || cars);
        vehicle::tick();
        controlprobe::tick(combo.pad.buttons);
        if (!open) radiovolume::look();
        if (g_on[kOnDemand]) podTick();
        if (g_on[kQuickTap] && !open) heardTick();
        logoNews();
        static ULONGLONG warmAt = 0;
        if (!open && GetTickCount64() >= warmAt) {
            warmAt = GetTickCount64() + 2000;
            warmLogos();
        }
        // In Kerosene's menu the keyboard types; its Radio Wheel page can show the wheel there instead (kerosene.h)
        const bool keroMenu = g_keroMenu.load(), self = g_selfOpen.load(), preview = (keroMenu && g_keroPreview.load()) || self;
        {
            static const char* told = nullptr;
            if (gameScreen && gameScreen != told && (g_keyDown.load() || combo.held)) logf("%s is up: the wheel stays closed", told = gameScreen);
            if (!gameScreen) told = nullptr;
        }
        bool want = ((g_keyDown.load() || combo.held) && !keroMenu && !gameScreen) || preview;
        // A tap of the controller's button, let go before the wheel came up: back to the station before
        if (combo.tapped && g_on[kQuickTap] && !open && !keroMenu && !gameScreen && wheelUsable()) {
            const int now = wantedStation(), before = now == kOff || now != g_lastHeard ? g_lastHeard : g_heardBefore;
            if (before != kOff && before != now) {
                const int loaded = before == podStation() ? podNow().ep : -1;
                if (loaded >= 0) podLoad(loaded);  // at its place
                if (g_on[kSounds] && now == kOff) menusound::play(menusound::kPower, menusound::kRadioSet);
                tuneTo(before);
            }
        }
        // A middle click on the open wheel turns the radio on or off and closes the wheel, until the key is let go.
        // On works with the engine off too: the game turns the radio off there with a request the wheel overrides.
        static bool power = false, spent = false;
        if (spent && !want) spent = false;
        if (open && !pods && !cars && !carried && (g_power.exchange(0) > 0 || (combo.held && (combo.pressed & combo.power)))) power = spent = true;
        if (!open) g_power = 0;
        if (spent) want = false;
        if (!open && want) {
            if (wheelUsable() || self) {
                current = wantedStation();
                if (current != kOff && current != podStation()) lastStation = current;
                touched = -1;
                aimed = false;
                if ((current == podStation() && page(kPodPage)) || (g_on[kOpenFavorites] && page(kFavoritesPage)) || page(kRadioPage)) {
                    g_scrolled = 0;
                    for (auto& p : g_podPresses) p = 0;
                    g_clicks[0] = g_clicks[1] = 0;
                    for (int i = 0; i < 2; ++i) g_volPresses[i] = 0, g_volHeld[i] = false;
                    edited = false;
                    g_dx = 0;
                    g_dy = 0;
                    g_capture = true;
                    static bool told = false;
                    const bool camera = holdCamera(true);
                    if (!told) {
                        told = true;
                        if (!camera) logf("no window of this game takes raw mouse input: the mouse may turn the camera while the wheel is open");
                        else if (g_rawWrap.load() != rawMouseProc) logf("the mouse is kept from the camera at the window its raw input goes to (not vodka's)");
                    }
                    open = true;
                    opened = GetTickCount64();
                    previewed = preview && !combo.held;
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
            g_scroll = (g_on[kOnDemand] && podsOk()) || anyFavorite() || pageNow != kRadioPage || carsOn();
            g_editing = cars || (!pods && g_on[kEdit]);
            if (carried) {
                // stays on this page
            } else if (turn) {  // past pages that aren't there
                for (int p = pageNow + (turn > 0 ? 1 : -1); p >= 0 && p < kPages; p += turn > 0 ? 1 : -1)
                    if (page(p)) break;
            } else if (combo.pressed & g_pad.page) {  // Radio, On Demand, Vehicle, Favorites, round and round
                for (int k = 1; k < kPages; ++k)
                    if (page((pageNow + k) % kPages)) break;
            }
            if (cars) {
                const Vehicle v = vehicle::mine();
                if (!v.valid() && !page(kRadioPage)) want = false;  // got out, or was thrown out
            }
            // The mouse or stick still turning the camera as the wheel opens doesn't choose: what plays stays picked.
            const bool settling = GetTickCount64() - opened < kSettleMs;
            float dx = static_cast<float>(g_dx.exchange(0)), dy = static_cast<float>(g_dy.exchange(0));
            if (settling) dx = dy = 0;
            px += dx * g_mouseScale;
            py += dy * g_mouseScale;
            float sx = combo.pad.thumbRX / 32767.0f, sy = -combo.pad.thumbRY / 32767.0f;
            const bool pushed = sx * sx + sy * sy > 0.35f * 0.35f;
            if (!pushed) stickRest = true;
            if (!settling && pushed && (stickRest || !cars)) {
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
                sel = wheelPick(g_shape, static_cast<int>(slots.size()), px, py);  // 0 at the bottom, clockwise
            }
            if (cars) {
                const Vehicle v = vehicle::mine();
                const bool press = g_clicks[0].exchange(0) > 0 || (combo.pressed & g_pad.ahead);
                g_clicks[1] = 0;
                if (press && !previewed && slots[sel].car > vehicle::kClose) {
                    vehicle::turn(v, slots[sel].car);
                    carUsed = true;
                    if (g_on[kSounds]) menusound::play(menusound::kPower, menusound::kRadioSet);
                }
                for (Slot& s : slots)
                    if (s.car > vehicle::kClose) s.file = vehicle::state(v, s.car).file, s.logo = logoFile(s.file);
            }
            if (!pods && !cars) {
                const bool star = g_clicks[0].exchange(0) > 0 || (combo.pressed & combo.star);
                const bool pick = g_clicks[1].exchange(0) > 0 || (combo.pressed & combo.move);
                const bool hold = g_button[1].load() || (combo.held && (combo.pad.buttons & combo.move));
                if (g_on[kEdit] && !carried && slots[sel].id) {
                    StationPref* s = findStation(g_stations, slots[sel].id);
                    if (star && s) {
                        s->state = s->state == kFavorite ? kShown : kFavorite;
                        slots[sel].favorite = s->state == kFavorite;
                        edited = true;
                        keepStations();
                    }
                    if (pick && s) {
                        carried = s->id;
                        moved = false;
                        edited = true;
                    }
                }
                if (carried) {
                    int at = 0;
                    while (slots[at].id != carried) ++at;
                    if (sel != at && sel > 0) {  // "off" keeps its place at the bottom
                        const Slot s = slots[at];
                        slots.erase(slots.begin() + at);
                        slots.insert(slots.begin() + sel, s);
                        if (sel > 1) placeStation(g_stations, carried, slots[sel - 1].id, true);
                        else placeStation(g_stations, carried, slots[sel + 1].id, false);
                        moved = true;
                        at = sel;
                    }
                    sel = at;
                    if (!hold || !g_on[kEdit]) {
                        if (moved) {
                            keepStations();
                            dropped = carried;
                        }
                        carried = 0;
                    }
                } else if (slots[sel].id != dropped) {
                    dropped = 0;
                }
            }
            if (pods) {
                // those held since before the page came up; keyProc keeps new presses
                for (int k = 0; k < kPodKeys; ++k) {
                    const int vk = g_podVk[k];
                    blockGameKey(vk);
                    if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU)
                        for (int side = 0; side < 2; ++side) blockGameKey((vk == VK_SHIFT ? VK_LSHIFT : vk == VK_CONTROL ? VK_LCONTROL : VK_LMENU) + side);
                }
                const int show = slots[sel].show;
                const bool next = g_podPresses[kNextKey].exchange(0) > 0 || (combo.pressed & g_pad.next);
                const bool play = g_podPresses[kPlayKey].exchange(0) > 0 || (combo.pressed & g_pad.play);
                const bool back = g_podPresses[kPrevKey].exchange(0) > 0 || (combo.pressed & g_pad.prev);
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
                    const WORD button = b ? g_pad.back : g_pad.ahead;
                    const bool press = g_clicks[b].exchange(0) > 0 || (combo.pressed & button);
                    const bool hold = g_button[b].load() || (combo.held && combo.pad.buttons & button);
                    if (ep < 0 || !(press || (hold && now >= skipAt[b]))) continue;
                    skipAt[b] = now + (press ? 500 : 250);
                    podSkip(ep, b ? -g_num[kSkip] : g_num[kSkip]);
                }
            }
            volumeTick(combo, pods || cars, keroMenu);
            slowDown(true);
            std::vector<std::string> hints;
            if (g_on[kHints]) {
                const bool pad = padPrompts(combo.held), favs = anyFavorite(), podsOn = g_on[kOnDemand] && podsOk();
                if (cars && slots[sel].car > vehicle::kClose) {
                    const std::string use = pad ? padIcon(g_pad.name[6]) : mouseIcon('L');
                    if (!use.empty()) hints.push_back(use + tr(": Switch"));
                }
                if (!pods && g_on[kEdit] && slots[sel].id) {
                    const auto free = [&](WORD button) { return !combo.spotify || !(button & 0x6000); };
                    const std::string star = !pad ? mouseIcon('L') : free(combo.star) ? padIcon(combo.starName) : "";
                    const std::string move = !pad ? mouseIcon('R') : free(combo.move) ? padIcon(combo.moveName) : "";
                    std::string l;
                    if (!star.empty() && !carried) l = star + (slots[sel].favorite ? tr(": Unfavorite") : tr(": Favorite"));
                    if (!move.empty()) l += (l.empty() ? "" : "     ") + (carried ? tr("Let Go of ") + move + tr(": Drop") : tr("Hold ") + move + tr(": Move"));
                    if (!l.empty()) hints.push_back(l);
                }
                if (pad && combo.spotify && !pods && !cars) hints.push_back(padIcon("B") + ": " + tr("Next Song") + "     " + padIcon("X") + ": " + tr("Previous Song"));
                if (slots[sel].station >= 0 && isCustom(slots[sel].station) && !isSpotify(slots[sel].station))
                    for (const std::string& l : customKeys(pad)) hints.push_back("Custom: " + l);
                static const char* const names[] = {"Favorites", "All Stations", "On Demand", "Vehicle"};
                const bool there[] = {favs, true, podsOn, carsOn()};
                std::string l;
                if (pad) {
                    for (int k = 1; k < kPages && !carried; ++k) {
                        const int p = (pageNow + k) % kPages;
                        if (!there[p]) continue;
                        l = padIcon(g_pad.name[7]) + ": " + tr(names[p]);
                        break;
                    }
                } else if (!carried) {
                    int up = pageNow - 1, down = pageNow + 1;
                    while (up >= 0 && !there[up]) --up;
                    while (down < kPages && !there[down]) ++down;
                    if (up >= 0) l = mouseIcon('U') + ": " + tr(names[up]);
                    if (down < kPages) l += (l.empty() ? "" : "     ") + mouseIcon('D') + ": " + tr(names[down]);
                }
                if (!l.empty()) hints.push_back(l);
                const std::string onOff = !pad ? mouseIcon('M') : combo.spotify && (combo.power & 0x6000) ? "" : padIcon(combo.powerName);
                if (!pods && !cars && !carried && !onOff.empty()) hints.push_back(onOff + tr(current == kOff ? ": Radio On" : ": Radio Off"));
                if (const int level = radiovolume::level(); level >= 0 && (pad ? combo.volume != 0 : g_volKeys.load())) {
                    const radiovolume::Keys& k = radiovolume::g_keys;
                    hints.push_back((pad ? padIcon(k.padDownName) + " / " + padIcon(k.padUpName) : keyIcon(k.downName) + " / " + keyIcon(k.upName)) +
                                    tr(": Volume ") + std::to_string(level * 10) + "%");
                }
            }
            const float fade = g_num[kFadeTime];
            drawWheel(slots, sel, fade > 0 ? (std::min)((GetTickCount64() - opened) / fade, 1.0f) : 1.0f, pageNow != kRadioPage, padPrompts(combo.held), hints);
            if (!want || !(wheelUsable() || self)) {
                g_capture = false;
                g_scroll = false;
                g_podKeys = false;
                g_volKeys = false;
                g_editing = false;
                if (carried) {  // the wheel closed before the button was let go
                    if (moved) {
                        keepStations();
                        dropped = carried;
                    }
                    carried = 0;
                }
                holdCamera(false);
                open = false;
                slowDown(false);
                const int show = slots[sel].show, ep = show >= 0 ? g_podPick[show] : -1;
                current = wantedStation();  // the play button may have changed it
                // off: back on; else to the station before this one
                // tunes, with the game's sound for it when that turns the radio on or off (menusound.h)
                auto tune = [&](int target) {
                    if (g_on[kSounds] && (target == kOff) != (current == kOff)) menusound::play(menusound::kPower, menusound::kRadioSet);
                    tuneTo(target);
                };
                const int before = current == kOff || current != g_lastHeard ? g_lastHeard : g_heardBefore;
                if (power) {
                    power = false;
                    if (current != kOff) {
                        tune(kOff);
                    } else {
                        const int count = AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS();
                        int last = stationIndex();  // kept while the radio is off
                        if (last < 0 || last >= count) last = g_lastHeard;
                        if (last < 0 || last >= count) last = 0;
                        tune(last);
                    }
                } else if (cars) {
                    // let go on one that wasn't clicked: that switches it, as it picks a station
                    if (!want && !previewed && !carUsed && slots[sel].car > vehicle::kClose) {
                        vehicle::turn(vehicle::mine(), slots[sel].car);
                        if (g_on[kSounds]) menusound::play(menusound::kPower, menusound::kRadioSet);
                    }
                } else if (previewed) {
                    // shown for its looks only: the station stays
                } else if (g_on[kQuickTap] && !want && !aimed && !edited && touched < 0 && GetTickCount64() - opened < 250) {
                    if (before != kOff && before != current) {
                        const int loaded = before == podStation() ? podNow().ep : -1;
                        if (loaded >= 0) podLoad(loaded);  // at its place
                        tune(before);
                    }
                } else if (!want && ep >= 0) {
                    const PodNow p = podNow();
                    if (touched != ep && !(p.playing && p.ep == ep)) {
                        podLoad(ep);
                        if (current != podStation()) tune(podStation());
                    }
                } else if (!want && slots[sel].station != current && !(dropped && slots[sel].id == dropped)) {
                    tune(slots[sel].station);
                }
                pods = cars = false;
            }
        }
        if (!open) laterTick();
        probe::frame(open);
        if (probe::placed()) {  // what the radio does, to set beside the sounds recorded
            static int station = -2, menu = -1;
            const int h = heardStation(), m = !open && !g_blur.on && !g_blur.ending && GRAPHICS::_ANIMPOSTFX_IS_STACKHASH_PLAYING(kBlurEffect) ? 1 : 0;
            if (h != station || m != menu) logf("sound probe: state station %d, the game's radio menu %s, tick %lu", h, m ? "open" : "closed", GetTickCount());
            station = h;
            menu = m;
        }
        g_filter.frame(open && g_on[kFilter]);
        g_blur.frame(open && g_on[kBlur]);
        muffle::frame(open && g_on[kMuffle]);
        {  // the game's own radio menu sounds: opening, closing, and as the highlight moves (menusound.h)
            static bool wasOpen = false;
            static int lastSel = -1, lastPage = -1;
            if (open && wasOpen && g_on[kSounds] && !slots.empty()) {
                const int n = static_cast<int>(slots.size());
                if (pageNow != lastPage) menusound::play(pageNow > lastPage ? menusound::kPageOn : menusound::kPageBack, menusound::kRadioSet);
                else if (sel != lastSel && lastSel >= 0)
                    menusound::play(((sel - lastSel) % n + n) % n <= n / 2 ? menusound::kNext : menusound::kPrevious, menusound::kRadioSet);
            }
            if (open != wasOpen && g_on[kSounds]) menusound::play(open ? menusound::kOpen : menusound::kClose, menusound::kRadioSet);
            wasOpen = open;
            lastSel = sel;
            lastPage = pageNow;
        }
        // Tells the Custom Radio mod when Custom is on the headphones, so it plays there too (radiolink.h)
        static ULONGLONG linkAt = 0;
        if (GetTickCount64() >= linkAt) {
            linkAt = GetTickCount64() + 250;
            radioLinkSetFoot(onHeadphones() && isCustom(heardStation()) && !isSpotify(heardStation()));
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
        g_lang = kero::langWanted();
        preferInFrame();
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
