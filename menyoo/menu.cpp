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
#include "../src/stations.h"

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
// Controller buttons: the one that leaves the other to the game when held first, then the one that opens the wheel
const char* const kCombos[][2] = {{"LB", "Left"}, {"LB", "Right"}, {"LB", "Down"}, {"LB", "Up"},
                                  {"RB", "Left"}, {"RB", "Right"}, {"Back", "Left"}, {"LS", "RS"}};
const char* const kPadKeys[][2] = {{"PadComboHold", "LB"},   {"PadComboPress", "Left"}, {"PadNextEpisode", "Y"},
                                   {"PadPrevEpisode", "RB"}, {"PadPlayPause", "X"},     {"PadSkipBack", "B"},
                                   {"PadSkipAhead", "A"},    {"PadPage", "RS"},         {"KeyNextEpisode", "Space"},
                                   {"KeyPrevEpisode", "Ctrl"}, {"KeyPlayPause", "Shift"},
                                   {"PadFavorite", "Y"},     {"PadMove", "X"}, {"PadPower", "B"}};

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
// Same as Station, for the colour setting kStationKey[i].
const char* const kStationKey[][2] = {{"RingColor", "Ring Color"}, {"TextColor", "Text Color"}, {"SeekBarColor", "Seek Bar Color"}, {"TextEffectColor", "Effect Color"},
                                      {"WheelBackgroundColor", "Background Color"}, {"WheelBorderColor", "Border Color"}};
void onStationColor(uintptr_t i) {
    set(kStationKey[i][0], "station");
    g_api->notify("Radio Wheel", kStationKey[i][1], kStationLabel);
}
void onEffect(uintptr_t i) {
    set("TextEffect", kEffects[i]);
    g_api->notify("Radio Wheel", "Text Effect", kEffectNames[i]);
}
void onSeekEffect(uintptr_t i) {
    set("SeekBarEffect", kEffects[i]);
    g_api->notify("Radio Wheel", "Seek Bar Effect", kEffectNames[i]);
}
void onSeekShape(uintptr_t i) {
    set("SeekBarShape", kShapes[i]);
    g_api->notify("Radio Wheel", "Seek Bar Shape", kShapeNames[i]);
}
void onEffectAuto(uintptr_t) {
    set("TextEffectColor", "auto");
    g_api->notify("Radio Wheel", "Effect Color", "Automatic");
}
void onEffectColor(uintptr_t i) { setColor("TextEffectColor", "Effect Color", i); }
void onRingColor(uintptr_t i) { setColor("RingColor", "Ring Color", i); }
void onTextColor(uintptr_t i) { setColor("TextColor", "Text Color", i); }
void onSeekColor(uintptr_t i) { setColor("SeekBarColor", "Seek Bar Color", i); }
void onBackColor(uintptr_t i) { setColor("WheelBackgroundColor", "Background Color", i); }
void onBorderColor(uintptr_t i) { setColor("WheelBorderColor", "Border Color", i); }
void onWheelShape(uintptr_t i) {
    set("WheelShape", kWheelShapes[i]);
    g_api->notify("Radio Wheel", "Wheel Shape", kWheelShapeNames[i]);
}
// Menyoo's pages have no row to type into: a colour of one's own is written into the file.
void onCustomColor(uintptr_t i) {
    g_api->notify("Radio Wheel", "Custom color",
                  (std::string("Write its hex code into mods\\RadioWheel.ini, as ") + kLookText[i] + "=FF5FA8.").c_str());
}
void onPadStyle(uintptr_t i) {
    set("PadStyle", kPadStyleIni[i]);
    g_api->notify("Radio Wheel", "Controller Buttons", kPadStyles[i]);
}
void onAlign(uintptr_t i) {
    std::string a = kAligns[i];
    a[0] = static_cast<char>(a[0] + 32);
    set("ControlsAlign", a);
    g_api->notify("Radio Wheel", "Controls Position", kAligns[i]);
}

// Menyoo has no way to change what its switches and sliders show, short of loading the plugin again.
void onReset(uintptr_t) {
    for (const Switch& w : kSwitch) set(w.key, w.def ? w.on : w.off);
    for (const Number& v : kNumber) set(v.key, std::to_string(v.def));
    for (int i = 0; i < kLookTexts; ++i) set(kLookText[i], kLookTextDef[i]);
    set("ControlsAlign", "right");
    set("PadStyle", "auto");
    set("MouseScale", "1.0");
    set("Key", "Z");
    for (auto& k : kPadKeys) set(k[0], k[1]);
    g_api->notify("Radio Wheel", "Defaults restored", "Use Reload Plugins to refresh this page.");
}

