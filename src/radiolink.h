// A small block of memory shared by two mods in the same game: the Radio Wheel (ViceHook) and GTA6 Custom Radio
// (kunaiss/GTA-6-Custom-Radio-Station, VISE). The same file is in both projects; keep them alike.
//  - The wheel says when the player hears Custom on foot (on headphones), which the custom radio can't see: it
//    only looks at cars and speakers. It then plays Custom on foot too.
//  - The custom radio gives Custom's song and artist, which the game's own lines only have for a vehicle.
#pragma once
#include <windows.h>

#include <cstdint>
#include <cstring>
#include <string>

struct RadioLink {
    static constexpr uint32_t kMagic = 0x52574352;  // "RWCR"
    uint32_t magic;
    uint32_t version;              // 1
    volatile LONG footCustom;      // wheel: 1 while the player hears Custom on foot
    volatile ULONG footTick;       // wheel: GetTickCount() when footCustom was last written (stale after 3 s)
    volatile LONG songSeq;         // custom radio: odd while the song is being written
    char title[256];               // custom radio: Custom's song, UTF-8
    char artist[256];
    volatile float posS, lenS;     // custom radio: where Custom's song is and how long it is, in seconds (0: unknown)
    volatile ULONG posTick;        // custom radio: GetTickCount() when they were written (stale after 3 s)
};

inline RadioLink* radioLink() {
    static RadioLink* link = [] {
        HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(RadioLink), L"Local\\GTA6RadioLink");
        if (!h) return static_cast<RadioLink*>(nullptr);
        auto* l = static_cast<RadioLink*>(MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(RadioLink)));
        if (l && l->magic != RadioLink::kMagic) {  // new: the memory starts zeroed
            l->version = 1;
            l->magic = RadioLink::kMagic;
        }
        return l;
    }();
    return link;
}

// Wheel side.
inline void radioLinkSetFoot(bool custom) {
    if (RadioLink* l = radioLink()) {
        InterlockedExchange(&l->footCustom, custom ? 1 : 0);
        InterlockedExchange(reinterpret_cast<volatile LONG*>(&l->footTick), static_cast<LONG>(GetTickCount()));
    }
}

// Custom radio side.
inline bool radioLinkFootCustom() {
    RadioLink* l = radioLink();
    return l && l->footCustom && GetTickCount() - l->footTick < 3000;
}

inline void radioLinkSetSong(const std::string& title, const std::string& artist) {
    RadioLink* l = radioLink();
    if (!l || (title == l->title && artist == l->artist)) return;
    InterlockedIncrement(&l->songSeq);
    strncpy_s(l->title, title.c_str(), _TRUNCATE);
    strncpy_s(l->artist, artist.c_str(), _TRUNCATE);
    InterlockedIncrement(&l->songSeq);
}

inline void radioLinkSetTime(double pos, double len) {
    if (RadioLink* l = radioLink()) {
        l->posS = static_cast<float>(pos);
        l->lenS = static_cast<float>(len);
        InterlockedExchange(reinterpret_cast<volatile LONG*>(&l->posTick), static_cast<LONG>(GetTickCount()));
    }
}

// False when the custom radio hasn't said lately, or doesn't know the length.
inline bool radioLinkTime(float& pos, float& len) {
    RadioLink* l = radioLink();
    if (!l || GetTickCount() - l->posTick >= 3000) return false;
    pos = l->posS;
    len = l->lenS;
    return len > 0;
}

// False while it is being written, or when there is none.
inline bool radioLinkSong(std::string& title, std::string& artist) {
    RadioLink* l = radioLink();
    if (!l) return false;
    const LONG a = l->songSeq;
    if (a & 1) return false;
    MemoryBarrier();
    title = l->title;
    artist = l->artist;
    MemoryBarrier();
    return l->songSeq == a && !title.empty();
}
