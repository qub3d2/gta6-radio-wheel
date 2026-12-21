// A recorder for finding out which of the game's sounds its own radio menu plays. Off unless RadioWheel.ini has
// SoundProbe=yes when the plugin loads; nothing here runs otherwise.
//
// Every sound the game starts goes through one function, at rva 0x14A55D0: (the sound's data, a handle to fill, the
// owner, ...). The probe puts a jump at its start to a few instructions of its own, which note the sound's data and
// the caller in a ring and go on with the function. Those instructions and the ring are in memory of their own that is
// never freed, so no thread of the game ever runs code of this plugin, and a reload can take the plugin away at any
// time. The script thread reads the ring and writes what is new to RadioWheel.log.
//
// Included by plugin.cpp, after g_base, readable(), iniGet() and logf().
#pragma once

namespace probe {

const uint32_t kPlayRva = 0x14A55D0;
// The function's first 19 bytes: eight pushes, sub rsp 0x28, mov rsi rcx. None of them depends on where it runs.
const unsigned char kPlayStart[19] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCE};
const int kRing = 256;

struct Entry {
    uint64_t sound;   // the sound's data
    uint64_t caller;  // where the call returns to
};
struct Block {
    volatile LONG count;  // entries written so far; the ring's index is count mod kRing
    LONG pad;
    Entry ring[kRing];
    unsigned char code[96];
};

Block* g_block = nullptr;  // never freed
bool g_placed = false;         // the jump is in place
LONG g_read = 0;

bool write(unsigned char* at, const unsigned char* bytes, size_t n) {
    DWORD old = 0;
    if (!VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(at, bytes, n);
    VirtualProtect(at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, n);
    return true;
}

void start() {
    if (g_placed || !g_base) return;
    unsigned char* fn = g_base + kPlayRva;
    if (!readable(fn, sizeof kPlayStart) || memcmp(fn, kPlayStart, sizeof kPlayStart) != 0) {
        logf("sound probe: the game's code isn't what is expected here, so nothing is recorded");
        return;
    }
    if (!g_block) g_block = static_cast<Block*>(VirtualAlloc(nullptr, sizeof(Block), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!g_block) return;
    g_block->count = 0;
    g_read = 0;
    unsigned char* c = g_block->code;
    size_t n = 0;
    auto put = [&](std::initializer_list<unsigned char> b) {
        for (unsigned char x : b) c[n++] = x;
    };
    auto rel = [&](const void* target) {  // a 4-byte distance from the end of these 4 bytes
        const int32_t d = static_cast<int32_t>(static_cast<const unsigned char*>(target) - (c + n + 4));
        memcpy(c + n, &d, 4);
        n += 4;
    };
    put({0xB8, 0x01, 0x00, 0x00, 0x00});        // mov eax, 1
    put({0xF0, 0x0F, 0xC1, 0x05});              // lock xadd [count], eax
    rel(const_cast<LONG*>(&g_block->count));
    put({0x25, 0xFF, 0x00, 0x00, 0x00});        // and eax, 255
    put({0x48, 0xC1, 0xE0, 0x04});              // shl rax, 4
    put({0x4C, 0x8D, 0x15});                    // lea r10, [ring]
    rel(g_block->ring);
    put({0x49, 0x89, 0x0C, 0x02});              // mov [r10 + rax], rcx
    put({0x4C, 0x8B, 0x1C, 0x24});              // mov r11, [rsp]
    put({0x4D, 0x89, 0x5C, 0x02, 0x08});        // mov [r10 + rax + 8], r11
    memcpy(c + n, kPlayStart, sizeof kPlayStart);  // the function's own start
    n += sizeof kPlayStart;
    put({0xFF, 0x25, 0x00, 0x00, 0x00, 0x00});  // jmp to the rest of the function
    const uint64_t back = reinterpret_cast<uint64_t>(fn + sizeof kPlayStart);
    memcpy(c + n, &back, 8);
    n += 8;
    FlushInstructionCache(GetCurrentProcess(), c, n);

    unsigned char jump[sizeof kPlayStart] = {0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};  // jmp [next 8 bytes], then filler
    const uint64_t to = reinterpret_cast<uint64_t>(c);
    memcpy(jump + 6, &to, 8);
    memset(jump + 14, 0x90, sizeof jump - 14);
    g_placed = write(fn, jump, sizeof jump);
    logf(g_placed ? "sound probe: recording the sounds the game starts (SoundProbe=yes). Use the game's own radio menu, then send RadioWheel.log"
              : "sound probe: couldn't be put in place");
}

// Takes the jump out again. Called before the plugin is unloaded.
void stop() {
    if (!g_placed) return;
    unsigned char* fn = g_base + kPlayRva;
    if (write(fn, kPlayStart, sizeof kPlayStart)) g_placed = false;
}

// Called each frame on the script thread: logs what was recorded since the last call.
void frame(bool wheelOpen) {
    if (!g_placed) return;
    const LONG count = g_block->count;
    if (count - g_read > kRing) g_read = count - kRing;
    struct Seen {
        uint64_t sound, caller;
        int times;
    };
    static std::vector<Seen> seen;
    for (; g_read != count; ++g_read) {
        const Entry e = g_block->ring[g_read & (kRing - 1)];
        Seen* s = nullptr;
        for (Seen& x : seen)
            if (x.sound == e.sound && x.caller == e.caller) s = &x;
        if (!s) {
            seen.push_back({e.sound, e.caller, 0});
            s = &seen.back();
        }
        if (++s->times > 6) continue;  // a sound that repeats (footsteps, engines) is logged six times, no more
        char bytes[2 * 32 + 1] = "";
        const unsigned char* p = reinterpret_cast<const unsigned char*>(e.sound);
        if (p && readable(p, 32))
            for (int i = 0; i < 32; ++i) sprintf_s(bytes + 2 * i, 3, "%02X", p[i]);
        logf("sound probe: sound %p caller rva %llX%s data %s", static_cast<const void*>(p),
             static_cast<unsigned long long>(e.caller - reinterpret_cast<uint64_t>(g_base)), wheelOpen ? " (wheel open)" : "", bytes);
    }
}

}  // namespace probe
