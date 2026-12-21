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
// A sound for the front end (menus): (the front end's audio, the sound's data, 1). It doesn't go through either of the
// two above. Its first 19 bytes: eight pushes, sub rsp 0x478.
const uint32_t kFrontRva = 0x1BAFCC0;
// The menus' own way of starting a sound: (the menus' audio object, the sound's name, its set's name, ...), names as hashes.
const uint32_t kUiRva = 0x1D28D60;
const unsigned char kUiStart[19] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x48, 0x04, 0x00, 0x00};
const unsigned char kFrontStart[19] = {0x55, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x78, 0x04, 0x00, 0x00};
// The lookup every sound goes through first: (a table of the game's audio records, a record's number, its type) gives
// the record. Its first 13 bytes (three pushes, sub rsp 0x20, two moves) are followed by a call, which is redone here.
const uint32_t kLookRva = 0x4DD3550;
const unsigned char kLookStart[18] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x44, 0x89, 0xC7, 0x48, 0x89, 0xCB, 0xE8, 0x2E, 0xFE, 0xFF, 0xFF};
const uint32_t kLookCalls = 0x4DD3390;  // what that call calls
// The lookup by the hash of a name: (a table, the hash, the record's type). Another mod (the custom radio's loader)
// has already put a jump of its own at its start; the probe goes in front of that jump and then takes it.
const uint32_t kHashRva = 0x4E7E0F0;
unsigned char g_hashStart[14];  // that mod's jump, read when the probe is placed
// Setting one of a sound's variables: (the sound, the variable's hash, the value in xmm2). Another mod's jump is on
// this one too. The radio menu's sound is the one in the front end's first handle, at rva 0x759A118.
const uint32_t kVarRva = 0x5320C60;
const uint32_t kMenuHandleRva = 0x759A118;
unsigned char g_varStart[14];
const int kRing = 4096;
const size_t kJump = 14;  // jmp [next 8 bytes]

struct Entry {
    uint64_t arg[4];  // rcx, rdx, r8, r9 as the function was called
    uint64_t caller;  // where the call returns to
    uint64_t x2;      // xmm2's low 8 bytes
    uint64_t pad[2];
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
    size_t plain = 0;    // 0: all of start is copied as it is; else that many bytes are, and a call follows them
    uint32_t calls = 0;  // the rva that call calls
};
Hook g_play{kPlayRva, kPlayStart, sizeof kPlayStart, nullptr, false, 0};
Hook g_name{kNameRva, kNameStart, sizeof kNameStart, nullptr, false, 0};
Hook g_front{kFrontRva, kFrontStart, sizeof kFrontStart, nullptr, false, 0};
Hook g_ui{kUiRva, kUiStart, sizeof kUiStart, nullptr, false, 0};
// Under the menus' sounds and many others: an audio object starts a sound it has a reference to.
// 0x4A7680(object, reference, settings) is the one every such start goes through; 0x4A75B0(object, reference, handle,
// settings) is the usual way in, recorded as well for the code that asked.
const unsigned char kObjStart[17] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0xE0, 0x03, 0x00, 0x00};
const unsigned char kObjInStart[14] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xC0, 0x03, 0x00, 0x00};
Hook g_obj{0x4A7680, kObjStart, sizeof kObjStart, nullptr, false, 0};
Hook g_objIn{0x4A75B0, kObjInStart, sizeof kObjInStart, nullptr, false, 0};
uint32_t g_lastName = 0, g_lastSet = 0;  // the last named sound a menu of the game started
Hook g_look{kLookRva, kLookStart, sizeof kLookStart, nullptr, false, 0, 13, kLookCalls};
Hook g_hash{kHashRva, g_hashStart, sizeof g_hashStart, nullptr, false, 0};
unsigned char g_hashJump[14];  // what the probe put there
Hook g_var{kVarRva, g_varStart, sizeof g_varStart, nullptr, false, 0};
unsigned char g_varJump[14];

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
    put({0x25, 0xFF, 0x0F, 0x00, 0x00});        // and eax, 4095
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
    put({0x66, 0x41, 0x0F, 0xD6, 0x52, 0x28});  // movq [r10 + 40], xmm2
    const size_t plain = h.plain ? h.plain : h.len;
    memcpy(c + n, h.start, plain);              // the function's own start
    n += plain;
    if (h.plain) {                              // and the call that follows it, to wherever it went
        put({0x48, 0xB8});                      // mov rax, target
        const uint64_t target = reinterpret_cast<uint64_t>(g_base + h.calls);
        memcpy(c + n, &target, 8);
        n += 8;
        put({0xFF, 0xD0});                      // call rax
    }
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

