// The volume of the radio with LoronsoDev's RadioVolume (github.com/LoronsoDev/gta6-vise-mods), a VISE plugin: hold the
// game's radio menu button and press Y / B, or the arrow keys. It acts while time is slowed (it takes the flag for "the
// radio menu is open") and one of the game's own buttons for that menu, Q or D-pad Left, is down; and only on layers that
// load the game as larp-image-*.dll. So on this wheel it works in some cases and not in others. Where it does, the press
// is left to it; everywhere else the wheel does the same itself, with the buttons and keys set in that mod's ini.
//
// Included by plugin.cpp, after g_base, g_sitesOk, readable(), padFromName(), keyFromName() and logf().
#pragma once
#include <psapi.h>

namespace radiovolume {

const uint32_t kLevelRva = 0x9F15E98;  // the game's Media volume, an int from 0 to 10; found by SpurgtFuglen's Radio-Volume-Control
const uint32_t kSlowRva = 0x9E2FF10;   // a byte: 1 while time is slowed (muffle.h)
const int kMost = 10;

struct Keys {
    int up = VK_UP, down = VK_DOWN;
    std::string upName = "Up", downName = "Down";
    WORD padUp = 0x8000, padDown = 0x2000;
    std::string padUpName = "Y", padDownName = "B";
    WORD pads() const { return padUp | padDown; }
};
Keys g_keys;
std::wstring g_file;    // its module's file name, empty while it isn't loaded
std::string g_ini;
FILETIME g_iniSeen{};
bool g_larpImage = false;  // the game is in a module the mod finds

// The mod's names for buttons and keys that aren't the wheel's
std::string padName(const std::string& v) {
    static const char* const other[][2] = {{"L3", "LS"}, {"R3", "RS"}, {"DPadUp", "Up"}, {"DPadDown", "Down"}, {"DPadLeft", "Left"}, {"DPadRight", "Right"}};
    for (auto& o : other)
        if (_stricmp(v.c_str(), o[0]) == 0) return o[1];
    return v;
}
int keyCode(const std::string& v) {
    static const struct { const char* name; int vk; } other[] = {{"Insert", VK_INSERT}, {"Add", VK_ADD}, {"NumpadPlus", VK_ADD}, {"Subtract", VK_SUBTRACT}, {"NumpadMinus", VK_SUBTRACT}};
    for (auto& o : other)
        if (_stricmp(v.c_str(), o.name) == 0) return o.vk;
    const int vk = keyFromName(v);
    return vk < 8 ? 0 : vk;  // not a mouse button
}

void readKeys() {
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExA(g_ini.c_str(), GetFileExInfoStandard, &d) || CompareFileTime(&d.ftLastWriteTime, &g_iniSeen) == 0) return;
    g_iniSeen = d.ftLastWriteTime;
    const Keys def;
    Keys k;
    auto get = [](const char* key) {
        char v[32] = "";
        GetPrivateProfileStringA("RadioVolume", key, "", v, sizeof v, g_ini.c_str());
        return std::string(v);
    };
    // an unknown name keeps that one's default, as in the mod
    if (const std::string v = padName(get("PadUp")); padFromName(v)) k.padUp = padFromName(v), k.padUpName = v;
    if (const std::string v = padName(get("PadDown")); padFromName(v)) k.padDown = padFromName(v), k.padDownName = v;
    if (const std::string v = get("KeyUp"); keyCode(v)) k.up = keyCode(v), k.upName = v;
    if (const std::string v = get("KeyDown"); keyCode(v)) k.down = keyCode(v), k.downName = v;
    if (k.padUp == k.padDown) k.padUp = def.padUp, k.padDown = def.padDown, k.padUpName = def.padUpName, k.padDownName = def.padDownName;
    if (k.up == k.down) k.up = def.up, k.down = def.down, k.upName = def.upName, k.downName = def.downName;
    g_keys = k;
    logf("RadioVolume: volume on %s / %s and %s / %s", k.upName.c_str(), k.downName.c_str(), k.padUpName.c_str(), k.padDownName.c_str());
}

