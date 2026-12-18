// The game's On Demand podcasts. All of them play through one station that the radio list doesn't show (name hash
// 0x48548C26). Each episode is a track list of one track in the game's audio data; the game starts an episode by giving
// its list to that station. Titles are the texts "<number>S" (episode) and "<number>A" (show), like any song's.
#pragma once
#include <cstdint>

constexpr uint32_t kPodStation = 0x48548C26;

struct Episode {
    int number;      // its text number; number / 1000 is the show, and the name of the show's logo file
    uint32_t sound;  // the track's name hash: what the station's current-track native returns
    uint32_t list;   // the track list's name hash
};
constexpr int kShows = 6;
const int kShowNumber[kShows] = {10, 12, 24, 14, 13, 11};  // the order of the game's own list
// The Sniper of La Perle (Black Dada) is an album, not a podcast: one track of 22 songs, each with a song's own
// texts (24xx), and none for the album. It is show 24 here, with one "episode".
constexpr int kAlbum = 24000;
constexpr char kAlbumName[] = "The Sniper of La Perle";
// In the order they are numbered in their titles.
const Episode kEpisode[] = {
    {10004, 0xE7EEAFB7, 0x6478A208}, {10001, 0x035291C5, 0x8B857015}, {10002, 0x2C428095, 0x41C6DC99},
    {10003, 0x62A17747, 0x2F13B733}, {10005, 0xBC344565, 0x634E9FB4},
    {12001, 0x07A2E422, 0x89B9A10B}, {12002, 0xFCC8CE6E, 0x5C7CC68E}, {12003, 0xAC15AD09, 0xF647FA26},
    {12004, 0xD136F74B, 0xC90E1FB3},
    {kAlbum, 0xE38A820B, 0xF86C6B86},
    {14001, 0x97AD8B4C, 0x4AB68B88}, {14002, 0xA8982D21, 0x5824A664}, {14003, 0xFAF6D1E5, 0x666E42F7},
    {14004, 0x61D79FA5, 0xB1E9D9ED}, {14005, 0x70583CA6, 0xA2203A5A}, {14006, 0xC587E704, 0x4CF79006},
    {13001, 0x3DE641DB, 0x10162C39}, {13002, 0xDBFC7E05, 0xE1D74FBC}, {13003, 0x6AA41B56, 0xF34F72AC},
    {11001, 0x13EE0A98, 0xEDBD5CF7}, {11002, 0x428467BC, 0xA36C4852},
};
constexpr int kEpisodes = sizeof kEpisode / sizeof *kEpisode;
