// The game reads its packed files through an object of its own, "fiDeviceDirectStorage", over the console's loader.
// This calls that object as the game does: open the file, make a queue, ask for one piece, send it off, wait. A native
// renderer has no such loader, but puts its own code in place of just these functions, so this works there too.
#include "gameunpack.h"

#include <windows.h>
#include <cstring>

namespace gameunpack {
namespace {

// build 1.0.2.1
constexpr size_t kDevice = 0x78F5E80;     // the object
constexpr size_t kDeviceTable = 0x62FC550;  // its functions
constexpr size_t kOpen = 0x28C8BE0;       // opens a file for it; not one of the object's own functions
enum { kMakeQueue = 66, kCloseQueue = 67, kRead = 69, kSend = 72, kWait = 73 };

template <class F>
F function(void* device, int slot) {
    return reinterpret_cast<F>((*static_cast<void***>(device))[slot]);
}

// Null: done. No C++ objects in here, as it catches crashes. sent: the piece may still be on its way.
const char* ask(const unsigned char* base, const char* path, uint64_t at, uint8_t* out, size_t size, bool* sent) {
    __try {
        void* const device = const_cast<unsigned char*>(base) + kDevice;
        if (*static_cast<const unsigned char* const*>(device) != base + kDeviceTable) return "the game's file reader isn't there";
        void* const file = reinterpret_cast<void*(__fastcall*)(void*, const char*)>(const_cast<unsigned char*>(base) + kOpen)(device, path);
        if (!file) return "the game couldn't open its file";
        // room for one, no list of pages, the lowest priority, from files
        void* const queue = function<void*(__fastcall*)(void*, uint32_t, char, int, int)>(device, kMakeQueue)(device, 1, 0, 0, 0);
        if (!queue) return "the game made no queue";
        *sent = true;
        function<uint64_t(__fastcall*)(void*, void*, void*, uint64_t, void*, uint64_t, uint64_t)>(device, kRead)(device, queue, file, at, out, 0, size);
        function<uint64_t(__fastcall*)(void*, void*)>(device, kSend)(device, queue);
        function<uint64_t(__fastcall*)(void*, void*)>(device, kWait)(device, queue);
        *sent = false;
        // The file stays open, like the game's own: this is done once.
        function<void(__fastcall*)(void*, void*)>(device, kCloseQueue)(device, queue);
        return nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return "asking the game failed";
    }
}

}  // namespace

std::vector<uint8_t> read(const unsigned char* base, const std::string& path, uint64_t at, size_t size, const char** why) {
    *why = "the game's code isn't build 1.0.2.1's";
    if (!base || !size) return {};
    *why = "the game's folder has too long a path";
    if (path.size() > 250) return {};
    // Memory of its own, left to the game if it may still use it.
    uint8_t* const out = static_cast<uint8_t*>(VirtualAlloc(nullptr, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    *why = "out of memory";
    if (!out) return {};
    bool sent = false;
    *why = ask(base, path.c_str(), at, out, size, &sent);
    std::vector<uint8_t> piece;
    if (!*why) piece.assign(out, out + size);
    if (!sent) VirtualFree(out, 0, MEM_RELEASE);
    return piece;
}

}  // namespace gameunpack
