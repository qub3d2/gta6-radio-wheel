// Whether one of the game's own screens has the controls: its pause menu, a shop's menu (guns, clothes), the front end
// or a message box. The wheel stays closed there: on foot with headphones its button would open it over the menu.
// Read from the game's pause flags and its HUD manager's table of components, as larp's mouselook.rs does, for game
// 1.0.2.1; the caller checks the game's version.
#pragma once
#include <windows.h>

#include <cstdint>

namespace menus {

const uint32_t kFrontEnd = 0x09848C01, kUserPause = 0x0ABBE2E0, kMenuPause = 0x0ABBE2E1;  // rva: a byte each
const uint32_t kHudManager = 0x0999ABD8, kModals = 0x09E24DF8;                             // rva: a pointer each
const uint32_t kStateFn = 0x04DF8430;  // rva: the 6th function of a component that has the usual state
const uint32_t kPauseMenu = 0x01C46AD2, kShopMenu = 0x4CE02008;  // components, by the hash of their names

inline bool ptrOk(uintptr_t p) { return p >= 0x10000 && p < 0x7FFFFFFFFFFFull; }

// 1 shown, 0 not, -1 not found or not of the kind known
inline int shown(unsigned char* base, uint32_t hash) {
    __try {
        const uintptr_t mgr = *reinterpret_cast<uintptr_t*>(base + kHudManager);
        if (!ptrOk(mgr)) return -1;
        const uintptr_t entries = *reinterpret_cast<uintptr_t*>(mgr + 0x20);
        const int count = *reinterpret_cast<uint16_t*>(mgr + 0x28);
        if (count < 1 || count > 4096 || !ptrOk(entries)) return -1;
        for (int lo = 0, hi = count; lo < hi;) {  // sorted by hash
            const int mid = lo + (hi - lo) / 2;
            const uintptr_t e = entries + mid * 16;
            const uint32_t h = *reinterpret_cast<uint32_t*>(e);
            if (h < hash) {
                lo = mid + 1;
            } else if (h > hash) {
                hi = mid;
            } else {
                const uintptr_t comp = *reinterpret_cast<uintptr_t*>(e + 8);
                if (!ptrOk(comp)) return -1;
                const uintptr_t vtbl = *reinterpret_cast<uintptr_t*>(comp);
                if (!ptrOk(vtbl) || *reinterpret_cast<uintptr_t*>(vtbl + 0x28) != reinterpret_cast<uintptr_t>(base) + kStateFn) return -1;
                if (*reinterpret_cast<uint8_t*>(comp + 0x3A) != 2 || *reinterpret_cast<uint16_t*>(comp + 0x38) != 0) return 0;
                const uint32_t vis = *reinterpret_cast<uint32_t*>(comp + 0x34);
                return (vis & 2) != 0 || (vis & 1) == 0;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return -1;
}

// The name of the screen that has the controls, or null in play
inline const char* screen(unsigned char* base) {
    if (!base) return nullptr;
    __try {
        if (base[kFrontEnd]) return "the front end";
        if (base[kUserPause] || base[kMenuPause]) return "the pause menu";
        const uintptr_t modal = *reinterpret_cast<uintptr_t*>(base + kModals);
        if (ptrOk(modal) && *reinterpret_cast<uint32_t*>(modal + 0x14)) return "a message box";
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
    if (shown(base, kPauseMenu) == 1) return "the pause menu";
    if (shown(base, kShopMenu) == 1) return "a shop's menu";
    return nullptr;
}

}  // namespace menus
