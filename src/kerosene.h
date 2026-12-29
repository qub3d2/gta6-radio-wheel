// The wheel's settings page in Kerosene (github.com/ACDevkit/Kerosene), a mod menu that runs on ViceHook too: with
// Kerosene installed, RadioWheel.asi is one of its addons, and the page is under Addons > Radio Wheel. Like the
// Menyoo page (menyoo/menu.cpp) it writes RadioWheel.ini and stations.txt, which the wheel reads again when they
// change. Included by plugin.cpp; without Kerosene nothing here ever runs.
#pragma once
#include "kerosene_addon.h"
#include "lang.h"

std::atomic<bool> g_keroMenu{false};     // Kerosene's menu is open: the wheel's key is the menu's to type with
std::atomic<bool> g_keroPreview{false};  // ... and the wheel is shown beside it, to see the settings change

namespace kero {

const char kVersion[] = "0.12.1";

const KeroseneApiV1* api;
void* ctx;
KeroItem switchRow[kSwitches], numberRow[kNumbers], fontRow, effectRow, seekEffectRow, seekShapeRow, wheelShapeRow, keyRow, comboRow, mouseRow, padStyleRow, previewRow, alignRow, langRow;
KeroMenu stationsPage, looksPage;
bool stale;  // the stations and presets pages are to be listed again

const char* const kColors[] = {"Blue", "White", "Black", "Red", "Orange", "Yellow", "Green", "Teal", "Purple", "Pink"};
// The colour settings: a list of the setting's own word if it has one (the effect: Automatic), Same as Station (the
// selected station's own colour), the named colours and Custom last, and under it a row to type Custom's hex code into. The code typed last is
// kept in the ini as <key>Custom, so picking Custom brings it back.
struct ColorRow {
    const char *key, *label, *about, *own, *ownLabel;  // own: that word in the ini, or null
    Page page;
    KeroItem list, hex;
    std::vector<const char*> names;
};
ColorRow colorRow[] = {
    {"RingColor", "Ring Color", "The color of the ring. Same as Station: the selected station's own color, the main color of its logo.", nullptr, nullptr, kRing},
    {"TextColor", "Text Color", "The color of all the text. Same as Station: the selected station's own color.", nullptr, nullptr, kText},
    {"TextEffectColor", "Effect Color", "The color of the outline, shadow or glow. Automatic: black, or white around dark text. Same as Station: the selected station's own color.", "auto", "Automatic", kText},
    {"SeekBarColor", "Seek Bar Color", "The color of the seek bars. Same as Station: the station's own color.", nullptr, nullptr, kSeek},
    {"WheelBackgroundColor", "Background Color", "The color of the background behind the wheel. Same as Station: the selected station's own color.", nullptr, nullptr, kBackPage},
    {"WheelBorderColor", "Border Color", "The color of the line around the background. Same as Station: the selected station's own color.", nullptr, nullptr, kBackPage},
};
const char* const kKeys[] = {"Z", "X", "B", "N", "J", "K", "L", "CapsLock"};
const char* const kCombos[][2] = {{"LB", "Left"}, {"LB", "Right"}, {"LB", "Down"}, {"LB", "Up"},
                                  {"RB", "Left"}, {"RB", "Right"}, {"Back", "Left"}, {"LS", "RS"}};
const char* const kComboNames[] = {"Left (LB first: game's menu)", "Right (LB first: game's)", "Down (LB first: game's)", "Up (LB first: game's)", "Left (RB first: game's menu)", "Right (RB first: game's)", "Left (Back first: game's)", "RS (LS first: game's)"};
const char* const kPadKeys[][2] = {{"PadComboHold", "LB"}, {"PadComboPress", "Left"}, {"PadNextEpisode", "Y"}, {"PadPrevEpisode", "RB"},
                                   {"PadPlayPause", "X"},  {"PadSkipBack", "B"},      {"PadSkipAhead", "A"},   {"PadPage", "RS"},
                                   {"KeyNextEpisode", "Space"}, {"KeyPrevEpisode", "Ctrl"}, {"KeyPlayPause", "Shift"},
                                   {"PadFavorite", "Y"},   {"PadMove", "X"}, {"PadPower", "B"}};
// The game's own, some that come with Windows, and the files in RadioWheel\fonts.
std::vector<std::string> fonts;
std::vector<const char*> fontNames;
std::vector<std::string> looks;  // the presets: kPreset, then the saved ones
StationPrefs listed;             // as the stations page shows them

std::string get(const char* key, const char* def) { return iniGet("RadioWheel", key, def); }
void set(const char* key, const std::string& value) {
    if (!WritePrivateProfileStringA("RadioWheel", key, value.c_str(), iniPath().c_str()) && api)
        api->notify(ctx, (std::string("Radio Wheel: ") + tr("RadioWheel.ini could not be written")).c_str());
}
void say(const std::string& text) {
    if (api) api->notify(ctx, ("Radio Wheel: " + text).c_str());
}
std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return s;
}
// A list's choices in the language of the pages.
std::vector<const char*> trAll(const char* const* names, int n) {
    std::vector<const char*> v;
    for (int i = 0; i < n; ++i) v.push_back(tr(names[i]));
    return v;
}
// Language in the ini: auto (as Kerosene's own menu) or the start of a language's code. 0: auto, then kLangs.
int langNow() { return langIndex(get("Language", "auto")) + 1; }
// Kerosene's language, from its settings.ini (language=ru-RU). English where it doesn't say, or has one the wheel hasn't.
Lang keroseneLang() {
    Lang found = kEnglish;
    if (FILE* f = fopen((g_dir + "Kerosene\\settings.ini").c_str(), "r")) {
        char line[512];
        while (fgets(line, sizeof line, f))
            if (strncmp(line, "language=", 9) == 0) {
                const std::string code(line + 9, strcspn(line + 9, " \t\r\n"));
                if (const int i = langIndex(code); i >= 0) found = static_cast<Lang>(i);
            }
        fclose(f);
    }
    return found;
}
Lang langWanted() {
    const int i = langNow();
    return i ? static_cast<Lang>(i - 1) : keroseneLang();
}
template <class T, size_t N> int indexOf(T (&names)[N], const std::string& value, int otherwise) {
    for (size_t i = 0; i < N; ++i)
        if (_stricmp(names[i], value.c_str()) == 0) return static_cast<int>(i);
    return otherwise;
}

