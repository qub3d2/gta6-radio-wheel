// The look settings in RadioWheel.ini, shared by the wheel (src/plugin.cpp) and its Menyoo page (menyoo/menu.cpp).
#pragma once
#include <string>

enum Page { kLogos, kRing, kText, kSeek, kControls, kFxPage, kWheel, kBackPage, kPages };

// Numbers: percent, unless the text says otherwise.
enum NumberId {
    kUnselectedOpacity, kSelectedOpacity, kUnselectedSize, kSelectedSize, kRingThickness, kTextSize, kTextSpacing,
    kTextOpacity, kWheelSize, kWheelX, kWheelY, kDim, kFadeTime, kGameSpeed, kFilterStrength, kSkip, kSeekSize, kSeekOpacity, kSeekText, kControlsSize, kBlurStrength,
    kSeekLength, kStationSize, kTitleSize, kArtistSize,
    kBackOpacity, kBackSize, kBorderOpacity, kBorderWidth, kSpacing, kLogoSize, kPadHold, kNumbers
};
struct Number {
    const char* key;
    Page page;
    const char *label, *about;
    int def, min, max, step;
};
const Number kNumber[kNumbers] = {
    {"UnselectedOpacity", kLogos, "Unselected Opacity", "How solid the other stations' logos are, in percent", 25, 0, 100, 5},
    {"SelectedOpacity", kLogos, "Selected Opacity", "How solid the selected station's logo is, in percent", 100, 0, 100, 5},
    {"UnselectedSize", kLogos, "Unselected Size", "Size of the other stations' logos, in percent", 100, 50, 150, 5},
    {"SelectedSize", kLogos, "Selected Size", "Size of the selected station's logo, in percent", 105, 50, 200, 5},
    {"RingThickness", kRing, "Ring Thickness", "In percent. 0: no ring", 100, 0, 300, 25},
    {"TextSize", kText, "Text Size", "In percent", 90, 50, 200, 5},
    {"TextSpacing", kText, "Line Spacing", "Distance between the lines, in percent", 100, 80, 200, 5},
    {"TextOpacity", kText, "Text Opacity", "In percent", 85, 0, 100, 5},
    {"WheelSize", kWheel, "Wheel Size", "Size of the whole wheel without its text, in percent", 100, 60, 115, 5},
    {"WheelX", kWheel, "Left / Right", "Where the middle is, in percent of the screen. 50: centered", 50, 25, 75, 1},
    {"WheelY", kWheel, "Up / Down", "Where the middle is, in percent of the screen. Higher is lower down", 47, 30, 70, 1},
    {"BackgroundDim", kFxPage, "Screen Darkness", "How much the game darkens behind the wheel, in percent", 0, 0, 90, 5},
    {"FadeTime", kWheel, "Fade In Time", "In milliseconds. 0: the wheel appears at once", 0, 0, 500, 50},
    {"GameSpeed", kFxPage, "Game Speed", "Slow motion while the wheel is open, in percent. 100: off", 50, 10, 100, 10},
    {"FilterStrength", kFxPage, "Filter Strength", "How strong the screen filter is, in percent", 50, 10, 100, 10},
    {"SkipLength", kWheel, "Podcast Skip", "How far one skip goes back or forward, in seconds", 15, 5, 60, 5},
    {"SeekBarSize", kSeek, "Seek Bar Size", "Size of the seek bars and their times, in percent", 85, 50, 200, 5},
    {"SeekBarOpacity", kSeek, "Seek Bar Opacity", "How solid the seek bars and their times are, in percent", 70, 0, 100, 5},
    {"SeekBarTextSize", kSeek, "Seek Bar Text Size", "Size of the times beside the seek bars, in percent", 60, 50, 200, 5},
    {"ControlsSize", kControls, "Controls Text Size", "Size of the keys and buttons listed on screen, in percent", 90, 50, 200, 5},
    {"BlurStrength", kFxPage, "Blur Strength", "How strong the blur is, in percent", 30, 10, 100, 10},
    {"SeekBarLength", kSeek, "Seek Bar Length", "How long the seek bars are, in percent. Their height stays as Seek Bar Size sets it", 85, 50, 200, 5},
    {"StationTextSize", kText, "Station Name Size", "Size of the station's name, in percent of Text Size", 80, 50, 200, 5},
    {"TitleTextSize", kText, "Song Title Size", "Size of the song's title, in percent of Text Size", 100, 50, 200, 5},
    {"ArtistTextSize", kText, "Artist Size", "Size of the artist, in percent of Text Size", 100, 50, 200, 5},
    {"WheelBackgroundOpacity", kBackPage, "Background Opacity", "How solid the background is, in percent", 40, 0, 100, 5},
    {"WheelBackgroundSize", kBackPage, "Background Size", "How far the background reaches past the logos, in percent", 100, 80, 150, 5},
    {"WheelBorderOpacity", kBackPage, "Border Opacity", "How solid the line around the background is, in percent. 0: no border", 100, 0, 100, 5},
    {"WheelBorderWidth", kBackPage, "Border Width", "How thick the line around the background is, in percent", 125, 50, 400, 25},
    {"StationSpacing", kWheel, "Station Spacing", "How far the stations are from each other, in percent. The logos keep their size, so the wheel grows and shrinks with it; set low, they overlap", 100, 50, 150, 5},
    {"LogoSize", kLogos, "Logo Size", "Size of every logo, in percent. The wheel keeps its size, so smaller logos have more room between them", 100, 50, 200, 5},
    {"PadHoldTime", kWheel, "Controller Hold Time", "How long the controller button is held before the wheel opens, in milliseconds. 0: at once", 250, 0, 1000, 50},
};

