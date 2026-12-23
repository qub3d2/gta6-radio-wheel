// Where Spotify is in its song, from Windows' media controls (the ones behind the media keys). Used for the Spotify
// station of c4k3ss's GTA VI Spotify Radio, which gives the wheel the song's name but not its time. Only reads.
// The song's cover comes from there too.
#pragma once
#include <cstdint>
#include <string>

namespace nowplaying {

// The seek bar is wanted: the reader starts with the first call, and rests when none came for two seconds.
void want();
// Seconds into the song and its length. False: Spotify isn't in the media controls, or doesn't say.
bool time(float& at, float& len);
// The cover of Spotify's song is wanted, as a picture cut to the wheel's shape in this folder (with a trailing
// backslash). open: the wheel is on screen, so a new song's shows within half a second; otherwise within two.
// Without color the cover is in two tones; whiteOnBlack: light parts black, dark parts white.
void wantCover(const std::string& dir, bool round, bool color, bool whiteOnBlack, bool open);
struct Cover {
    std::string file;   // empty: the song has none, or it isn't read yet
    uint32_t rgb = 0;   // its main colour
    bool hasRgb = false;
};
Cover cover();
// Waits for the reader to end. Outside the loader lock.
void stop();

}  // namespace nowplaying