bool switchOn(int i) {
    const std::string v = get(kSwitch[i].key, "");
    return _stricmp(v.c_str(), kSwitch[i].on) == 0 || (kSwitch[i].def && _stricmp(v.c_str(), kSwitch[i].off) != 0);
}
int numberNow(int i) {
    const Number& n = kNumber[i];
    const std::string t = get(n.key, "");
    char* end = nullptr;
    double v = strtod(t.c_str(), &end);
    if (end == t.c_str()) v = n.def;
    return static_cast<int>(v < n.min ? n.min : v > n.max ? n.max : v);
}
std::string colorCustom(const ColorRow& r) {
    const std::string now = hexCode(get(r.key, "")), kept = hexCode(get((std::string(r.key) + "Custom").c_str(), ""));
    return !now.empty() ? now : !kept.empty() ? kept : "FFFFFF";
}
int colorNow(const ColorRow& r) {
    const std::string v = get(r.key, lookTextDef(r.key));
    if (r.own && _stricmp(v.c_str(), r.own) == 0) return 0;
    const int first = r.own ? 1 : 0;  // where Same as Station is; ring: its word in TextColor and SeekBarColor up to 0.11.2
    if (stationWord(v) || _stricmp(v.c_str(), "ring") == 0) return first;
    const int i = indexOf(kColors, v, -1);
    return i < 0 ? static_cast<int>(r.names.size()) - 1 : i + first + 1;
}
void colorShow(ColorRow& r) {
    api->item_set_list(ctx, r.list, colorNow(r));
    if (r.hex && KEROSENE_API_HAS(api, item_set_text)) api->item_set_text(ctx, r.hex, ("#" + colorCustom(r)).c_str());
}
int fontNow() {
    const std::string v = get("Font", "game");
    for (size_t i = 0; i < fonts.size(); ++i)
        if (_stricmp(fonts[i].c_str(), v.c_str()) == 0) return static_cast<int>(i);
    return 0;
}
int comboNow() {
    const std::string hold = get("PadComboHold", "LB"), press = get("PadComboPress", "Left");
    for (int i = 0; i < 8; ++i)
        if (_stricmp(kCombos[i][0], hold.c_str()) == 0 && _stricmp(kCombos[i][1], press.c_str()) == 0) return i;
    return 0;
}
float mouseNow() {
    const float v = static_cast<float>(atof(get("MouseScale", "1.0").c_str()));
    return v > 0 ? (std::min)((std::max)(v, 0.2f), 5.0f) : 1.0f;
}