// Choices of two words, the first one the default.
enum SwitchId {
    kRound, kColor, kShowStation, kShowTitle, kShowArtist, kStationCaps, kTitleCaps, kArtistCaps, kArtistFirst,
    kPadCombo, kFilter, kOnFoot, kOnDemand, kHints, kQuickTap, kRemember, kStars, kEdit, kOpenFavorites,
    kSeekBar, kSeekScale, kBlur, kSounds, kBack, kColorPrompts, kCoverFlip, kMuffle, kCarPageOn, kSwitches
};
struct Switch {
    const char* key;
    Page page;
    const char *on, *off;
    bool def;
    const char *label, *about;
};
const Switch kSwitch[kSwitches] = {
    {"LogoShape", kLogos, "round", "square", true, "Round Logos", "On: round logos. Off: square logos."},
    {"LogoColor", kLogos, "color", "bw", true, "Color Logos", "On: logos in color. Off: two-tone, black and white."},
    {"ShowStation", kText, "yes", "no", true, "Show Station Name", "Show the station's name in the middle"},
    {"ShowTitle", kText, "yes", "no", true, "Show Song Title", "Show the song's title in the middle"},
    {"ShowArtist", kText, "yes", "no", true, "Show Artist", "Show the artist (or the show, on talk radio) in the middle"},
    {"StationCase", kText, "caps", "normal", false, "Station Name in Caps", "On: STATION NAME. Off: Station Name."},
    {"TitleCase", kText, "caps", "normal", false, "Song Title in Caps", "On: SONG TITLE. Off: Song Title."},
    {"ArtistCase", kText, "caps", "normal", true, "Artist in Caps", "On: ARTIST. Off: Artist."},
    {"ArtistFirst", kText, "yes", "no", true, "Artist Above Title", "On: artist, then title, as in GTA V. Off: title first."},
    {"PadCombo", kWheel, "yes", "no", true, "Controller", "Hold D-pad Left (or the button chosen under Controller Button) to open the wheel"},
    {"Filter", kFxPage, "yes", "no", true, "Screen Filter", "The look of the game's Focus mode while the wheel is open"},
    {"OnFoot", kWheel, "yes", "no", true, "Use on Foot", "Open the wheel on foot while you listen to the radio on headphones"},
    {"OnDemand", kWheel, "yes", "no", true, "On Demand", "The podcast page: scroll down, or click the right stick, while the wheel is open"},
    {"ShowControls", kControls, "yes", "no", true, "Show Controls", "The keys and buttons listed on screen while the wheel is open, and on the podcast page"},
    {"QuickTap", kWheel, "yes", "no", false, "Quick Tap: Last Station", "Tap the wheel key to go back to the station before this one"},
    {"RememberPodcasts", kWheel, "yes", "no", true, "Remember Podcasts", "Keep your place in each episode after the game is closed"},
    {"ShowStars", kLogos, "yes", "no", false, "Show Stars", "A star on your favorite stations"},
    {"EditStations", kWheel, "yes", "no", true, "Edit on the Wheel", "Left click: favorite. Hold right click and move: reorder. Controller: Y and X"},
    {"OpenFavorites", kWheel, "yes", "no", false, "Open on Favorites", "Show your favorites first. Scroll down for all stations"},
    {"ShowSeekBar", kSeek, "yes", "no", true, "Show Seek Bars", "The bar with the time into the song and its length, under the song and on the podcast page"},
    {"SeekBarScale", kSeek, "yes", "no", false, "Scale with Text Size", "On: the seek bars grow and shrink with Text Size too. Off: only Seek Bar Size counts."},
    {"Blur", kFxPage, "yes", "no", true, "Blur the Game", "Blurs the game behind the wheel, as the game's own radio menu does"},
    {"MenuSounds", kFxPage, "yes", "no", true, "Menu Sounds", "The sounds of the game's own radio menu while the wheel is open"},
    {"WheelBackground", kBackPage, "yes", "no", false, "Show Background", "A see-through shape behind the wheel, so the logos and text read on any scene"},
    {"ColorPrompts", kControls, "yes", "no", false, "Colored Button Prompts", "The controller's face buttons in their own colors. Off: black and white, in the text's color"},
    {"CoverWhiteOnBlack", kLogos, "yes", "no", false, "White on Black Covers", "Spotify's album covers with Color Logos off. On: light parts black, dark parts white. Off: the other way around."},
    {"MuffleWorld", kFxPage, "yes", "no", true, "Muffle the World", "Muffles the sounds around you while the wheel is open, as the game's own radio menu does. Only with Game Speed below 100"},
    {"VehicleControls", kWheel, "yes", "no", true, "Vehicle Controls", "The page after On Demand: engine, lights, windows, roof, hood and trunk of the vehicle you are in"},
};

