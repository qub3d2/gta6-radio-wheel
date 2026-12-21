// Keeps one of the pad's buttons or sticks from the game without ViceHook's blockGamePad, by switching off what the
// game has mapped to it. The game keeps a table from each input source (D-pad Left is 0x3003, the right stick 0x3012
// and 0x3013) to the mappings that feed its controls; a mapping with its "active" byte at 0 is skipped, and that byte
// is all the game's own routine writes to switch one off (rva 0x1d6990). Switched off here while held, and back on
// after. DISABLE_CONTROL_ACTION doesn't do it (the radio menu still comes up), nor does ViceHook's blockGameInput
// where the layer reads a PlayStation pad itself.
// Layout as in larp's native_actions.rs, for game 1.0.2.1; the caller checks the game's version.
#pragma once
#include <windows.h>

#include <cstdint>

namespace srcblock {

const uint32_t kTable = 0x0AB77E80;  // rva: u32 groups, u64 pointer to them at +8
const uint32_t kGroup = 0x790, kRecord = 0x78, kActive = 0x41;
const uint32_t kPadLeft = 0x3003, kRightX = 0x3012, kRightY = 0x3013;
const int kMost = 96;  // mappings of one source: 16 or so in play

struct Hold {
    unsigned char* off[kMost];  // those switched off here
    int n = 0;
};

// The mappings of a source. Guarded: the game changes the table on its own thread.
inline int mappingsOf(unsigned char* base, uint32_t source, unsigned char** out, int cap) {
    int n = 0;
    __try {
        const uint32_t groups = *reinterpret_cast<uint32_t*>(base + kTable) & 0x0FFFFFFF;
        unsigned char* g = *reinterpret_cast<unsigned char**>(base + kTable + 8);
        if (!groups || groups >= 4096 || reinterpret_cast<uintptr_t>(g) < 0x10000) return 0;
        for (uint32_t i = 0; i < groups; ++i) {
            unsigned char* blk = g + i * kGroup;
            for (int j = 0; j < 16; ++j) {
                if (blk[j] >= 0x80) continue;  // an empty place
                unsigned char* rec = blk + 0x10 + j * kRecord;
                if (*reinterpret_cast<uint32_t*>(rec) != source) continue;
                static const int lists[2][2] = {{0x0C, 0x10}, {0x1C, 0x20}};
                for (auto& l : lists) {
                    const uint32_t count = *reinterpret_cast<uint32_t*>(rec + l[0]);
                    unsigned char** p = *reinterpret_cast<unsigned char***>(rec + l[1]);
                    if (!count || count > 256 || reinterpret_cast<uintptr_t>(p) < 0x10000) continue;
                    for (uint32_t q = 0; q < count && n < cap; ++q)
                        if (reinterpret_cast<uintptr_t>(p[q]) >= 0x10000) out[n++] = p[q];
                }
                return n;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
    return n;
}

// Every tick while the source is the wheel's: a mapping the game has switched on since goes off as well
inline void hold(Hold& h, unsigned char* base, uint32_t source) {
    unsigned char* m[kMost];
    const int n = mappingsOf(base, source, m, kMost);
    __try {
        for (int i = 0; i < n; ++i) {
            if (m[i][kActive] != 1 || h.n >= kMost) continue;
            m[i][kActive] = 0;
            h.off[h.n++] = m[i];
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// Back on, those that are still the source's
inline void release(Hold& h, unsigned char* base, uint32_t source) {
    if (!h.n) return;
    unsigned char* m[kMost];
    const int n = mappingsOf(base, source, m, kMost);
    __try {
        for (int i = 0; i < h.n; ++i)
            for (int k = 0; k < n; ++k)
                if (m[k] == h.off[i] && m[k][kActive] == 0) m[k][kActive] = 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    h.n = 0;
}

inline Hold g_left, g_stickX, g_stickY;

// The pad's buttons (XInput's bits) and their sources, as the game's own mappings show them: the controls on each
// answer to that button (larp's native_actions.rs has the same numbers). D-pad Left is g_left's.
struct Button {
    WORD pad;
    uint32_t source;
};
const Button kButtons[] = {{0x8000, 0x3004}, {0x2000, 0x3005}, {0x1000, 0x3006}, {0x4000, 0x3007},   // Y, B, A, X
                           {0x0100, 0x3008}, {0x0040, 0x300A}, {0x0200, 0x300B}, {0x0080, 0x300D},   // LB, LS, RB, RS
                           {0x0010, 0x300F}};                                                        // Start
inline Hold g_button[16];

// On unload: nothing stays switched off
inline void releaseAll(unsigned char* base) {
    if (!base) return;
    release(g_left, base, kPadLeft);
    release(g_stickX, base, kRightX);
    release(g_stickY, base, kRightY);
    for (auto& b : kButtons) release(g_button[b.source - 0x3000], base, b.source);
}

}  // namespace srcblock