// Many settings at once take a while to write (Windows saves the ini on each): done as a job, off the menu's own fiber.
void later(const char* label, KeroJobFn fn, void* user) {
    if (api->post_job(ctx, label, fn, user) != KEROSENE_OK) fn(user);
}

// Shows what the ini holds, after a preset or the defaults changed many settings at once.
void refresh() {
    for (int i = 0; i < kSwitches; ++i) api->item_set_toggle(ctx, switchRow[i], switchOn(i));
    for (int i = 0; i < kNumbers; ++i) api->item_set_int(ctx, numberRow[i], numberNow(i));
    for (ColorRow& r : colorRow) colorShow(r);
    api->item_set_list(ctx, fontRow, fontNow());
    api->item_set_list(ctx, effectRow, effectIndex(get("TextEffect", "outline")));
    api->item_set_list(ctx, seekEffectRow, effectIndex(get("SeekBarEffect", "outline")));
    api->item_set_list(ctx, seekShapeRow, shapeIndex(get("SeekBarShape", "rectangle")));
    api->item_set_list(ctx, wheelShapeRow, wheelShapeIndex(get("WheelShape", "circle")));
    api->item_set_list(ctx, keyRow, indexOf(kKeys, get("Key", "Z"), 0));
    api->item_set_list(ctx, comboRow, comboNow());
    api->item_set_float(ctx, mouseRow, mouseNow());
    api->item_set_list(ctx, alignRow, indexOf(kAligns, get("ControlsAlign", "right"), 2));
    api->item_set_list(ctx, padStyleRow, padStyleIndex(get("PadStyle", "auto")));
    api->item_set_list(ctx, langRow, langNow());
}