// What a preset (a saved one: mods\RadioWheel\looks\<name>.ini, section [Look]) holds: how the wheel looks, not how it works.
inline bool lookSwitch(int i) { return ((kSwitch[i].page != kWheel && kSwitch[i].page != kControls) || i == kFilter) && i != kSounds && i != kMuffle; }
inline bool lookNumber(int i) { return i != kGameSpeed && i != kSkip && i != kControlsSize; }  // Blur Strength is part of a look
// ControlsAlign in the ini: where the lines of controls go. Left and right: that bottom corner of the screen;
// center: under the wheel.
const char* const kAligns[] = {"Left", "Center", "Right"};
// PadStyle in the ini: the prompts in the controls. keyboard: keys and mouse buttons also while a controller is used.
const char* const kPadStyles[] = {"Auto", "Xbox", "PlayStation", "Mouse and Keyboard"};
const char* const kPadStyleIni[] = {"auto", "xbox", "playstation", "keyboard"};
const int kPadStyleCount = 4;
inline int padStyleIndex(const std::string& v) {
    for (int i = 0; i < kPadStyleCount; ++i)
        if (_stricmp(kPadStyleIni[i], v.c_str()) == 0) return i;
    return _stricmp(v.c_str(), "ps") == 0 ? 2 : 0;
}
// The other look settings, with their defaults. Every colour: station (the selected station's own colour: the main
// colour of its logo, or the one [RingColors] gives it), a name or RRGGBB.
// TextEffect: one of kEffects. TextEffectColor also: auto (black, or white around dark text).
// SeekBarEffect: one of kEffects, around the seek bars. SeekBarShape: one of kShapes.
// WheelShape: one of kWheelShapes, the line the stations sit on.
const char* const kLookText[] = {"RingColor", "TextColor", "SeekBarColor", "Font", "TextEffect", "TextEffectColor", "SeekBarEffect", "SeekBarShape",
                                 "WheelShape", "WheelBackgroundColor", "WheelBorderColor"};
