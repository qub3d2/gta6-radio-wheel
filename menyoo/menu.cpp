// A page in Menyoo DX12 (Main Menu > Plugins > Radio Wheel) for the radio wheel's settings. It only edits
// RadioWheel.ini, which the wheel reads again whenever it changes. Goes in menyooStuff\plugins.
// The interface is Menyoo's plugin SDK, crates/menyoo-plugin-sdk: the first 15 functions of its table.
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "../src/settings.h"

extern "C" {
struct MenyooPluginInfo {
    uint32_t api_version;
    const char *name, *version, *author, *description;
};
struct MenyooPluginApi {
    uint32_t api_version, struct_size;
    void (*log)(uint32_t level, const char* msg);
    void (*notify)(const char* title, const char* subtitle, const char* body);
    void* unused[8];  // game base, rva, read, write, ped, vehicle, position, teleport
    uint32_t (*register_submenu)(const char* title, const char* description);
    uint32_t (*add_action)(uint32_t menu, const char* label, const char* description, void (*cb)(uintptr_t), uintptr_t data);
    uint32_t (*add_toggle)(uint32_t menu, const char* label, const char* description, bool initial,
                           void (*cb)(bool, uintptr_t), uintptr_t data);
    uint32_t (*add_slider)(uint32_t menu, const char* label, const char* description, float initial, float min, float max,
                           float step, void (*cb)(float, uintptr_t), uintptr_t data);
    uint32_t (*register_child_submenu)(uint32_t parent, const char* title, const char* description);  // version 2
};
}

namespace {

const MenyooPluginApi* g_api;
std::string g_ini;

const char* const kColors[] = {"Blue", "White", "Black", "Red", "Orange", "Yellow", "Green", "Teal", "Purple", "Pink"};
const char* const kKeys[] = {"Z", "X", "B", "N", "J", "K", "L", "CapsLock"};

std::string get(const char* key, const char* def) {
    char b[64];
    GetPrivateProfileStringA("RadioWheel", key, def, b, sizeof b, g_ini.c_str());
    return b;
}

void set(const char* key, const std::string& value) {
    if (!WritePrivateProfileStringA("RadioWheel", key, value.c_str(), g_ini.c_str()))
        g_api->notify("Radio Wheel", "Not saved", "RadioWheel.ini could not be written.");
}

void onSwitch(bool on, uintptr_t i) { set(kSwitch[i].key, on ? kSwitch[i].on : kSwitch[i].off); }

void onNumber(float v, uintptr_t i) { set(kNumber[i].key, std::to_string(static_cast<int>(v + 0.5f))); }

void setColor(const char* key, const char* title, uintptr_t i) {
    std::string c = kColors[i];
    c[0] = static_cast<char>(c[0] + 32);
    set(key, c);
    g_api->notify("Radio Wheel", title, kColors[i]);
}
void onRingLogo(uintptr_t) {
    set("RingColor", "logo");
    g_api->notify("Radio Wheel", "Ring Color", "Match the Logo");
}
void onRingColor(uintptr_t i) { setColor("RingColor", "Ring Color", i); }
void onTextColor(uintptr_t i) { setColor("TextColor", "Text Color", i); }

// Menyoo has no way to change what its switches and sliders show, short of loading the plugin again.
void onReset(uintptr_t) {
    for (const Switch& w : kSwitch) set(w.key, w.def ? w.on : w.off);
    for (const Number& v : kNumber) set(v.key, std::to_string(v.def));
    set("RingColor", "blue");
    set("TextColor", "white");
    set("Font", "game");
    set("MouseScale", "1.0");
    set("Key", "Z");
    g_api->notify("Radio Wheel", "Defaults restored", "Use Reload Plugins to refresh this page.");
}

// The game's own, some that come with Windows, and the files in RadioWheel\fonts.
std::vector<std::string> g_fonts = {"game", "Arial", "Arial Black", "Bahnschrift", "Comic Sans MS", "Courier New", "Georgia",
                                    "Impact", "Segoe UI", "Tahoma", "Times New Roman", "Trebuchet MS", "Verdana"};

void onFont(uintptr_t i) {
    set("Font", g_fonts[i]);
    g_api->notify("Radio Wheel", "Font", i ? g_fonts[i].c_str() : "The game's font");
}

void onKey(uintptr_t i) {
    set("Key", kKeys[i]);
    g_api->notify("Radio Wheel", "Hold to open the wheel", kKeys[i]);
}

void onMouse(float v, uintptr_t) {
    char b[16];
    snprintf(b, sizeof b, "%.1f", v);
    set("MouseScale", b);
}

}  // namespace

