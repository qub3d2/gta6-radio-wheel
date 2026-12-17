// The wheel's stations in the player's order, with favorites and hidden ones: mods\RadioWheel\stations.txt, shared by
// the wheel (src/plugin.cpp) and its Menyoo page (menyoo/menu.cpp). One line each, in the order of the wheel:
//   <shown, favorite or hidden> <name hash> <name>
// The name is only there to read. Stations the game doesn't have at the moment keep their line.
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

enum StationState { kShown, kFavorite, kHidden };
const char* const kStateWord[] = {"shown", "favorite", "hidden"};

struct StationPref {
    uint32_t id;  // what GET_RADIO_STATION_NAME returns
    StationState state;
    std::string name;
};
using StationPrefs = std::vector<StationPref>;

inline StationPref* findStation(StationPrefs& v, uint32_t id) {
    for (StationPref& s : v)
        if (s.id == id) return &s;
    return nullptr;
}

// Lines that can't be read are left out; the wheel adds missing stations again.
inline StationPrefs loadStations(const std::string& path) {
    StationPrefs v;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return v;
    char line[512];
    while (fgets(line, sizeof line, f)) {
        char word[16] = "", hash[16] = "";
        int used = 0;
        const char* p = std::strncmp(line, "\xEF\xBB\xBF", 3) == 0 ? line + 3 : line;  // Notepad's mark
        if (sscanf(p, "%15s %15s %n", word, hash, &used) < 2 || word[0] == '#') continue;
        char* end = nullptr;
        const uint32_t id = static_cast<uint32_t>(strtoul(hash, &end, 16));
        if (!id || *end || findStation(v, id)) continue;
        std::string name = used ? p + used : "";
        while (!name.empty() && static_cast<unsigned char>(name.back()) <= ' ') name.pop_back();
        for (int k = 0; k < 3; ++k)
            if (_stricmp(word, kStateWord[k]) == 0) v.push_back({id, static_cast<StationState>(k), name});
    }
    fclose(f);
    return v;
}

inline bool saveStations(const std::string& path, const StationPrefs& v) {
    std::string t = "# The stations on the radio wheel, clockwise from the bottom. Move lines to change the order.\r\n"
                    "# The first word is shown, favorite or hidden. Delete this file to start over.\r\n";
    char b[32];
    for (const StationPref& s : v) {
        snprintf(b, sizeof b, "%-8s 0x%08X ", kStateWord[s.state], s.id);
        t += b + s.name + "\r\n";
    }
    const std::string part = path + ".new";  // so that nobody reads half a file
    FILE* f = fopen(part.c_str(), "wb");
    if (!f) return false;
    const bool ok = fwrite(t.data(), 1, t.size(), f) == t.size();
    return fclose(f) == 0 && ok && MoveFileExA(part.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}

// Puts a station right after another one, or right before it.
inline void placeStation(StationPrefs& v, uint32_t id, uint32_t by, bool after) {
    StationPref* from = findStation(v, id);
    if (!from || id == by || !findStation(v, by)) return;
    const StationPref s = *from;
    v.erase(v.begin() + (from - v.data()));
    v.insert(v.begin() + (findStation(v, by) - v.data()) + (after ? 1 : 0), s);
}

// Adds the stations the game has now (hash and name, in its order) that aren't in the list yet, each after the one
// the game has before it. True: something changed.
inline bool addStations(StationPrefs& v, const std::vector<std::pair<uint32_t, std::string>>& game) {
    bool changed = false;
    for (size_t i = 0; i < game.size(); ++i) {
        if (!game[i].first) continue;
        if (StationPref* s = findStation(v, game[i].first)) {
            changed |= s->name != game[i].second;
            s->name = game[i].second;
            continue;
        }
        size_t at = 0;
        if (StationPref* before = i ? findStation(v, game[i - 1].first) : nullptr) at = before - v.data() + 1;
        v.insert(v.begin() + at, {game[i].first, kShown, game[i].second});
        changed = true;
    }
    return changed;
}
