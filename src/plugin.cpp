// Radio Wheel: a round radio station selector for GTA VI (build 1.0.2.1) on ViceHook.
//
// Hold the wheel key (Z by default) in a vehicle with a radio. The stations sit on a ring with "Radio off" at
// the top; move the mouse (or the right stick) toward one and let go of the key to tune to it. While the wheel
// is open the mouse is kept from the game, so the camera stays still.
//
// The game has no named native that changes the station. Two unnamed audio natives sit where SET_RADIO_* falls
// in the native table's alphabetical order, and each stores one 32-bit value into the game:
//   _0x9AAB62BB8D2F5ADE  -> a global int   (rva 0xA9FBDCC, from `mov [rip+disp], ecx` at rva 0x246CAA0)
//   _0xA620727E5E485B16  -> [*(rva 0xAB73228) + 0x311C]           (rva 0x4C02CE0)
// The first time you pick a station the plugin tries them in that order and keeps the one after which
// GET_PLAYER_RADIO_STATION_INDEX reports the picked station. A candidate that doesn't switch gets its old value
// written back (read from memory before the call, after checking the code bytes above match this build).
// The result goes into RadioWheel.ini (Method=), so the probe runs once.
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

struct Candidate {
    uint64_t id;
    const char* name;
};
constexpr Candidate kCandidates[] = {
    {0x9AAB62BB8D2F5ADEull, "_0x9AAB62BB8D2F5ADE"},
    {0xA620727E5E485B16ull, "_0xA620727E5E485B16"},
};

HMODULE g_module;
std::string g_dir;  // the folder of RadioWheel.asi, with a trailing backslash

// Settings (RadioWheel.ini)
int g_key = 'Z';
float g_mouseScale = 1.0f;
uint64_t g_method = 0;  // 0: not found yet; 1: none works; else a native id
bool g_probeFailed = false;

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
    for (auto& c : kCandidates)
        if (_stricmp(m.c_str(), c.name) == 0) g_method = c.id;
}

// ---- raw game memory, only for putting a failed probe back -------------------------------------------------

// Each candidate's store, checked against build 1.0.2.1's code before it is read or written.
struct Store {
    uint32_t codeRva;
    unsigned char code[14];
    size_t codeLen;
};
const Store kStores[] = {
    {0x246CAA0, {0x89, 0x0D, 0x26, 0xF3, 0x58, 0x08, 0xC3}, 7},
    {0x4C02CE0, {0x48, 0x8B, 0x05, 0x41, 0x05, 0xF7, 0x05, 0x89, 0x88, 0x1C, 0x31, 0x00, 0x00, 0xC3}, 14},
};

bool readable(const void* p, size_t n) {
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(p, &mbi, sizeof mbi) || mbi.State != MEM_COMMIT) return false;
    if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;
    auto end = static_cast<const char*>(mbi.BaseAddress) + mbi.RegionSize;
    return static_cast<const char*>(p) + n <= end;
}

// The int the candidate writes, or nullptr when the code isn't what was checked.
int* storeTarget(int which) {
    auto base = static_cast<unsigned char*>(getGameBase());
    if (!base) return nullptr;
    const Store& s = kStores[which];
    unsigned char* code = base + s.codeRva;
    if (!readable(code, s.codeLen) || memcmp(code, s.code, s.codeLen) != 0) return nullptr;
    if (which == 0) {
        int32_t disp;
        memcpy(&disp, code + 2, 4);
        auto p = reinterpret_cast<int*>(code + 6 + disp);
        return readable(p, 4) ? p : nullptr;
    }
    int32_t disp;
    memcpy(&disp, code + 3, 4);
    auto slot = reinterpret_cast<unsigned char**>(code + 7 + disp);
    if (!readable(slot, 8) || !*slot) return nullptr;
    auto p = reinterpret_cast<int*>(*slot + 0x311C);
    return readable(p, 4) ? p : nullptr;
}

// ---- natives -----------------------------------------------------------------------------------------------

int stationIndex() { return vh::invoke<int>(kGetIndex); }

bool inRadioVehicle() {
    Entity me = PLAYER::PLAYER_PED_ID();
    if (!PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE)) return false;
    return AUDIO::DOES_PLAYER_VEH_HAVE_RADIO() != FALSE;
}

void callSetter(uint64_t id, int value) { vh::invoke<void>(id, value); }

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
        showNotification("Radio Wheel: no way to change the station was found (see RadioWheel.log)");
        return;
    }
    if (g_method) {
        callSetter(g_method, target);
        if (!waitForStation(target, 1500)) logf("tune to %d: the station still reads %d", target, stationIndex());
        return;
    }
    if (target == kOff) {
        showNotification("Radio Wheel: pick a station first, so it can learn how to switch");
        return;
    }
    // First use: find the setter.
    for (int i = 0; i < 2; ++i) {
        const Candidate& c = kCandidates[i];
        if (!nativeExists(c.id)) {
            logf("probe %s: not bound in this build, skipped", c.name);
            continue;
        }
        int* store = storeTarget(i);
        int before = store ? *store : 0;
        int from = stationIndex();
        logf("probe %s(%d): station %d before, store %s (old value %d)", c.name, target, from,
             store ? "found" : "not found", before);
        if (!store) {
            logf("probe %s: code differs from build 1.0.2.1, not trying it", c.name);
            continue;
        }
        callSetter(c.id, target);
        if (waitForStation(target, 2500)) {
            g_method = c.id;
            iniSet("RadioWheel", "Method", c.name);
            logf("probe %s: the station is now %d. Using it from now on.", c.name, target);
            showNotification("Radio Wheel: ready");
            return;
        }
        *store = before;  // not the setter: put the value back
        logf("probe %s: the station reads %d, not %d. Restored the old value.", c.name, stationIndex(), target);
    }
    g_method = 1;
    g_probeFailed = true;
    iniSet("RadioWheel", "Method", "none");
    logf("no candidate changed the station. Set Method=auto in RadioWheel.ini to try again.");
    showNotification("Radio Wheel: couldn't find how to change the station (see RadioWheel.log)");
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
    logf("loaded: key 0x%02X, method %s, images %s", g_key,
         g_method == 0 ? "auto" : g_method == 1 ? "none" : "known", g_texDisc >= 0 ? "found" : "missing");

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
