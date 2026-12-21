// The game's own menu sounds, for the wheel.
//
// The game's menus (Scaleform movies) start their sounds through one function of the menus' audio object: it takes a
// sound's name and the name of the set the sound is in, both as hashes, finds the sound and plays it as a menu sound.
// The wheel calls the same function, so the sounds are the game's own, played by the game.
//
// Included by plugin.cpp, after g_base, readable(), logf() and soundprobe.h.
#pragma once

namespace menusound {

const uint32_t kPlayRva = 0x1D28D60;   // (the menus' audio object, name, set, again at once, own volume, volume in dB)
const uint32_t kMenusRva = 0xAB43450;  // the menus' audio object
const float kOwnVolume = -100.0f;      // what the game passes for "the sound's own volume"
// The radio menu's set and its sounds (recorded in game). A menu of the game plays 0xE5B65C75 of its set on opening
// and 0x6D86E990 on closing (the game's code at rva 0x43DE110). Two taps come as the highlight moves: which of the
// two goes with which direction isn't known. The wheel plays the last one as it turns the radio on or off.
const uint32_t kRadioSet = 0xB9BA4C60;
const uint32_t kOpen = 0xE5B65C75;
const uint32_t kClose = 0x6D86E990;
const uint32_t kNext = 0x4C3FE1E7;
const uint32_t kPrevious = 0x4D99BF9C;
const uint32_t kPower = 0xC7627989;
// Switching the game's menu from Radio to On Demand plays the first, switching back the second. The wheel plays them
// going to a later page and to an earlier one.
const uint32_t kPageOn = 0xABA68430;
const uint32_t kPageBack = 0xDCC558BB;

int g_ok = -1;  // -1: not looked at yet

bool ok() {
    if (g_ok >= 0) return g_ok == 1;
    // The recorder's jump may sit on the function's start; then the recorder has already checked its bytes.
    const bool code = probe::g_ui.placed ||
                      (readable(g_base + kPlayRva, sizeof probe::kUiStart) && memcmp(g_base + kPlayRva, probe::kUiStart, sizeof probe::kUiStart) == 0);
    g_ok = g_base && code && readable(g_base + kMenusRva, 0x100);
    if (!g_ok) logf("menu sounds: the game's code isn't what is expected, so the wheel stays silent");
    return g_ok == 1;
}

// Plays the named sound of the named set as a menu sound. Script thread only.
void play(uint32_t name, uint32_t set) {
    if (!name || !set || !ok()) return;
    using Play = void (*)(void*, uint32_t, uint32_t, uint8_t, uint8_t, float);
    reinterpret_cast<Play>(g_base + kPlayRva)(g_base + kMenusRva, name, set, 0, 0, kOwnVolume);
}

}  // namespace menusound