void onCombo(uintptr_t i) {
    set("PadComboHold", kCombos[i][0]);
    set("PadComboPress", kCombos[i][1]);
    const std::string t = std::string("Hold ") + kCombos[i][1] + "; with " + kCombos[i][0] + " first it is the game's";
    g_api->notify("Radio Wheel", "Controller Button", t.c_str());
}

// ---- presets: the ones in settings.h, then the saved ones, mods\RadioWheel\looks\<name>.ini ----
std::string g_looks;  // that folder, with a trailing backslash
std::vector<std::string> g_lookNames;  // kPreset, then the saved ones

std::string lookGet(const std::string& file, const char* key) {
    char b[64];
    GetPrivateProfileStringA("Look", key, "", b, sizeof b, file.c_str());
    return b;
}

// Every look setting, as fn(key, default).
template <class F> void eachLookKey(F fn) {
    for (int i = 0; i < kSwitches; ++i)
        if (lookSwitch(i)) fn(kSwitch[i].key, kSwitch[i].def ? kSwitch[i].on : kSwitch[i].off);
    for (int i = 0; i < kNumbers; ++i)
        if (lookNumber(i)) fn(kNumber[i].key, std::to_string(kNumber[i].def));
    for (int i = 0; i < kLookTexts; ++i) fn(kLookText[i], std::string(kLookTextDef[i]));
}

void onLoadLook(uintptr_t i) {
    const std::string file = g_looks + g_lookNames[i] + ".ini";
    eachLookKey([&](const char* key, const std::string& def) {
        std::string v = i < static_cast<uintptr_t>(kPresets) ? presetValue(kPreset[i], key) : lookGet(file, key);
        if (v.empty() && i >= static_cast<uintptr_t>(kPresets) && _stricmp(key, "TextEffect") == 0 && !lookGet(file, "TextOutline").empty())
            v = effectFromOutline(lookGet(file, "TextOutline"));  // saved before there were effects
        set(key, v.empty() ? def : v);
    });
    g_api->notify("Radio Wheel", "Preset", (g_lookNames[i] + ". Use Reload Plugins to refresh these pages.").c_str());
}

