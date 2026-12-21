// A recorder for finding out which of the game's sounds its own radio menu plays. Off unless RadioWheel.ini has
// SoundProbe=yes when the plugin loads; nothing here runs otherwise.
//
// Every sound the game starts goes through one function, and most get there through a second that takes the hash of
// the sound's name. The probe puts a jump at the start of each to a few instructions of its own, which note the
// arguments and the caller in a ring and go on with the function. Those instructions and the ring are in memory of
// their own that is never freed, so no thread of the game ever runs code of this plugin, and a reload can take the
// plugin away at any time. The script thread reads the ring and writes what is new to RadioWheel.log.
//
// Included by plugin.cpp, after g_base, readable(), iniGet() and logf().
#pragma once

namespace probe {

// Every sound: (the sound's data, a handle to fill, the owner, ...). Its first 19 bytes: eight pushes, sub rsp 0x28,
// mov rsi rcx. None of them depends on where it runs.
const uint32_t kPlayRva = 0x14A55D0;
const unsigned char kPlayStart[19] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCE};
// A sound by the hash of its name: (hash, a handle to fill or null, the owner, an int). It looks the sound up and calls
// the function above. Its first 15 bytes: five pushes, sub rsp 0x40, lea r14 [rsp + 0x3c].
const uint32_t kNameRva = 0x14A5530;
const unsigned char kNameStart[15] = {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x4C, 0x8D, 0x74, 0x24, 0x3C};
const int kRing = 256;
const size_t kJump = 14;  // jmp [next 8 bytes]

struct Entry {
    uint64_t arg[4];  // rcx, rdx, r8, r9 as the function was called
    uint64_t caller;  // where the call returns to
    uint64_t pad[3];
};
struct Block {
    volatile LONG count;  // entries written so far; the ring's index is count mod kRing
    LONG pad;
    Entry ring[kRing];
    unsigned char code[128];
};
struct Hook {
    uint32_t rva;
    const unsigned char* start;  // the function's own first bytes, which the jump replaces
    size_t len;
    Block* block;  // never freed
    bool placed;   // the jump is in place
    LONG read;
};
Hook g_play{kPlayRva, kPlayStart, sizeof kPlayStart, nullptr, false, 0};
Hook g_name{kNameRva, kNameStart, sizeof kNameStart, nullptr, false, 0};