// The lookup by hash: only where another mod's jump is (FF 25 00 00 00 00 and an address), which can be run from anywhere.
bool placeOnJump(Hook& h, unsigned char* start, unsigned char* mine) {
    if (h.placed) return true;
    const unsigned char* fn = g_base + h.rva;
    const unsigned char jmp[6] = {0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};
    if (!readable(fn, 14) || memcmp(fn, jmp, sizeof jmp) != 0) return false;
    memcpy(start, fn, 14);
    if (!place(h)) return false;
    memcpy(mine, fn, 14);
    return true;
}
bool placeHash() { return placeOnJump(g_hash, g_hashStart, g_hashJump); }
bool placeVar() { return placeOnJump(g_var, g_varStart, g_varJump); }

// Taken out only if the probe's jump is still there: the other mod may have put its own bytes back since.
void takeFromJump(Hook& h, const unsigned char* mine) {
    if (!h.placed) return;
    if (readable(g_base + h.rva, 14) && memcmp(g_base + h.rva, mine, 14) == 0) take(h);
    else h.placed = false;
}
void takeHash() { takeFromJump(g_hash, g_hashJump); }

void start() {
    if (!g_base || (g_play.placed && g_name.placed && g_front.placed && g_ui.placed && g_look.placed && g_hash.placed && g_var.placed)) return;
    const bool play = place(g_play), name = place(g_name), front = place(g_front), look = place(g_look), hash = placeHash(), var = placeVar(), ui = place(g_ui);
    if (!place(g_obj) || !place(g_objIn)) logf("sound probe: the game's code for an audio object's sounds isn't what is expected, so that isn't recorded");
    if (!ui) logf("sound probe: the game's code for a menu's named sound isn't what is expected, so that isn't recorded");
    if (!var) logf("sound probe: the game's code for a sound's variables has no other mod's jump on it, so that isn't recorded");
    if (!hash) logf("sound probe: the game's lookup by name has no other mod's jump on it, so that isn't recorded");
    if (!look) logf("sound probe: the game's code for looking a sound up isn't what is expected, so that isn't recorded");
    if (!front) logf("sound probe: the game's code for starting a menu sound isn't what is expected, so that isn't recorded");
    if (!play) logf("sound probe: the game's code for starting a sound isn't what is expected, so that isn't recorded");
    if (!name) logf("sound probe: the game's code for starting a sound by name isn't what is expected, so that isn't recorded");
    if (play || name || front || look || hash || var || ui) logf("sound probe: recording the sounds the game starts (SoundProbe=yes). Use the game's own radio menu, then send RadioWheel.log");
}

// Takes the jumps out again. Called before the plugin is unloaded.
void stop() {
    takeFromJump(g_var, g_varJump);
    takeHash();
    take(g_look);
    take(g_ui);
    take(g_objIn);
    take(g_obj);
    take(g_front);
    take(g_name);
    take(g_play);
}