const char* const kLookTextDef[] = {"station", "white", "station", "game", "outline+shadow", "black", "outline+shadow", "round", "circle", "station",
                                    "white"};
const int kLookTexts = 11;
// The line the stations sit on.
const char* const kWheelShapes[] = {"circle", "rounded", "square"};
const char* const kWheelShapeNames[] = {"Circle", "Rounded Square", "Square"};
const char* const kWheelShapeAbout[] = {"A circle", "A square with rounded corners", "A square with sharp corners"};
const int kWheelShapeCount = 3;
inline int wheelShapeIndex(const std::string& v) {
    for (int i = 0; i < kWheelShapeCount; ++i)
        if (_stricmp(kWheelShapes[i], v.c_str()) == 0) return i;
    return 0;
}
// A colour setting's word for the station's own colour. logo: RingColor's word for it up to 0.11.2.
const char kStationLabel[] = "Same as Station";
inline bool stationWord(const std::string& v) { return _stricmp(v.c_str(), "station") == 0 || _stricmp(v.c_str(), "logo") == 0; }
// The seek bars' ends: square, slightly rounded corners, or fully round.
const char* const kShapes[] = {"rectangle", "rounded", "round"};
const char* const kShapeNames[] = {"Rectangle", "Rounded Corners", "Round"};
const int kShapeCount = 3;
inline int shapeIndex(const std::string& v) {
    for (int i = 0; i < kShapeCount; ++i)
        if (_stricmp(kShapes[i], v.c_str()) == 0) return i;
    return 0;
}
// What goes around the text. The bits are gametext.h's: 1 an outline, 2 a drop shadow, 4 a glow.
const char* const kEffects[] = {"none", "outline", "shadow", "glow", "outline+shadow", "outline+glow"};
const char* const kEffectNames[] = {"None", "Outline", "Drop Shadow", "Glow", "Outline and Shadow", "Outline and Glow"};
const int kEffectBits[] = {0, 1, 2, 4, 3, 5};
const int kEffectCount = 6;
inline int effectIndex(const std::string& v) {
    for (int i = 0; i < kEffectCount; ++i)
        if (_stricmp(kEffects[i], v.c_str()) == 0) return i;
    return 1;
}
// TextEffect where there is none yet, from the TextOutline=yes/no that came before it (0.11.2 and earlier).
inline const char* effectFromOutline(const std::string& outline) { return _stricmp(outline.c_str(), "no") == 0 ? "none" : "outline"; }
inline const char* lookTextDef(const char* key) {
    for (int i = 0; i < kLookTexts; ++i)
        if (_stricmp(kLookText[i], key) == 0) return kLookTextDef[i];
    return "";
}

// The presets that come with the wheel: the defaults, then `base`, then `extra`, each a list of Key=Value; the later
// one wins. A file in mods\RadioWheel\looks with the name of one of these is not listed.
struct Preset {
    const char *name, *about, *base, *extra;
};
// After GTA V's radio wheel, as near as these settings get.
const char kGtaVPreset[] =
    "LogoShape=round;LogoColor=bw;UnselectedOpacity=35;SelectedOpacity=100;UnselectedSize=100;SelectedSize=110;"
    "RingThickness=75;RingColor=white;TextColor=white;SeekBarColor=white;Font=game;ShowStation=yes;ShowTitle=yes;"
    "ShowArtist=yes;StationCase=normal;TitleCase=normal;ArtistCase=caps;ArtistFirst=yes;TextEffect=outline;TextEffectColor=auto;TextSize=100;"
    "TextSpacing=100;TextOpacity=100;WheelSize=100;WheelX=50;WheelY=47;BackgroundDim=40;FadeTime=100;Filter=yes;"
    "FilterStrength=100;Blur=no;WheelBackground=no;WheelShape=circle;ShowStars=yes;StationTextSize=100;SeekBarSize=100;"
    "SeekBarLength=100;SeekBarTextSize=100;SeekBarOpacity=75;SeekBarScale=yes;SeekBarShape=rectangle;SeekBarEffect=outline;";