void KEROSENE_CALL onSwitch(void* user, int32_t on) {
    const Switch& w = kSwitch[reinterpret_cast<uintptr_t>(user)];
    set(w.key, on ? w.on : w.off);
}
void KEROSENE_CALL onNumber(void* user, int32_t v) { set(kNumber[reinterpret_cast<uintptr_t>(user)].key, std::to_string(v)); }
void KEROSENE_CALL onColor(void* user, int32_t i) {
    ColorRow& r = colorRow[reinterpret_cast<uintptr_t>(user)];
    const int named = i - (r.own ? 1 : 0) - 1;  // -1: Same as Station
    const std::string was = hexCode(get(r.key, ""));  // a code written into the ini by hand is kept for Custom too
    if (!was.empty()) set((std::string(r.key) + "Custom").c_str(), was);
    if (r.own && i <= 0) set(r.key, r.own);
    else if (named < 0) set(r.key, "station");
    else if (named >= 0 && named < 10) set(r.key, lower(kColors[named]));
    else set(r.key, colorCustom(r));
    colorShow(r);
}
void KEROSENE_CALL onHex(void* user, const char* text) {
    ColorRow& r = colorRow[reinterpret_cast<uintptr_t>(user)];
    const std::string code = hexCode(text ? text : "");
    if (code.empty()) {
        say(tr("that isn't a hex color code. Six digits, like FF5FA8"));
        return colorShow(r);
    }
    set((std::string(r.key) + "Custom").c_str(), code);
    set(r.key, code);
    colorShow(r);
}
void KEROSENE_CALL onEffect(void*, int32_t i) { set("TextEffect", kEffects[i >= 0 && i < kEffectCount ? i : 1]); }
void KEROSENE_CALL onSeekEffect(void*, int32_t i) { set("SeekBarEffect", kEffects[i >= 0 && i < kEffectCount ? i : 1]); }
void KEROSENE_CALL onSeekShape(void*, int32_t i) { set("SeekBarShape", kShapes[i >= 0 && i < kShapeCount ? i : 0]); }
void KEROSENE_CALL onWheelShape(void*, int32_t i) { set("WheelShape", kWheelShapes[i >= 0 && i < kWheelShapeCount ? i : 0]); }
void KEROSENE_CALL onFont(void*, int32_t i) {
    if (i >= 0 && i < static_cast<int>(fonts.size())) set("Font", fonts[i]);
}
void KEROSENE_CALL onKey(void*, int32_t i) { set("Key", kKeys[i]); }
void KEROSENE_CALL onPadStyle(void*, int32_t i) { set("PadStyle", kPadStyleIni[i >= 0 && i < kPadStyleCount ? i : 0]); }
void KEROSENE_CALL onAlign(void*, int32_t i) { set("ControlsAlign", lower(kAligns[i >= 0 && i < 3 ? i : 2])); }
void KEROSENE_CALL onCombo(void*, int32_t i) {
    set("PadComboHold", kCombos[i][0]);
    set("PadComboPress", kCombos[i][1]);
}
void KEROSENE_CALL onMouse(void*, float v) {
    char b[16];
    snprintf(b, sizeof b, "%.1f", v);
    set("MouseScale", b);
}
void KEROSENE_CALL onInFrame(void*, int32_t on) {
    const std::string ini = hookIniPath();
    if (ini.empty() || !hookInFrameSet(ini, on != 0)) return say(tr("ViceHook.ini could not be written"));
    say(tr(on ? "drawn in the game's frame from the next start of the game" : "drawn in a window over the game from the next start of the game"));
}
void KEROSENE_CALL onLanguage(void*, int32_t i) {
    set("Language", i > 0 && i <= kLangCount ? kLangs[i - 1].code : "auto");
    const Lang next = langWanted();
    if (next != g_lang) say(trIn(next, "the language changes the next time the game starts"));  // in the new language
}
void KEROSENE_CALL onPreview(void*, int32_t on) { g_keroPreview = on != 0; }
void KEROSENE_CALL onResetJob(void*) {
    for (const Switch& w : kSwitch) set(w.key, w.def ? w.on : w.off);
    for (const Number& v : kNumber) set(v.key, std::to_string(v.def));
    for (int i = 0; i < kLookTexts; ++i) set(kLookText[i], kLookTextDef[i]);
    set("MouseScale", "1.0");
    set("ControlsAlign", "right");
    set("PadStyle", "auto");
    set("Language", "auto");
    set("Key", "Z");
    for (auto& k : kPadKeys) set(k[0], k[1]);
    refresh();
    say(tr("defaults restored"));
}
void KEROSENE_CALL onReset(void* user) { later(tr("Restoring the wheel's defaults"), onResetJob, user); }

// ---- presets: the ones in settings.h, then the saved ones, mods\RadioWheel\looks\<name>.ini ----
std::string looksDir() { return g_dir + "RadioWheel\\looks\\"; }
template <class F> void eachLookKey(F fn) {
    for (int i = 0; i < kSwitches; ++i)
        if (lookSwitch(i)) fn(kSwitch[i].key, std::string(kSwitch[i].def ? kSwitch[i].on : kSwitch[i].off));
    for (int i = 0; i < kNumbers; ++i)
        if (lookNumber(i)) fn(kNumber[i].key, std::to_string(kNumber[i].def));
    for (int i = 0; i < kLookTexts; ++i) fn(kLookText[i], std::string(kLookTextDef[i]));
}
void KEROSENE_CALL onLoadLookJob(void* user) {
    const size_t i = reinterpret_cast<uintptr_t>(user);
    if (i >= looks.size()) return;
    const std::string file = looksDir() + looks[i] + ".ini";
    eachLookKey([&](const char* key, const std::string& def) {
        char b[64] = "";
        if (i >= kPresets) GetPrivateProfileStringA("Look", key, "", b, sizeof b, file.c_str());
        std::string v = i < kPresets ? presetValue(kPreset[i], key) : std::string(b);
        if (v.empty() && i >= kPresets && _stricmp(key, "TextEffect") == 0) {  // saved before there were effects
            GetPrivateProfileStringA("Look", "TextOutline", "", b, sizeof b, file.c_str());
            if (*b) v = effectFromOutline(b);
        }
        set(key, v.empty() ? def : v);
    });
    refresh();
    say(tr("preset: ") + std::string(i < kPresets ? tr(kPreset[i].name) : looks[i].c_str()));
}
void KEROSENE_CALL onLoadLook(void* user) { later(tr("Loading a preset"), onLoadLookJob, user); }
void KEROSENE_CALL onSaveLookJob(void*) {
    CreateDirectoryA(looksDir().c_str(), nullptr);
    std::string name;
    for (int n = 1; n < 100 && name.empty(); ++n) {
        const std::string t = "My Preset " + std::to_string(n);
        if (GetFileAttributesA((looksDir() + t + ".ini").c_str()) == INVALID_FILE_ATTRIBUTES) name = t;
    }
    if (name.empty()) return say(tr("not saved: there are 99 saved presets already"));
    const std::string file = looksDir() + name + ".ini";
    bool ok = true;
    eachLookKey([&](const char* key, const std::string& def) {
        ok &= WritePrivateProfileStringA("Look", key, get(key, def.c_str()).c_str(), file.c_str()) != 0;
    });
    stale = true;
    say(ok ? tr("saved as ") + name + tr(" (rename the file in mods\\RadioWheel\\looks if you like)") : tr("the looks folder could not be written"));
}
void KEROSENE_CALL onSaveLook(void* user) { later(tr("Saving a preset"), onSaveLookJob, user); }