extern "C" __declspec(dllexport) int32_t menyoo_plugin_init(const MenyooPluginApi* api, MenyooPluginInfo* info) {
    if (!api || api->api_version < 2 || api->struct_size < sizeof(MenyooPluginApi)) return -1;
    g_api = api;
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCSTR>(&menyoo_plugin_init), &self);
    char path[MAX_PATH] = "";
    GetModuleFileNameA(self, path, MAX_PATH);
    g_ini = path;  // mods\menyooStuff\plugins\RadioWheelMenu.dll -> mods\RadioWheel.ini
    for (int i = 0; i < 3; ++i) g_ini.resize((g_ini.find_last_of("\\/") + 1 ? g_ini.find_last_of("\\/") : 0));
    g_ini += "\\RadioWheel.ini";
    if (GetFileAttributesA(g_ini.c_str()) == INVALID_FILE_ATTRIBUTES) {
        api->log(2, ("Radio Wheel: no " + g_ini).c_str());
        return -2;
    }
    if (info) *info = {2, "Radio Wheel", "1.2", "local", "Settings for the radio wheel"};

    uint32_t menu = api->register_submenu("Radio Wheel", "Logos, ring color, text and key of the radio wheel");
    if (!menu) return -3;
    const char* const titles[kPages][2] = {{"Logos", "Shape, color, opacity and size of the logos"},
                                           {"Ring", "The ring around the selected station"},
                                           {"Text", "The station, song and artist in the middle"},
                                           {"Wheel", "Size, position, background, slow motion, key and mouse"}};
    uint32_t pages[kPages];
    for (int p = 0; p < kPages; ++p)
        if (!(pages[p] = api->register_child_submenu(menu, titles[p][0], titles[p][1]))) return -3;
    for (uintptr_t i = 0; i < kSwitches; ++i) {
        const Switch& w = kSwitch[i];
        const std::string v = get(w.key, "");
        const bool on = _stricmp(v.c_str(), w.on) == 0 || (w.def && _stricmp(v.c_str(), w.off) != 0);
        api->add_toggle(pages[w.page], w.label, w.about, on, onSwitch, i);
    }
    for (uintptr_t i = 0; i < kNumbers; ++i) {
        const Number& n = kNumber[i];
        const std::string t = get(n.key, "");
        char* end = nullptr;
        double v = strtod(t.c_str(), &end);
        if (end == t.c_str()) v = n.def;
        v = v < n.min ? n.min : v > n.max ? n.max : v;
        api->add_slider(pages[n.page], n.label, n.about, static_cast<float>(v), static_cast<float>(n.min),
                        static_cast<float>(n.max), static_cast<float>(n.step), onNumber, i);
    }
    float scale = static_cast<float>(atof(get("MouseScale", "1.0").c_str()));
    api->add_slider(pages[kWheel], "Mouse Speed", "How far the mouse moves the selection on the wheel",
                    scale > 0 ? scale : 1.0f, 0.2f, 5.0f, 0.1f, onMouse, 0);
    if (uint32_t colors = api->register_child_submenu(pages[kRing], "Ring Color", "The color of the ring")) {
        api->add_action(colors, "Match the Logo", "The main color of the selected station's logo", onRingLogo, 0);
        for (uintptr_t i = 0; i < sizeof kColors / sizeof *kColors; ++i)
            api->add_action(colors, kColors[i], "Use this ring color", onRingColor, i);
    }
    if (uint32_t fonts = api->register_child_submenu(pages[kText], "Font", "Add your own: .ttf files in mods\\RadioWheel\\fonts")) {
        WIN32_FIND_DATAA d;
        const std::string dir = g_ini.substr(0, g_ini.size() - 4) + "\\fonts\\*.ttf";
        HANDLE f = FindFirstFileA(dir.c_str(), &d);
        for (BOOL more = f != INVALID_HANDLE_VALUE; more && g_fonts.size() < 100; more = FindNextFileA(f, &d)) g_fonts.push_back(d.cFileName);
        if (f != INVALID_HANDLE_VALUE) FindClose(f);
        for (uintptr_t i = 0; i < g_fonts.size(); ++i)
            api->add_action(fonts, i ? g_fonts[i].c_str() : "Game Font", "Use this font on the wheel", onFont, i);
    }
    if (uint32_t colors = api->register_child_submenu(pages[kText], "Text Color", "The color of all the text"))
        for (uintptr_t i = 0; i < sizeof kColors / sizeof *kColors; ++i)
            api->add_action(colors, kColors[i], "Use this text color", onTextColor, i);
    if (uint32_t keys = api->register_child_submenu(pages[kWheel], "Wheel Key", "The key to hold to open the wheel"))
        for (uintptr_t i = 0; i < sizeof kKeys / sizeof *kKeys; ++i)
            api->add_action(keys, kKeys[i], "Hold this key to open the wheel", onKey, i);
    api->add_action(menu, "Reset to Defaults", "Puts every radio wheel setting back, the key included", onReset, 0);
    return 0;
}