// Looks for the mod: VISE loads a copy named RadioVolume.<number>.<process>.asi from plugins\.vise-hot, a new one at each
// reload. Going through the modules takes a moment, so only now and then, and never with the wheel open.
void look() {
    static ULONGLONG next = 0, first = GetTickCount64();
    const ULONGLONG now = GetTickCount64();
    if (now < next) return;
    next = now + 2000;
    if (g_file.empty() || !GetModuleHandleW(g_file.c_str())) {
        g_file.clear();
        next = now + (now - first < 180000 ? 5000 : 30000);
        std::vector<HMODULE> all(1024);
        DWORD size = 0;
        if (!K32EnumProcessModules(GetCurrentProcess(), all.data(), static_cast<DWORD>(all.size() * sizeof(HMODULE)), &size)) return;
        all.resize((std::min)(all.size(), size / sizeof(HMODULE)));
        for (HMODULE m : all) {
            char path[MAX_PATH] = "";
            if (!GetModuleFileNameA(m, path, MAX_PATH)) continue;
            std::string p = path;
            const size_t cut = p.find_last_of("\\/") + 1;
            const std::string name = p.substr(cut);
            if (_strnicmp(name.c_str(), "larp-image-", 11) == 0) g_larpImage = true;
            if (_strnicmp(name.c_str(), "RadioVolume.", 12) != 0 || name.size() < 4 || _stricmp(name.c_str() + name.size() - 4, ".asi") != 0) continue;
            g_file.assign(name.begin(), name.end());
            p.resize(cut);
            const char hot[] = "\\.vise-hot\\";
            const size_t n = sizeof hot - 1;
            if (p.size() > n && _stricmp(p.c_str() + p.size() - n, hot) == 0) p.resize(p.size() - n + 1);
            g_ini = p + "RadioVolume\\RadioVolume.ini";
            g_iniSeen = {};
        }
        if (g_file.empty()) return;
        logf("RadioVolume is here: the volume can be changed on the wheel");
    }
    readKeys();
}

// The volume, or -1: the mod isn't here, or the value isn't one.
int level() {
    if (g_file.empty() || !g_sitesOk || !readable(g_base + kLevelRva, 4)) return -1;
    const int v = *reinterpret_cast<volatile int*>(g_base + kLevelRva);
    return v >= 0 && v <= kMost ? v : -1;
}
void set(int v) {
    if (level() >= 0) *reinterpret_cast<volatile int*>(g_base + kLevelRva) = (std::min)((std::max)(v, 0), kMost);
}

// D-pad Left as the mod reads it: from the first controller SDL knows. Some pads the layer reads by itself aren't there.
bool sdlLeft() {
    using Ids = uint32_t* (__cdecl*)(int*);
    using From = void* (__cdecl*)(uint32_t);
    using Button = bool (__cdecl*)(void*, int);
    using Free = void (__cdecl*)(void*);
    static const HMODULE sdl = GetModuleHandleA("SDL3.dll");
    if (!sdl) return false;
    static const auto ids = reinterpret_cast<Ids>(GetProcAddress(sdl, "SDL_GetGamepads"));
    static const auto from = reinterpret_cast<From>(GetProcAddress(sdl, "SDL_GetGamepadFromID"));
    static const auto button = reinterpret_cast<Button>(GetProcAddress(sdl, "SDL_GetGamepadButton"));
    static const auto release = reinterpret_cast<Free>(GetProcAddress(sdl, "SDL_free"));
    if (!ids || !from || !button || !release) return false;
    static void* pad = nullptr;
    static ULONGLONG next = 0;
    if (GetTickCount64() >= next) {
        next = GetTickCount64() + 1000;
        int n = 0;
        uint32_t* list = ids(&n);
        pad = list && n > 0 ? from(list[0]) : nullptr;
        if (list) release(list);
    }
    return pad && button(pad, 13);  // SDL_GAMEPAD_BUTTON_DPAD_LEFT
}

// The mod is at work itself, on the controller or (with its slider only: its keys never reach it) on the keyboard.
bool slowed() { return g_larpImage && readable(g_base + kSlowRva, 1) && *reinterpret_cast<volatile uint8_t*>(g_base + kSlowRva) == 1; }
bool padIsIts() { return slowed() && sdlLeft(); }
bool sliderIsIts() { return slowed() && ((GetAsyncKeyState('Q') & 0x8000) || sdlLeft()); }

}  // namespace radiovolume
