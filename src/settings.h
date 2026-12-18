// The look settings in RadioWheel.ini, shared by the wheel (src/plugin.cpp) and its Menyoo page (menyoo/menu.cpp).
#pragma once

enum Page { kLogos, kRing, kText, kWheel, kPages };

// Numbers: percent, unless the text says otherwise.
enum NumberId {
    kUnselectedOpacity, kSelectedOpacity, kUnselectedSize, kSelectedSize, kRingThickness, kTextSize, kTextSpacing,
    kTextOpacity, kWheelSize, kWheelX, kWheelY, kDim, kFadeTime, kGameSpeed, kFilterStrength, kSkip, kNumbers
};
struct Number {
    const char* key;
    Page page;
    const char *label, *about;
    int def, min, max, step;
};
const Number kNumber[kNumbers] = {
    {"UnselectedOpacity", kLogos, "Unselected Opacity", "How solid the other stations' logos are, in percent", 80, 0, 100, 5},
    {"SelectedOpacity", kLogos, "Selected Opacity", "How solid the selected station's logo is, in percent", 100, 0, 100, 5},
    {"UnselectedSize", kLogos, "Unselected Size", "Size of the other stations' logos, in percent", 100, 50, 150, 5},
    {"SelectedSize", kLogos, "Selected Size", "Size of the selected station's logo, in percent", 100, 50, 200, 5},
    {"RingThickness", kRing, "Ring Thickness", "In percent. 0: no ring", 100, 0, 300, 25},
    {"TextSize", kText, "Text Size", "In percent", 100, 50, 200, 5},
    {"TextSpacing", kText, "Line Spacing", "Distance between the lines, in percent", 100, 80, 200, 5},
    {"TextOpacity", kText, "Text Opacity", "In percent", 100, 0, 100, 5},
    {"WheelSize", kWheel, "Wheel Size", "Size of the whole wheel without its text, in percent", 100, 60, 115, 5},
    {"WheelX", kWheel, "Left / Right", "Where the middle is, in percent of the screen. 50: centered", 50, 25, 75, 1},
    {"WheelY", kWheel, "Up / Down", "Where the middle is, in percent of the screen. Higher is lower down", 46, 30, 70, 1},
    {"BackgroundDim", kWheel, "Background Darkness", "How much the game darkens behind the wheel, in percent", 35, 0, 90, 5},
    {"FadeTime", kWheel, "Fade In Time", "In milliseconds. 0: the wheel appears at once", 0, 0, 500, 50},
    {"GameSpeed", kWheel, "Game Speed", "Slow motion while the wheel is open, in percent. 100: off", 100, 10, 100, 10},
    {"FilterStrength", kWheel, "Filter Strength", "How strong the screen filter is, in percent", 100, 10, 100, 10},
    {"SkipLength", kWheel, "Podcast Skip", "How far one skip goes back or forward, in seconds", 15, 5, 60, 5},
};