// ---- stations: mods\RadioWheel\stations.txt ----
const char* const kStates[] = {"Shown", "Favorite", "Hidden"};
void KEROSENE_CALL onStation(void* user, int32_t state) {
    const size_t i = reinterpret_cast<uintptr_t>(user);
    if (i >= listed.size() || state < 0 || state > 2) return;
    StationPrefs v = loadStations(stationsPath());
    StationPref* s = findStation(v, listed[i].id);
    if (!s) return say(tr("that station isn't in stations.txt any more"));
    s->state = static_cast<StationState>(state);
    if (!saveStations(stationsPath(), v)) say(tr("stations.txt could not be written"));
}
void KEROSENE_CALL onShowAll(void*) {
    StationPrefs v = loadStations(stationsPath());
    int n = 0;
    for (StationPref& s : v)
        if (s.state == kHidden) s.state = kShown, ++n;
    const bool ok = !n || saveStations(stationsPath(), v);
    stale = true;
    say(ok ? tr("hidden stations shown again: ") + std::to_string(n) : tr("stations.txt could not be written"));
}
void KEROSENE_CALL onStationsReset(void*) {
    const bool ok = DeleteFileA(stationsPath().c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND;
    stale = true;
    say(tr(ok ? "stations reset: the game's order, no favorites, nothing hidden" : "stations.txt could not be deleted"));
}
void KEROSENE_CALL noStations(void*, char* out, uint32_t cap) { snprintf(out, cap, "%s", tr("open the wheel once")); }

// The two pages whose rows depend on files: listed when the addon starts, when Kerosene's menu opens, and after a
// change that adds or removes rows.
std::string filesNow();
std::string listedFrom;
void listPages() {
    stale = false;
    listedFrom = filesNow();
    if (!KEROSENE_API_HAS(api, menu_clear)) {
        if (!listed.empty() || !looks.empty()) return;  // an older Kerosene: listed once
    } else {
        api->menu_clear(ctx, stationsPage);
        api->menu_clear(ctx, looksPage);
    }
    listed = loadStations(stationsPath());
    static std::vector<const char*> states;
    states = trAll(kStates, 3);
    if (listed.empty()) api->add_info(ctx, stationsPage, tr("No Stations Yet"), tr("The stations are listed here once the wheel has been open."), noStations, nullptr);
    for (size_t i = 0; i < listed.size() && i < 100; ++i)
        api->add_list(ctx, stationsPage, listed[i].name.c_str(),
                      tr("Favorite: starred, and on the favorites page. Hidden: off the wheel, though it still shows while it plays. "
                      "To reorder, hold right click (or X) on the wheel and move."),
                      states.data(), 3, listed[i].state, onStation, reinterpret_cast<void*>(i));
    api->add_action(ctx, stationsPage, tr("Show All Hidden"), tr("Puts every hidden station back on the wheel."), onShowAll, nullptr);
    api->add_action(ctx, stationsPage, tr("Reset Stations"), tr("The game's order, no favorites, nothing hidden. Can't be undone."), onStationsReset, nullptr);

    api->add_action(ctx, looksPage, tr("Save Current Settings"), tr("Saves how the wheel looks now as My Preset 1, 2 and so on."), onSaveLook, nullptr);
    looks.clear();
    for (const Preset& p : kPreset) looks.push_back(p.name);
    WIN32_FIND_DATAA d;
    HANDLE f = FindFirstFileA((looksDir() + "*.ini").c_str(), &d);
    for (BOOL more = f != INVALID_HANDLE_VALUE; more && looks.size() < 100; more = FindNextFileA(f, &d)) {
        const std::string n = std::string(d.cFileName).substr(0, strlen(d.cFileName) - 4);
        if (!isPresetName(n)) looks.push_back(n);
    }
    if (f != INVALID_HANDLE_VALUE) FindClose(f);
    for (size_t i = 0; i < looks.size(); ++i)
        api->add_action(ctx, looksPage, i < kPresets ? tr(kPreset[i].name) : looks[i].c_str(), tr(i < kPresets ? kPreset[i].about : "Use this saved preset."), onLoadLook, reinterpret_cast<void*>(i));
}

// What the two pages were listed from: stations.txt's time of saving and the names of the saved presets. Listing the pages
// again on every opening of the menu made Kerosene stall for a moment, so they are only listed again when this differs.
std::string filesNow() {
    std::string t;
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (GetFileAttributesExA(stationsPath().c_str(), GetFileExInfoStandard, &d))
        t = std::to_string(d.ftLastWriteTime.dwHighDateTime) + "." + std::to_string(d.ftLastWriteTime.dwLowDateTime);
    WIN32_FIND_DATAA f;
    HANDLE h = FindFirstFileA((looksDir() + "*.ini").c_str(), &f);
    for (BOOL more = h != INVALID_HANDLE_VALUE; more; more = FindNextFileA(h, &f)) t += std::string("|") + f.cFileName;
    if (h != INVALID_HANDLE_VALUE) FindClose(h);
    return t;
}

void KEROSENE_CALL onTick(void*, double) {
    if (KEROSENE_API_HAS(api, pad_state) && api->pad_state) {  // which controller it is, for the wheel's prompts
        KeroPadStateV1 pad = {sizeof pad};
        g_keroPadKind = api->pad_state(ctx, &pad) == KEROSENE_OK && pad.connected ? (pad.kind == KEROSENE_PAD_KIND_PLAYSTATION ? 2 : 1) : 0;
    }
    const bool open = KEROSENE_API_HAS(api, get_state) && (api->get_state(ctx) & KEROSENE_STATE_MENU_OPEN);
    if (open && !g_keroMenu && filesNow() != listedFrom) stale = true;  // changed on the wheel or by hand since
    g_keroMenu = open;
    if (stale && open) listPages();
}

}  // namespace kero