const Preset kPreset[] = {
    {"Default", "The wheel as it comes.", "", ""},
    {"Round Color Logos", "Round logos in color.", "", "LogoShape=round;LogoColor=color;UnselectedOpacity=35;"},
    {"Square Color Logos", "Square logos in color.", "", "LogoShape=square;LogoColor=color;UnselectedOpacity=35;"},
    {"Round Two-Tone Logos", "Round logos in black and white.", "", "LogoShape=round;LogoColor=bw;UnselectedOpacity=35;"},
    {"Square Two-Tone Logos", "Square logos in black and white.", "", "LogoShape=square;LogoColor=bw;UnselectedOpacity=35;"},
    {"GTA V", "After GTA V's radio wheel, with seek bars.", kGtaVPreset, "ShowSeekBar=yes;"},
    {"GTA V, No Seek Bars", "After GTA V's radio wheel, without seek bars.", kGtaVPreset, "ShowSeekBar=no;"},
};
const int kPresets = sizeof kPreset / sizeof *kPreset;
// What a preset sets `key` to; "" when it leaves it at its default.
inline std::string presetValue(const Preset& p, const char* key) {
    const std::string k = std::string(key) + "=";
    for (const char* list : {p.extra, p.base}) {
        const std::string all = std::string(";") + list;
        const size_t at = all.find(";" + k);
        if (at != std::string::npos) return all.substr(at + 1 + k.size(), all.find(';', at + 1) - at - 1 - k.size());
    }
    return "";
}
inline bool isPresetName(const std::string& name) {
    for (const Preset& p : kPreset)
        if (_stricmp(p.name, name.c_str()) == 0) return true;
    return false;
}
// "#2b70c2", "2B70C2", "0x2B70C2" or "27C" as RRGGBB in capitals; "" when it isn't a hex colour code.
inline std::string hexCode(std::string s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
    size_t from = s.find_first_not_of(" \t");
    s = from == std::string::npos ? "" : s.substr(from);
    if (s.rfind("#", 0) == 0) s = s.substr(1);
    else if (s.rfind("0x", 0) == 0 || s.rfind("0X", 0) == 0) s = s.substr(2);
    if (s.size() == 3) s = {s[0], s[0], s[1], s[1], s[2], s[2]};
    if (s.size() != 6 || s.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return "";
    for (char& c : s) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    return s;
}

// ViceHook's own setting, [overlay] in_frame in ViceHook.ini beside ViceHook.dll (ViceHook 0.14.0 and later, read when
// the game starts): 1 draws every mod in the game's own picture instead of in a window over the game. That window is
// what cost frame rate whenever the wheel was open. "" where this ViceHook has no such setting.
inline std::string hookIniPath() {
    HMODULE hook = GetModuleHandleA("ViceHook.dll");
    if (!hook || !GetProcAddress(hook, "presentSeen")) return "";
    char path[MAX_PATH];
    const DWORD n = GetModuleFileNameA(hook, path, MAX_PATH);
    if (!n || n >= MAX_PATH) return "";
    std::string dir = path;
    return dir.substr(0, dir.find_last_of("\\/") + 1) + "ViceHook.ini";
}
// -1: the file doesn't say. 0 or 1: what it says.
inline int hookInFrame(const std::string& ini) {
    char b[16] = "";
    GetPrivateProfileStringA("overlay", "in_frame", "", b, sizeof b, ini.c_str());
    return *b ? (atoi(b) ? 1 : 0) : -1;
}
inline bool hookInFrameSet(const std::string& ini, bool on) {
    return WritePrivateProfileStringA("overlay", "in_frame", on ? "1" : "0", ini.c_str()) != 0;
}
const char kInFrameLabel[] = "Draw in the Game's Frame";
const char kInFrameAbout[] = "On: the wheel and every other ViceHook mod are drawn in the game's own picture, which keeps the frame rate up "
                             "while the wheel is open. Off: in a window over the game. Applies the next time the game starts. "
                             "Turn it off if mods look too dark with HDR.";
