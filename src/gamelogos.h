// Makes the logos in RadioWheel\logos out of the game's own files, on a thread of its own, the first time the game runs
// with the wheel. Only files that aren't there are written: a player's own pictures stay. See gamelogos.cpp.
#pragma once
#include <string>

namespace gamelogos {

// dir: the RadioWheel folder, with a trailing backslash. game: the game's folder, from the ini; empty: found by itself.
void start(const std::string& dir, const std::string& game);
void stop();
// What there is to put in the log since the last call, a line at a time. False: nothing.
bool news(std::string* line);
// Goes up as logos are written.
int written();

}  // namespace gamelogos