// What Kerosene's tools and its Workshop read from the file without running it: the same as kerosene_addon_info says.
KEROSENE_ADDON_MANIFEST("io.github.qub3d2.radio-wheel", "Radio Wheel", "0.12.1", 0);

extern "C" {
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    if (!out) return KEROSENE_BAD_ARG;
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = 0;  // rows and a tick: every Kerosene with addons (0.10.0). The rest is asked for one by one
    snprintf(out->id, sizeof out->id, "io.github.qub3d2.radio-wheel");
    snprintf(out->name, sizeof out->name, "Radio Wheel");
    snprintf(out->version, sizeof out->version, "%s", kero::kVersion);
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* a) {
    using namespace kero;
    if (!a || a->abi_major != KEROSENE_ADDON_ABI_MAJOR) return KEROSENE_UNSUPPORTED_ABI;
    api = a;
    ctx = a->context;
    void* c = ctx;
    g_lang = langWanted();
    const KeroMenu root = a->menu_create(c, "Radio Wheel");
    const char* const titles[kPages][2] = {{"Logos", "Shape, color, opacity and size of the logos."},
                                           {"Selection Ring", "The ring around the selected station."},
                                           {"Text", "The station, song and artist in the middle."},
                                           {"Seek Bar", "The seek bars: on or off, color, size and opacity."},
                                           {"Controls", "The keys and buttons listed on screen: on or off, where, how large, and which controller's."},
                                           {"Effects", "The screen filter, blur, darkness and slow motion while the wheel is open."},
                                           {"Wheel", "Shape, size, position, key and mouse."},
                                           {"Wheel Background", "The see-through shape behind the wheel: on or off, color, opacity, size and border."}};
    KeroMenu pages[kPages];
    for (int p = 0; p < kPages; ++p) pages[p] = a->menu_create(c, tr(titles[p][0]));
    looksPage = a->menu_create(c, tr("Presets"));
    stationsPage = a->menu_create(c, tr("Stations"));
    if (!root || !looksPage || !stationsPage) return KEROSENE_ERROR;
    previewRow = a->add_toggle(c, root, tr("Show the Wheel"), tr("Shows the wheel while this menu is open, so you see what each setting does. "
                               "While the menu is open the wheel's key doesn't open it."), g_keroPreview.load(), onPreview, nullptr);
    a->add_link(c, root, tr("Presets"), tr("Whole sets of settings to switch between, GTA V's among them, and your own."), looksPage);
    a->add_link(c, root, tr("Stations"), tr("Favorites and hidden stations."), stationsPage);
    for (int p = 0; p < kPages; ++p) a->add_link(c, root, tr(titles[p][0]), tr(titles[p][1]), pages[p]);
    static std::vector<const char*> langNames;
    langNames = {tr("Auto")};
    for (const LangName& l : kLangs) langNames.push_back(l.name);
    langRow = a->add_list(c, root, tr("Language"), tr("The language of these settings pages and of the controls on the wheel. Auto: the same as Kerosene's. Applies the next time the game starts."),
                          langNames.data(), kLangCount + 1, langNow(), onLanguage, nullptr);
    a->add_action(c, root, tr("Reset to Defaults"), tr("Puts every radio wheel setting back, the key included."), onReset, nullptr);

    for (uintptr_t i = 0; i < kSwitches; ++i)
        switchRow[i] = a->add_toggle(c, pages[kSwitch[i].page], tr(kSwitch[i].label), tr(kSwitch[i].about), switchOn(static_cast<int>(i)), onSwitch, reinterpret_cast<void*>(i));
    for (uintptr_t i = 0; i < kNumbers; ++i) {
        const Number& n = kNumber[i];
        const char* fmt = i == kFadeTime || i == kPadHold ? "%d ms" : i == kSkip ? "%d s" : "%d%%";
        numberRow[i] = a->add_int(c, pages[n.page], tr(n.label), tr(n.about), numberNow(static_cast<int>(i)), n.min, n.max, n.step, fmt, onNumber, reinterpret_cast<void*>(i));
    }
    for (uintptr_t i = 0; i < sizeof colorRow / sizeof *colorRow; ++i) {
        ColorRow& r = colorRow[i];
        r.names.clear();
        if (r.own) r.names.push_back(tr(r.ownLabel));
        r.names.push_back(tr(kStationLabel));
        for (const char* color : kColors) r.names.push_back(tr(color));
        r.names.push_back(tr("Custom"));
        r.list = a->add_list(c, pages[r.page], tr(r.label), tr(r.about), r.names.data(), static_cast<uint32_t>(r.names.size()), colorNow(r), onColor, reinterpret_cast<void*>(i));
        r.hex = 0;
        if (KEROSENE_API_HAS(a, add_text_input) && a->add_text_input)
            r.hex = a->add_text_input(c, pages[r.page], tr((std::string("Custom ") + r.label).c_str()), tr("A color of your own, as a hex code: six digits, like FF5FA8."),
                                      tr("Hex color code, like FF5FA8"), ("#" + colorCustom(r)).c_str(), onHex, reinterpret_cast<void*>(i));
    }
    static std::vector<const char*> effectNames, shapeNames, wheelShapeNames, alignNames, padStyleNames, comboNames;  // kept while the rows are
    effectNames = trAll(kEffectNames, kEffectCount);
    shapeNames = trAll(kShapeNames, kShapeCount);
    wheelShapeNames = trAll(kWheelShapeNames, kWheelShapeCount);
    alignNames = trAll(kAligns, 3);
    padStyleNames = trAll(kPadStyles, kPadStyleCount);
    comboNames = trAll(kComboNames, 8);
    effectRow = a->add_list(c, pages[kText], tr("Text Effect"), tr("What goes around the text, so it reads on any background: an outline, a drop shadow, a glow."),
                            effectNames.data(), kEffectCount, effectIndex(get("TextEffect", "outline")), onEffect, nullptr);
    seekShapeRow = a->add_list(c, pages[kSeek], tr("Seek Bar Shape"), tr("The seek bars' ends: square, with rounded corners, or fully round."),
                               shapeNames.data(), kShapeCount, shapeIndex(get("SeekBarShape", "rectangle")), onSeekShape, nullptr);
    seekEffectRow = a->add_list(c, pages[kSeek], tr("Seek Bar Effect"), tr("What goes around the seek bars, so they read on any background: an outline, a drop shadow, a glow."),
                                effectNames.data(), kEffectCount, effectIndex(get("SeekBarEffect", "outline")), onSeekEffect, nullptr);
    wheelShapeRow = a->add_list(c, pages[kWheel], tr("Wheel Shape"), tr("The line the stations sit on: a circle, a square with rounded corners, or a square. The background takes the same shape."),
                                wheelShapeNames.data(), kWheelShapeCount, wheelShapeIndex(get("WheelShape", "circle")), onWheelShape, nullptr);
    fonts = {"game", "Arial", "Arial Black", "Bahnschrift", "Comic Sans MS", "Courier New", "Georgia", "Impact", "Segoe UI", "Tahoma", "Times New Roman", "Trebuchet MS", "Verdana"};
    WIN32_FIND_DATAA d;
    HANDLE f = FindFirstFileA((g_dir + "RadioWheel\\fonts\\*.ttf").c_str(), &d);
    for (BOOL more = f != INVALID_HANDLE_VALUE; more && fonts.size() < 100; more = FindNextFileA(f, &d)) fonts.push_back(d.cFileName);
    if (f != INVALID_HANDLE_VALUE) FindClose(f);
    fontNames.clear();
    for (size_t i = 0; i < fonts.size(); ++i) fontNames.push_back(i ? fonts[i].c_str() : tr("Game Font"));
    fontRow = a->add_list(c, pages[kText], tr("Font"), tr("Add your own: .ttf files in mods\\RadioWheel\\fonts."), fontNames.data(), static_cast<uint32_t>(fontNames.size()), fontNow(), onFont, nullptr);
    alignRow = a->add_list(c, pages[kControls], tr("Controls Position"), tr("Where the lines of controls go: a bottom corner of the screen, or centered under the wheel."), alignNames.data(), 3, indexOf(kAligns, get("ControlsAlign", "right"), 2), onAlign, nullptr);
    padStyleRow = a->add_list(c, pages[kControls], tr("Controller Buttons"), tr("The buttons shown in the controls. Xbox, PlayStation: always those buttons. Mouse and Keyboard: always keys and mouse buttons. Auto goes by what you opened the wheel with."), padStyleNames.data(), kPadStyleCount, padStyleIndex(get("PadStyle", "auto")), onPadStyle, nullptr);
    if (!hookIniPath().empty()) a->add_toggle(c, pages[kWheel], tr(kInFrameLabel), tr(kInFrameAbout), hookInFrame(hookIniPath()) == 1, onInFrame, nullptr);
    mouseRow = a->add_float(c, pages[kWheel], tr("Mouse Speed"), tr("How far the mouse moves the selection on the wheel."), mouseNow(), 0.2f, 5.0f, 0.1f, "x%.1f", onMouse, nullptr);
    keyRow = a->add_list(c, pages[kWheel], tr("Wheel Key"), tr("The key to hold to open the wheel."), kKeys, 8, indexOf(kKeys, get("Key", "Z"), 0), onKey, nullptr);
    comboRow = a->add_list(c, pages[kWheel], tr("Controller Button"), tr("Held, it opens the wheel. With the other button held first it is left to the game."), comboNames.data(), 8, comboNow(), onCombo, nullptr);

    listed.clear();
    looks.clear();
    listPages();
    a->register_tick(c, onTick, nullptr);
    logf("Kerosene %s found: the settings are under Addons > Radio Wheel", a->kerosene_version ? a->kerosene_version : "");
    return KEROSENE_OK;
}

KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) {
    g_keroMenu = false;
    g_keroPreview = false;
    g_keroPadKind = 0;
    kero::api = nullptr;
}
}