bool write(unsigned char* at, const unsigned char* bytes, size_t n) {
    DWORD old = 0;
    if (!VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(at, bytes, n);
    VirtualProtect(at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, n);
    return true;
}

bool place(Hook& h) {
    if (h.placed) return true;
    unsigned char* fn = g_base + h.rva;
    if (h.len < kJump || h.len > 32 || !readable(fn, h.len) || memcmp(fn, h.start, h.len) != 0) return false;
    if (!h.block) h.block = static_cast<Block*>(VirtualAlloc(nullptr, sizeof(Block), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!h.block) return false;
    h.block->count = 0;
    h.read = 0;
    unsigned char* c = h.block->code;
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
    rel(const_cast<LONG*>(&h.block->count));
    put({0x25, 0xFF, 0x00, 0x00, 0x00});        // and eax, 255
    put({0x48, 0xC1, 0xE0, 0x06});              // shl rax, 6
    put({0x4C, 0x8D, 0x15});                    // lea r10, [ring]
    rel(h.block->ring);
    put({0x49, 0x01, 0xC2});                    // add r10, rax
    put({0x49, 0x89, 0x0A});                    // mov [r10], rcx
    put({0x49, 0x89, 0x52, 0x08});              // mov [r10 + 8], rdx
    put({0x4D, 0x89, 0x42, 0x10});              // mov [r10 + 16], r8
    put({0x4D, 0x89, 0x4A, 0x18});              // mov [r10 + 24], r9
    put({0x4C, 0x8B, 0x1C, 0x24});              // mov r11, [rsp]
    put({0x4D, 0x89, 0x5A, 0x20});              // mov [r10 + 32], r11
    memcpy(c + n, h.start, h.len);              // the function's own start
    n += h.len;
    put({0xFF, 0x25, 0x00, 0x00, 0x00, 0x00});  // jmp to the rest of the function
    const uint64_t back = reinterpret_cast<uint64_t>(fn + h.len);
    memcpy(c + n, &back, 8);
    n += 8;
    FlushInstructionCache(GetCurrentProcess(), c, n);

    unsigned char jump[32] = {0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};  // jmp [next 8 bytes], then filler
    const uint64_t to = reinterpret_cast<uint64_t>(c);
    memcpy(jump + 6, &to, 8);
    memset(jump + kJump, 0x90, sizeof jump - kJump);
    h.placed = write(fn, jump, h.len);
    return h.placed;
}

void take(Hook& h) {
    if (h.placed && write(g_base + h.rva, h.start, h.len)) h.placed = false;
}

void start() {
    if (!g_base || (g_play.placed && g_name.placed)) return;
    const bool play = place(g_play), name = place(g_name);
    if (!play) logf("sound probe: the game's code for starting a sound isn't what is expected, so that isn't recorded");
    if (!name) logf("sound probe: the game's code for starting a sound by name isn't what is expected, so that isn't recorded");
    if (play || name) logf("sound probe: recording the sounds the game starts (SoundProbe=yes). Use the game's own radio menu, then send RadioWheel.log");
}

// Takes the jumps out again. Called before the plugin is unloaded.
void stop() {
    take(g_name);
    take(g_play);
}

bool placed() { return g_play.placed || g_name.placed; }

// Called each frame on the script thread: logs what was recorded since the last call.
void frame(bool wheelOpen) {
    const uint64_t base = reinterpret_cast<uint64_t>(g_base);
    const char* open = wheelOpen ? " (wheel open)" : "";
    if (g_name.placed) {
        static int lines = 0;
        const LONG count = g_name.block->count;
        if (count - g_name.read > kRing) g_name.read = count - kRing;
        for (; g_name.read != count; ++g_name.read) {
            const Entry e = g_name.block->ring[g_name.read & (kRing - 1)];
            if (++lines > 5000) continue;  // enough for any session with the menu
            logf("sound probe: name %08X caller rva %llX%s tick %lu handle %llX owner %llX int %d", static_cast<uint32_t>(e.arg[0]),
                 static_cast<unsigned long long>(e.caller - base), open, GetTickCount(), static_cast<unsigned long long>(e.arg[1]),
                 static_cast<unsigned long long>(e.arg[2]), static_cast<int>(e.arg[3]));
        }
    }
    if (g_play.placed) {
        const LONG count = g_play.block->count;
        if (count - g_play.read > kRing) g_play.read = count - kRing;
        struct Seen {
            uint64_t sound, caller;
            int times;
        };
        static std::vector<Seen> seen;
        for (; g_play.read != count; ++g_play.read) {
            const Entry e = g_play.block->ring[g_play.read & (kRing - 1)];
            Seen* s = nullptr;
            for (Seen& x : seen)
                if (x.sound == e.arg[0] && x.caller == e.caller) s = &x;
            if (!s) {
                seen.push_back({e.arg[0], e.caller, 0});
                s = &seen.back();
            }
            if (++s->times > 6) continue;  // a sound that repeats (footsteps, engines) is logged six times, no more
            char bytes[2 * 32 + 1] = "";
            const unsigned char* p = reinterpret_cast<const unsigned char*>(e.arg[0]);
            if (p && readable(p, 32))
                for (int i = 0; i < 32; ++i) sprintf_s(bytes + 2 * i, 3, "%02X", p[i]);
            logf("sound probe: sound %p caller rva %llX%s data %s", static_cast<const void*>(p), static_cast<unsigned long long>(e.caller - base), open, bytes);
        }
    }
}

}  // namespace probe