bool placed() { return g_play.placed || g_name.placed || g_front.placed || g_ui.placed || g_look.placed || g_hash.placed || g_var.placed; }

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
    if (g_var.placed) {  // the radio menu's sound: each change of a variable; any other sound: each variable and caller once
        struct Last {
            uint64_t sound;
            uint32_t var;
            float value;
        };
        static std::vector<Last> last;
        static std::vector<std::pair<uint64_t, uint64_t>> seen;
        static int lines = 0;
        const uint64_t menu = *reinterpret_cast<const uint64_t*>(g_base + kMenuHandleRva);
        const LONG count = g_var.block->count;
        if (count - g_var.read > kRing) g_var.read = count - kRing;
        for (; g_var.read != count; ++g_var.read) {
            const Entry e = g_var.block->ring[g_var.read & (kRing - 1)];
            const uint32_t var = static_cast<uint32_t>(e.arg[1]);
            float value;
            memcpy(&value, &e.x2, 4);
            if (menu && e.arg[0] == menu) {
                Last* l = nullptr;
                for (Last& x : last)
                    if (x.sound == menu && x.var == var) l = &x;
                if (l && l->value == value) continue;
                if (l) l->value = value;
                else last.push_back({menu, var, value});
                if (++lines > 6000) continue;
                logf("sound probe: menu sound variable %08X = %g caller rva %llX%s tick %lu", var, value, static_cast<unsigned long long>(e.caller - base), open, GetTickCount());
                continue;
            }
            const std::pair<uint64_t, uint64_t> key{var, e.caller};
            const auto at = std::lower_bound(seen.begin(), seen.end(), key);
            if (seen.size() >= 20000 || (at != seen.end() && *at == key)) continue;
            seen.insert(at, key);
            logf("sound probe: variable %08X = %g on %llX caller rva %llX%s tick %lu", var, value, static_cast<unsigned long long>(e.arg[0]),
                 static_cast<unsigned long long>(e.caller - base), open, GetTickCount());
        }
    }
    if (g_hash.placed) {  // each hash, type and caller once
        static std::vector<std::pair<uint64_t, uint64_t>> seen;
        const LONG count = g_hash.block->count;
        if (count - g_hash.read > kRing) g_hash.read = count - kRing;
        for (; g_hash.read != count; ++g_hash.read) {
            const Entry e = g_hash.block->ring[g_hash.read & (kRing - 1)];
            const std::pair<uint64_t, uint64_t> key{(e.arg[1] & 0xFFFFFFFF) | (e.arg[2] << 32), e.caller};
            const auto at = std::lower_bound(seen.begin(), seen.end(), key);
            if (seen.size() >= 20000 || (at != seen.end() && *at == key)) continue;
            seen.insert(at, key);
            logf("sound probe: by name %08X type %d caller rva %llX%s tick %lu table %llX", static_cast<uint32_t>(e.arg[1]), static_cast<int>(e.arg[2]),
                 static_cast<unsigned long long>(e.caller - base), open, GetTickCount(), static_cast<unsigned long long>(e.arg[0]));
        }
    }
    if (g_look.placed) {  // each record and caller once: the game looks records up all the time
        static std::vector<std::pair<uint64_t, uint64_t>> seen;
        const LONG count = g_look.block->count;
        if (count - g_look.read > kRing) g_look.read = count - kRing;
        for (; g_look.read != count; ++g_look.read) {
            const Entry e = g_look.block->ring[g_look.read & (kRing - 1)];
            const std::pair<uint64_t, uint64_t> key{(e.arg[1] & 0xFFFFFFFF) | (e.arg[2] << 32), e.caller};
            const auto at = std::lower_bound(seen.begin(), seen.end(), key);  // kept in order
            if (seen.size() >= 20000 || (at != seen.end() && *at == key)) continue;
            seen.insert(at, key);
            logf("sound probe: lookup %08X type %d caller rva %llX%s tick %lu table %llX", static_cast<uint32_t>(e.arg[1]), static_cast<int>(e.arg[2]),
                 static_cast<unsigned long long>(e.caller - base), open, GetTickCount(), static_cast<unsigned long long>(e.arg[0]));
        }
    }
    for (Hook* h : {&g_obj, &g_objIn}) {
        static int lines = 0;
        if (!h->placed) continue;
        const LONG count = h->block->count;
        if (count - h->read > kRing) h->read = count - kRing;
        for (; h->read != count; ++h->read) {
            const Entry e = h->block->ring[h->read & (kRing - 1)];
            if (++lines > 60000) continue;
            const uint64_t object = e.arg[0] - base < 0xB06D000 ? e.arg[0] - base : e.arg[0];
            logf("sound probe: %s %016llX object %llX caller rva %llX%s tick %lu", h == &g_obj ? "object sound" : "object sound asked", static_cast<unsigned long long>(e.arg[1]),
                 static_cast<unsigned long long>(object), static_cast<unsigned long long>(e.caller - base), open, GetTickCount());
        }
    }
    if (g_ui.placed) {
        static int lines = 0;
        const LONG count = g_ui.block->count;
        if (count - g_ui.read > kRing) g_ui.read = count - kRing;
        for (; g_ui.read != count; ++g_ui.read) {
            const Entry e = g_ui.block->ring[g_ui.read & (kRing - 1)];
            if (e.caller - base < 0xB06D000) {  // from the game, not from the wheel
                g_lastName = static_cast<uint32_t>(e.arg[1]);
                g_lastSet = static_cast<uint32_t>(e.arg[2]);
            }
            if (++lines > 5000) continue;
            logf("sound probe: named menu sound %08X set %08X flag %u caller rva %llX%s tick %lu", static_cast<unsigned>(e.arg[1]),
                 static_cast<unsigned>(e.arg[2]), static_cast<unsigned>(e.arg[3] & 0xFF), static_cast<unsigned long long>(e.caller - base), open,
                 GetTickCount());
        }
    }
    if (g_front.placed) {
        static int lines = 0;
        const LONG count = g_front.block->count;
        if (count - g_front.read > kRing) g_front.read = count - kRing;
        for (; g_front.read != count; ++g_front.read) {
            const Entry e = g_front.block->ring[g_front.read & (kRing - 1)];
            if (++lines > 5000) continue;
            char bytes[2 * 32 + 1] = "";
            const unsigned char* p = reinterpret_cast<const unsigned char*>(e.arg[1]);
            if (p && readable(p, 32))
                for (int i = 0; i < 32; ++i) sprintf_s(bytes + 2 * i, 3, "%02X", p[i]);
            logf("sound probe: menu sound %p caller rva %llX%s tick %lu to %llX with %llX data %s", static_cast<const void*>(p),
                 static_cast<unsigned long long>(e.caller - base), open, GetTickCount(), static_cast<unsigned long long>(e.arg[0]),
                 static_cast<unsigned long long>(e.arg[2]), bytes);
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
