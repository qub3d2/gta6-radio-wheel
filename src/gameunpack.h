// Unpacks a piece of the game's files that is packed in Xbox's own way (BCPack), by having the game itself read it: what
// runs the game has to be able to. See gameunpack.cpp.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace gameunpack {

// base: where the game's program is in memory, build 1.0.2.1's. path: the packed file, UTF-8. at: where the piece starts
// in the file's contents as they are unpacked, not in the file. size: of the whole piece, unpacked. Waits for it. Empty:
// it didn't work, and why says why. Only for a piece known to be there: the game stops at a wrong place in a file.
std::vector<uint8_t> read(const unsigned char* base, const std::string& path, uint64_t at, size_t size, const char** why);

}  // namespace gameunpack