// Choices of two words, the first one the default.
enum SwitchId {
    kRound, kColor, kShowStation, kShowTitle, kShowArtist, kStationCaps, kTitleCaps, kArtistCaps, kArtistFirst,
    kTextOutline, kPadCombo, kFilter, kOnFoot, kOnDemand, kHints, kQuickTap, kRemember, kStars, kEdit, kOpenFavorites,
    kSeekBar, kSwitches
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
    {"LogoColor", kLogos, "color", "bw", true, "Color Logos", "On: logos in color. Off: black and white."},
    {"ShowStation", kText, "yes", "no", true, "Show Station Name", "Show the station's name in the middle"},
    {"ShowTitle", kText, "yes", "no", true, "Show Song Title", "Show the song's title in the middle"},
    {"ShowArtist", kText, "yes", "no", true, "Show Artist", "Show the artist (or the show, on talk radio) in the middle"},
    {"StationCase", kText, "caps", "normal", true, "Station Name in Caps", "On: STATION NAME. Off: Station Name."},
    {"TitleCase", kText, "caps", "normal", true, "Song Title in Caps", "On: SONG TITLE. Off: Song Title."},
    {"ArtistCase", kText, "caps", "normal", true, "Artist in Caps", "On: ARTIST. Off: Artist."},
    {"ArtistFirst", kText, "yes", "no", false, "Artist Above Title", "On: artist, then title, as in GTA V. Off: title first."},
    {"TextOutline", kText, "yes", "no", true, "Text Outline", "The black outline around the text"},
    {"PadCombo", kWheel, "yes", "no", true, "Controller Combo", "Hold LB, then D-pad Left (or the buttons chosen under Controller Combo) to open the wheel"},
    {"Filter", kWheel, "yes", "no", true, "Screen Filter", "The look of the game's Focus mode while the wheel is open"},
    {"OnFoot", kWheel, "yes", "no", true, "Use on Foot", "Open the wheel on foot while you listen to the radio on headphones"},
    {"OnDemand", kWheel, "yes", "no", true, "On Demand", "The podcast page: scroll down, or click the right stick, while the wheel is open"},
    {"ShowControls", kWheel, "yes", "no", true, "Show Controls", "The buttons listed under the wheel, and on the podcast page"},
    {"QuickTap", kWheel, "yes", "no", true, "Quick Tap: Last Station", "Tap the wheel key to go back to the station before this one"},
    {"RememberPodcasts", kWheel, "yes", "no", true, "Remember Podcasts", "Keep your place in each episode after the game is closed"},
    {"ShowStars", kLogos, "yes", "no", true, "Show Stars", "A star on your favorite stations"},
    {"EditStations", kWheel, "yes", "no", true, "Edit on the Wheel", "Left click: favorite. Hold right click and move: reorder. Controller: Y and X"},
    {"OpenFavorites", kWheel, "yes", "no", false, "Open on Favorites", "Show your favorites first. Scroll down for all stations"},
    {"ShowSeekBar", kText, "yes", "no", true, "Show Song Progress", "A bar with the time into the song and its length, under the song"},
};

// What a saved look (mods\RadioWheel\looks\<name>.ini, section [Look]) holds: how the wheel looks, not how it works.
inline bool lookSwitch(int i) { return kSwitch[i].page != kWheel || i == kFilter; }
inline bool lookNumber(int i) { return i != kGameSpeed && i != kSkip; }
// ControlsAlign in the ini: where the lines of controls go. Left and right: that bottom corner of the screen;
// center: under the wheel.
const char* const kAligns[] = {"Left", "Center", "Right"};
const char* const kPadStyles[] = {"Auto", "Xbox", "PlayStation"};
const char* const kLookText[] = {"RingColor", "TextColor", "Font"};  // the other look settings, with their defaults:
const char* const kLookTextDef[] = {"blue", "white", "game"};

// After GTA V's radio wheel, as near as these settings get. Anything left out keeps its default.
const char* const kGtaVLook[][2] = {
    {"LogoShape", "round"},   {"LogoColor", "color"},     {"UnselectedOpacity", "75"}, {"SelectedOpacity", "100"},
    {"UnselectedSize", "100"}, {"SelectedSize", "110"},    {"RingThickness", "75"},     {"RingColor", "white"},
    {"TextColor", "white"},   {"Font", "game"},           {"ShowStation", "yes"},      {"ShowTitle", "yes"},
    {"ShowArtist", "yes"},    {"StationCase", "normal"},  {"TitleCase", "normal"},     {"ArtistCase", "normal"},
    {"ArtistFirst", "yes"},   {"TextOutline", "yes"},     {"TextSize", "100"},         {"TextSpacing", "100"},
    {"TextOpacity", "100"},   {"WheelSize", "100"},       {"WheelX", "50"},            {"WheelY", "50"},
    {"BackgroundDim", "40"},  {"FadeTime", "100"},        {"Filter", "yes"},           {"FilterStrength", "100"},
};
