// Makes RadioWheel\font.ttf, the font of the game's radio list, on a thread of its own, the first time the game runs with
// the wheel. A file that is there stays. See gamefont.cpp.
#pragma once
#include <string>

namespace gamefont {

// dir: the RadioWheel folder, with a trailing backslash. base: where the game's code is.
void start(const std::string& dir, const unsigned char* base);
void stop();
// What there is to put in the log since the last call, a line at a time. False: nothing.
bool news(std::string* line);
// The file was written since the start.
bool made();

}  // namespace gamefont
