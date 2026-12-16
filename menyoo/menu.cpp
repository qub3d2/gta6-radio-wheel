// A page in Menyoo DX12 (Main Menu > Plugins > Radio Wheel) for the radio wheel's settings. It only edits
// RadioWheel.ini, which the wheel reads again whenever it changes. Goes in menyooStuff\plugins.
// The interface is Menyoo's plugin SDK, crates/menyoo-plugin-sdk: the first 15 functions of its table.
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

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

struct Toggle {
    const char *key, *on, *off, *label, *about;
} const kToggles[] = {
    {"LogoShape", "round", "square", "Round Logos", "On: round logos. Off: square logos."},
    {"LogoColor", "color", "bw", "Color Logos", "On: logos in color. Off: black and white."},
    {"StationCase", "caps", "normal", "Station Name in Caps", "On: STATION NAME. Off: Station Name."},
    {"TitleCase", "caps", "normal", "Song Title in Caps", "On: SONG TITLE. Off: Song Title."},
    {"ArtistCase", "caps", "normal", "Artist in Caps", "On: ARTIST. Off: Artist."},
};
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

void onToggle(bool on, uintptr_t i) { set(kToggles[i].key, on ? kToggles[i].on : kToggles[i].off); }

void onColor(uintptr_t i) {
    std::string c = kColors[i];
    c[0] = static_cast<char>(c[0] + 32);
    set("RingColor", c);
    g_api->notify("Radio Wheel", "Ring Color", kColors[i]);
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
    if (info) *info = {2, "Radio Wheel", "1.0", "local", "Settings for the radio wheel"};

    uint32_t menu = api->register_submenu("Radio Wheel", "Logos, ring color, text and key of the radio wheel");
    if (!menu) return -3;
    for (uintptr_t i = 0; i < sizeof kToggles / sizeof *kToggles; ++i) {
        const Toggle& t = kToggles[i];
        api->add_toggle(menu, t.label, t.about, _stricmp(get(t.key, t.on).c_str(), t.off) != 0, onToggle, i);
    }
    float scale = static_cast<float>(atof(get("MouseScale", "1.0").c_str()));
    api->add_slider(menu, "Mouse Speed", "How far the mouse moves the selection on the wheel", scale > 0 ? scale : 1.0f, 0.2f,
                    5.0f, 0.1f, onMouse, 0);
    if (uint32_t colors = api->register_child_submenu(menu, "Ring Color", "The ring around the selected station"))
        for (uintptr_t i = 0; i < sizeof kColors / sizeof *kColors; ++i)
            api->add_action(colors, kColors[i], "Use this ring color", onColor, i);
    if (uint32_t keys = api->register_child_submenu(menu, "Wheel Key", "The key to hold to open the wheel"))
        for (uintptr_t i = 0; i < sizeof kKeys / sizeof *kKeys; ++i)
            api->add_action(keys, kKeys[i], "Hold this key to open the wheel", onKey, i);
    return 0;
}
