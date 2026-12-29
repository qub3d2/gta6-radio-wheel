// The controller as the game itself has it: whatever the player plays with works, an Xbox, PlayStation, Nintendo, Steam
// or 8BitDo pad, on a cable, Bluetooth or a dongle, because the layer has already read it and handed it to the game.
// The game keeps four pads (rage's ioPad), of 0x4B0 bytes each, and fills them once a frame from the layer's readings
// (rva 0x7A4150). For game 1.0.2.1; every pad's vtable pointer is checked, so another build just has none here.
// Layers also turn keys into pad buttons (Q is D-pad Left, say). A button that goes down while a key does isn't the
// controller's, unless one of the direct readers sees it too.
#pragma once
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdlib>

#include <main.h>

namespace gamepad {

const uint32_t kPads = 0x9AB1CE0, kPadSize = 0x4B0, kVtable = 0x65F1CC0;
const uint32_t kValues = 0x48, kConnected = 0x45C, kLeftStick = 0x498, kRightStick = 0x4A0, kButtons = 0x4A8;

inline std::atomic<ULONGLONG> g_keyAt{0}, g_mouseAt{0};  // the last key or mouse button, the last mouse move; by the hooks
inline void (*g_log)(const char*, ...) = nullptr;

inline WORD buttonsOf(uint32_t b) {
    static const WORD kMap[16] = {0,      0,      0x0100, 0x0200, 0x8000, 0x2000, 0x1000, 0x4000,   // LT RT LB RB Y B A X
                                  0x0020, 0x0040, 0x0080, 0x0010, 0x0001, 0x0008, 0x0002, 0x0004};  // View L3 R3 Menu, d-pad
    WORD w = 0;
    for (int i = 0; i < 16; ++i)
        if (b >> i & 1) w |= kMap[i];
    return w;
}

// All connected pads as one; false when the game has none
inline bool read(unsigned char* base, VhPad* out) {
    VhPad p{};
    bool any = false;
    __try {
        for (int i = 0; i < 4; ++i) {
            const unsigned char* o = base + kPads + i * kPadSize;
            if (*reinterpret_cast<unsigned char* const*>(o) != base + kVtable || o[kConnected] != 1) continue;
            any = true;
            p.buttons |= buttonsOf(*reinterpret_cast<const uint32_t*>(o + kButtons));
            const auto trigger = [&](int at) {
                const float v = *reinterpret_cast<const float*>(o + kValues + at * 4);
                return static_cast<BYTE>(v > 0 ? (v < 1 ? v * 255 : 255) : 0);
            };
            if (trigger(0) > p.leftTrigger) p.leftTrigger = trigger(0);
            if (trigger(1) > p.rightTrigger) p.rightTrigger = trigger(1);
            const auto stick = [&](uint32_t at, SHORT* x, SHORT* y) {  // the game's y points down
                const float* v = reinterpret_cast<const float*>(o + at);
                const auto axis = [](float a) { return static_cast<SHORT>((a > 1 ? 1 : a > -1 ? a : -1) * 32767); };
                const int nx = axis(v[0]), ny = axis(-v[1]);
                if (nx * nx + ny * ny > *x * *x + *y * *y) *x = static_cast<SHORT>(nx), *y = static_cast<SHORT>(ny);
            };
            stick(kLeftStick, &p.thumbLX, &p.thumbLY);
            stick(kRightStick, &p.thumbRX, &p.thumbRY);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (any) *out = p;
    return any;
}

inline bool keyDown() {
    if (GetTickCount64() - g_keyAt.load() < 200) return true;
    for (int vk = 1; vk < 0xFF; ++vk) {
        if (vk >= 0xC3 && vk <= 0xDA) continue;  // Windows' own names for a gamepad's buttons
        if (GetAsyncKeyState(vk) & 0x8000) return true;
    }
    return false;
}

inline WORD g_was = 0, g_keys = 0;  // the game's buttons at the last tick, and those of them a key holds
inline bool g_works = false;        // a press of the controller's has come through the game: it counts alone from then on

// `pad` holds what the direct readers saw; it leaves as the controller's state
inline void merge(unsigned char* base, VhPad* pad) {
    VhPad game;
    if (!read(base, &game)) {
        g_was = g_keys = 0;
        g_works = false;
        return;
    }
    const WORD fresh = game.buttons & ~g_was;
    if (fresh & ~pad->buttons && keyDown()) g_keys |= fresh & ~pad->buttons;
    g_keys &= game.buttons & ~pad->buttons;
    g_was = game.buttons;
    const WORD mine = game.buttons & ~g_keys;
    if (fresh & mine && !g_works) {
        g_works = true;
        if (g_log) g_log("controller: read from the game (first press %04X, seen directly %04X)", fresh & mine, pad->buttons);
    }
    pad->buttons = g_works ? mine : pad->buttons | mine;
    // the mouse and WASD move the sticks as well
    const ULONGLONG now = GetTickCount64();
    if (now - g_mouseAt.load() < 300 || now - g_keyAt.load() < 300) return;
    const auto further = [](SHORT& x, SHORT& y, SHORT gx, SHORT gy) {
        if (static_cast<int>(gx) * gx + static_cast<int>(gy) * gy > static_cast<int>(x) * x + static_cast<int>(y) * y) x = gx, y = gy;
    };
    further(pad->thumbLX, pad->thumbLY, game.thumbLX, game.thumbLY);
    further(pad->thumbRX, pad->thumbRY, game.thumbRX, game.thumbRY);
    if (game.leftTrigger > pad->leftTrigger) pad->leftTrigger = game.leftTrigger;
    if (game.rightTrigger > pad->rightTrigger) pad->rightTrigger = game.rightTrigger;
}

}  // namespace gamepad
