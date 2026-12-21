// A recorder for finding which of the game's controls a button drives: logs every control that goes down or up, with
// the controller's buttons at that moment. ControlProbe=yes when the plugin loads; nothing here runs otherwise.
#pragma once

namespace controlprobe {
// The game's table of control names (joaat of "input_..."), 1.0.2.1: INPUT_JUMP is the check.
const uint32_t kTableRva = 0x6191240, kCount = 858, kJumpAt = (0x6191304 - 0x6191240) / 4, kJump = 0xD9D0E1C0;
inline bool g_on = false;
inline const uint32_t* g_table = nullptr;
inline unsigned char g_down[kCount] = {};
inline int g_lines = 0;

inline void start(unsigned char* base) {
    const uint32_t* t = reinterpret_cast<const uint32_t*>(base + kTableRva);
    if (!readable(t, kCount * 4) || t[kJumpAt] != kJump) return logf("control probe: this isn't the control table of 1.0.2.1; off");
    g_table = t;
    g_on = true;
    logf("control probe: recording the game's controls (ControlProbe=yes)");
}

inline void tick(WORD buttons) {
    if (!g_on || g_lines > 4000) return;
    static WORD last = 0;
    if (buttons != last) logf("control probe: pad %04X", buttons), ++g_lines;
    last = buttons;
    for (uint32_t i = 0; i < kCount; ++i) {
        const unsigned char now = PAD::IS_CONTROL_PRESSED(0, g_table[i]) ? 1 : 0;
        if (now != g_down[i]) logf("control probe: %08X #%u %s (pad %04X)", g_table[i], i, now ? "down" : "up", buttons), ++g_lines;
        g_down[i] = now;
    }
}
}  // namespace controlprobe