void onSaveLook(uintptr_t) {
    CreateDirectoryA(g_looks.c_str(), nullptr);
    std::string name;
    for (int n = 1; n < 100 && name.empty(); ++n) {
        const std::string t = "My Preset " + std::to_string(n);
        if (GetFileAttributesA((g_looks + t + ".ini").c_str()) == INVALID_FILE_ATTRIBUTES) name = t;
    }
    if (name.empty()) return g_api->notify("Radio Wheel", "Not saved", "There are 99 saved presets already.");
    const std::string file = g_looks + name + ".ini";
    bool ok = true;
    eachLookKey([&](const char* key, const std::string& def) { ok &= WritePrivateProfileStringA("Look", key, get(key, def.c_str()).c_str(), file.c_str()) != 0; });
    g_api->notify("Radio Wheel", ok ? "Preset saved" : "Not saved",
                  ok ? (name + ". Rename the file in mods\\RadioWheel\\looks if you like; Reload Plugins lists it.").c_str()
                     : "The looks folder could not be written.");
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

// ---- stations: mods\RadioWheel\stations.txt ----
std::string g_stationsFile;
StationPrefs g_listed;  // as they were when this page was made; the file is read again for every change

enum StationAction { kStar, kHide, kShow, kEarlier, kLater, kFirst, kLast, kStationActions };
const char* const kStationAction[kStationActions][2] = {
    {"Favorite", "Star it, and put it on the favorites page"},
    {"Hide", "Take it off the wheel. It still shows while it plays"},
    {"Show Normally", "Not a favorite, and not hidden"},
    {"Move Earlier", "One place back, counterclockwise"},
    {"Move Later", "One place on, clockwise"},
    {"Move to the Start", "Right after radio off"},
    {"Move to the End", "Right before radio off"},
};

void onStation(uintptr_t data) {
    const uint32_t id = g_listed[data / kStationActions].id;
    const int what = static_cast<int>(data % kStationActions);
    StationPrefs v = loadStations(g_stationsFile);
    StationPref* s = findStation(v, id);
    if (!s) return g_api->notify("Radio Wheel", "Not changed", "That station isn't in stations.txt any more. Use Reload Plugins.");
    const std::string name = s->name;
    std::string done;
    if (what <= kShow) {
        s->state = what == kStar ? kFavorite : what == kHide ? kHidden : kShown;
        done = what == kStar ? "Favorite" : what == kHide ? "Hidden" : "Shown";
    } else {
        const int at = static_cast<int>(s - v.data()), n = static_cast<int>(v.size()), step = what == kEarlier || what == kFirst ? -1 : 1;
        int to = at;
        for (int i = at + step; i >= 0 && i < n; i += step) {
            if (v[i].state == kHidden) continue;  // a step that can't be seen isn't one
            to = i;
            if (what == kEarlier || what == kLater) break;
        }
        if (to != at) placeStation(v, id, v[to].id, step > 0);
        int place = 0, all = 0;
        for (const StationPref& o : v) {
            if (o.state == kHidden && o.id != id) continue;
            ++all;
            if (o.id == id) place = all;
        }
        done = "Place " + std::to_string(place) + " of " + std::to_string(all);
    }
    const bool ok = saveStations(g_stationsFile, v);
    g_api->notify("Radio Wheel", name.c_str(), ok ? done.c_str() : "Not saved: stations.txt could not be written.");
}

void onStationsReset(uintptr_t) {
    const bool ok = DeleteFileA(g_stationsFile.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND;
    g_api->notify("Radio Wheel", ok ? "Stations reset" : "Not reset",
                  ok ? "The game's order, no favorites, nothing hidden." : "stations.txt could not be deleted.");
}

void onStationsShowAll(uintptr_t) {
    StationPrefs v = loadStations(g_stationsFile);
    int n = 0;
    for (StationPref& s : v)
        if (s.state == kHidden) s.state = kShown, ++n;
    const bool ok = !n || saveStations(g_stationsFile, v);
    g_api->notify("Radio Wheel", ok ? "Hidden stations" : "Not saved", ok ? (std::to_string(n) + " shown again").c_str() : "stations.txt could not be written.");
}

void onStationsMissing(uintptr_t) {
    g_api->notify("Radio Wheel", "No stations yet", "Open the wheel once, then use Reload Plugins.");
}

void onInFrame(bool on, uintptr_t) {
    const std::string ini = hookIniPath();
    const bool ok = !ini.empty() && hookInFrameSet(ini, on);
    g_api->notify("Radio Wheel", ok ? kInFrameLabel : "Not saved", ok ? "Applies the next time the game starts." : "ViceHook.ini could not be written.");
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
    if (info) *info = {2, "Radio Wheel", "1.3", "local", "Settings for the radio wheel"};

    uint32_t menu = api->register_submenu("Radio Wheel", "Logos, ring color, text and key of the radio wheel");
    if (!menu) return -3;
    g_looks = g_ini.substr(0, g_ini.size() - 4) + "\\looks\\";  // mods\RadioWheel\looks
    if (uint32_t looks = api->register_child_submenu(menu, "Presets", "Whole sets of settings to switch between, GTA V's among them, and your own")) {
        api->add_action(looks, "Save Current Settings", "Saves how the wheel looks now as My Preset 1, 2 and so on", onSaveLook, 0);
        g_lookNames.clear();
        for (const Preset& p : kPreset) g_lookNames.push_back(p.name);
        WIN32_FIND_DATAA d;
        HANDLE f = FindFirstFileA((g_looks + "*.ini").c_str(), &d);
        for (BOOL more = f != INVALID_HANDLE_VALUE; more && g_lookNames.size() < 100; more = FindNextFileA(f, &d)) {
            const std::string n = std::string(d.cFileName).substr(0, strlen(d.cFileName) - 4);
            if (!isPresetName(n)) g_lookNames.push_back(n);
        }
        if (f != INVALID_HANDLE_VALUE) FindClose(f);
        for (uintptr_t i = 0; i < g_lookNames.size(); ++i)
            api->add_action(looks, g_lookNames[i].c_str(), i < static_cast<uintptr_t>(kPresets) ? kPreset[i].about : "Use this saved preset", onLoadLook, i);
    }
    g_stationsFile = g_ini.substr(0, g_ini.size() - 4) + "\\stations.txt";
    if (uint32_t stations = api->register_child_submenu(menu, "Stations", "Favorites, order and hidden stations")) {
        g_listed = loadStations(g_stationsFile);
        if (g_listed.empty()) api->add_action(stations, "Open the Wheel First", "The stations are listed here once the wheel has been open", onStationsMissing, 0);
        for (uintptr_t i = 0; i < g_listed.size(); ++i)
            if (uint32_t one = api->register_child_submenu(stations, g_listed[i].name.c_str(), "Favorite, hide or move this station"))
                for (uintptr_t k = 0; k < kStationActions; ++k)
                    api->add_action(one, kStationAction[k][0], kStationAction[k][1], onStation, i * kStationActions + k);
        api->add_action(stations, "Show All Hidden", "Puts every hidden station back on the wheel", onStationsShowAll, 0);
        api->add_action(stations, "Reset Stations", "The game's order, no favorites, nothing hidden. Can't be undone", onStationsReset, 0);
    }
    const char* const titles[kPages][2] = {{"Logos", "Shape, color, opacity and size of the logos"},
                                           {"Selection Ring", "The ring around the selected station"},
                                           {"Text", "The station, song and artist in the middle"},
                                           {"Seek Bar", "The seek bars: on or off, color, size and opacity"},
                                           {"Controls", "The keys and buttons listed on screen: on or off, where, how large, and which controller's"},
                                           {"Effects", "The screen filter, blur, darkness and slow motion while the wheel is open"},
                                           {"Wheel", "Shape, size, position, key and mouse"},
                                           {"Wheel Background", "The see-through shape behind the wheel: on or off, color, opacity, size and border"}};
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
    if (!hookIniPath().empty()) api->add_toggle(pages[kWheel], kInFrameLabel, kInFrameAbout, hookInFrame(hookIniPath()) == 1, onInFrame, 0);
    api->add_slider(pages[kWheel], "Mouse Speed", "How far the mouse moves the selection on the wheel",
                    scale > 0 ? scale : 1.0f, 0.2f, 5.0f, 0.1f, onMouse, 0);
    if (uint32_t colors = api->register_child_submenu(pages[kRing], "Ring Color", "The color of the ring")) {
        api->add_action(colors, kStationLabel, "The selected station's own color: the main color of its logo", onStationColor, 0);
        for (uintptr_t i = 0; i < sizeof kColors / sizeof *kColors; ++i)
            api->add_action(colors, kColors[i], "Use this ring color", onRingColor, i);
        api->add_action(colors, "Custom", "How to use a color of your own, by its hex code", onCustomColor, 0);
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
    if (uint32_t colors = api->register_child_submenu(pages[kText], "Text Color", "The color of all the text")) {
        api->add_action(colors, kStationLabel, "The selected station's own color", onStationColor, 1);
        for (uintptr_t i = 0; i < sizeof kColors / sizeof *kColors; ++i)
            api->add_action(colors, kColors[i], "Use this text color", onTextColor, i);
        api->add_action(colors, "Custom", "How to use a color of your own, by its hex code", onCustomColor, 1);
    }
    if (uint32_t shapes = api->register_child_submenu(pages[kSeek], "Seek Bar Shape", "The seek bars' ends: square, rounded corners, or fully round"))
        for (uintptr_t i = 0; i < static_cast<uintptr_t>(kShapeCount); ++i)
            api->add_action(shapes, kShapeNames[i], "Use this shape", onSeekShape, i);
    if (uint32_t effects = api->register_child_submenu(pages[kSeek], "Seek Bar Effect", "What goes around the seek bars: an outline, a drop shadow, a glow"))
        for (uintptr_t i = 0; i < static_cast<uintptr_t>(kEffectCount); ++i)
            api->add_action(effects, kEffectNames[i], "Use this effect", onSeekEffect, i);
    if (uint32_t effects = api->register_child_submenu(pages[kText], "Text Effect", "What goes around the text: an outline, a drop shadow, a glow"))
        for (uintptr_t i = 0; i < static_cast<uintptr_t>(kEffectCount); ++i)
            api->add_action(effects, kEffectNames[i], "Use this text effect", onEffect, i);
    if (uint32_t colors = api->register_child_submenu(pages[kText], "Effect Color", "The color of the outline, shadow or glow")) {
        api->add_action(colors, "Automatic", "Black, or white around dark text", onEffectAuto, 0);
        api->add_action(colors, kStationLabel, "The selected station's own color", onStationColor, 3);
        for (uintptr_t i = 0; i < sizeof kColors / sizeof *kColors; ++i)
            api->add_action(colors, kColors[i], "Use this effect color", onEffectColor, i);
        api->add_action(colors, "Custom", "How to use a color of your own, by its hex code", onCustomColor, 5);
    }
    if (uint32_t shapes = api->register_child_submenu(pages[kWheel], "Wheel Shape", "The line the stations sit on; the background takes the same shape"))
        for (uintptr_t i = 0; i < static_cast<uintptr_t>(kWheelShapeCount); ++i)
            api->add_action(shapes, kWheelShapeNames[i], kWheelShapeAbout[i], onWheelShape, i);
    if (uint32_t colors = api->register_child_submenu(pages[kBackPage], "Background Color", "The color of the background behind the wheel")) {
        api->add_action(colors, kStationLabel, "The selected station's own color", onStationColor, 4);
        for (uintptr_t i = 0; i < sizeof kColors / sizeof *kColors; ++i)
            api->add_action(colors, kColors[i], "Use this background color", onBackColor, i);
        api->add_action(colors, "Custom", "How to use a color of your own, by its hex code", onCustomColor, 9);
    }
    if (uint32_t colors = api->register_child_submenu(pages[kBackPage], "Border Color", "The color of the line around the background")) {
        api->add_action(colors, kStationLabel, "The selected station's own color", onStationColor, 5);
        for (uintptr_t i = 0; i < sizeof kColors / sizeof *kColors; ++i)
            api->add_action(colors, kColors[i], "Use this border color", onBorderColor, i);
        api->add_action(colors, "Custom", "How to use a color of your own, by its hex code", onCustomColor, 10);
    }
    if (uint32_t colors = api->register_child_submenu(pages[kSeek], "Seek Bar Color", "The color of the seek bars")) {
        api->add_action(colors, kStationLabel, "The station's own color", onStationColor, 2);
        for (uintptr_t i = 0; i < sizeof kColors / sizeof *kColors; ++i)
            api->add_action(colors, kColors[i], "Use this seek bar color", onSeekColor, i);
        api->add_action(colors, "Custom", "How to use a color of your own, by its hex code", onCustomColor, 2);
    }
    if (uint32_t aligns = api->register_child_submenu(pages[kControls], "Controls Position", "Where the lines of controls go"))
        for (uintptr_t i = 0; i < 3; ++i)
            api->add_action(aligns, kAligns[i], i == 1 ? "Centered under the wheel" : "In that bottom corner of the screen", onAlign, i);
    if (uint32_t styles = api->register_child_submenu(pages[kControls], "Controller Buttons", "Xbox or PlayStation buttons in the controls"))
        for (uintptr_t i = 0; i < static_cast<uintptr_t>(kPadStyleCount); ++i)
            api->add_action(styles, kPadStyles[i], i == 3 ? "Keys and mouse buttons, also while a controller is used" : i ? "Always show these buttons" : "Go by the controller that is plugged in", onPadStyle, i);
    if (uint32_t combos = api->register_child_submenu(pages[kWheel], "Controller Button", "Held, it opens the wheel. With the other button held first it is left to the game"))
        for (uintptr_t i = 0; i < sizeof kCombos / sizeof *kCombos; ++i)
            api->add_action(combos, (std::string(kCombos[i][1]) + " (" + kCombos[i][0] + " first: game's)").c_str(), "Use this button", onCombo, i);
    if (uint32_t keys = api->register_child_submenu(pages[kWheel], "Wheel Key", "The key to hold to open the wheel"))
        for (uintptr_t i = 0; i < sizeof kKeys / sizeof *kKeys; ++i)
            api->add_action(keys, kKeys[i], "Hold this key to open the wheel", onKey, i);
    api->add_action(menu, "Reset to Defaults", "Puts every radio wheel setting back, the key included", onReset, 0);
    return 0;
}
