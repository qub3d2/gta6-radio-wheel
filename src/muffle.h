// The sound of the world while the wheel is open, as under the game's own radio menu.
//
// While time runs slower than normal, the game's sound is in one of its slow-motion modes: SLOWMO_GENERAL, SLOWMO_WEAPON
// and so on, 15 in all. Each frame the game picks the mode of its own radio menu (number 10) while that menu is up. The
// wheel asks for the same mode with the two functions behind the natives ACTIVATE_ and DEACTIVATE_AUDIO_SLOWMO_MODE; the
// natives themselves do nothing outside one of the game's own scripts. A mode only starts while time is slowed, so
// this does nothing at a GameSpeed of 100. The wheel doesn't slow time just for the sound: slow motion is known to leave
// some games wrong until a restart, so it stays the player's choice.
//
// Included by plugin.cpp, after g_base, readable() and logf().
#pragma once

namespace muffle {

const uint32_t kStartRva = 0x1176970;  // (mode's name as a hash, 1: keep it until it is stopped)
const uint32_t kStopRva = 0x2440E90;   // (mode's name as a hash)
const uint32_t kModeRva = 0x759A1B8;   // the mode the sound is in, 0: none
const uint32_t kSlowRva = 0x9E2FF10;   // a byte: 1 while time is slowed
const uint32_t kRadioMenu = 0xD939CA30;
const int kRadioMenuMode = 10;
const unsigned char kStartCode[17] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x85, 0xC9, 0x74, 0x58, 0x89, 0xCE, 0x31, 0xC9, 0x89, 0xD3};
const unsigned char kStopCode[13] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x85, 0xC9, 0x74, 0x40, 0x89, 0xCE, 0x31, 0xC9};

int g_ok = -1;  // -1: not looked at yet
bool g_on = false;
bool g_told = false;
ULONGLONG g_since = 0;

bool ok() {
    if (g_ok >= 0) return g_ok == 1;
    const auto is = [](uint32_t rva, const unsigned char* code, size_t n) { return readable(g_base + rva, n) && memcmp(g_base + rva, code, n) == 0; };
    g_ok = g_base && is(kStartRva, kStartCode, sizeof kStartCode) && is(kStopRva, kStopCode, sizeof kStopCode) &&
           readable(g_base + kModeRva, 4) && readable(g_base + kSlowRva, 1);
    if (!g_ok) logf("muffle: the game's code isn't what is expected, so the world keeps its normal sound");
    return g_ok == 1;
}

int mode() { return *reinterpret_cast<volatile int*>(g_base + kModeRva); }
bool slowed() { return *reinterpret_cast<volatile uint8_t*>(g_base + kSlowRva) == 1; }

// Called each frame, on the script thread.
void frame(bool want) {
    if (!want && !g_on) return;
    if (!ok()) return;
    if (!want) {
        reinterpret_cast<void (*)(uint32_t)>(g_base + kStopRva)(kRadioMenu);
        g_on = false;
        return;
    }
    if (!g_on) g_since = GetTickCount64();
    g_on = true;
    // Time slows a frame or two after the wheel asks for it, and the mode can't start before.
    if (slowed() && mode() < kRadioMenuMode) reinterpret_cast<void (*)(uint32_t, uint8_t)>(g_base + kStartRva)(kRadioMenu, 1);
    if (!g_told && slowed() && GetTickCount64() - g_since > 500) {
        g_told = true;
        logf("muffle: %s (time slowed %d, sound mode %d)", mode() == kRadioMenuMode ? "on" : "did not start", slowed(), mode());
    }
}

}  // namespace muffle
