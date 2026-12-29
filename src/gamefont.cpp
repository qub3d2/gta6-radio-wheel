// The game's own font, read from the running game: no font file comes with the game, but its menus (Scaleform) keep each
// font they have loaded as an object in memory, with the glyphs as SWF shapes. This finds the radio list's and writes it as
// a TrueType file. tools/extract_font.py does the same from outside.
//
// A font object: a table of functions (rva kFontTable) first, then ascent and descent +0x10, name +0x38, glyph pointers
// +0x48, character table +0x60, advances and bounds +0x68. A glyph has its shape at +0x10; 20480 units to the em.
//
// All of it is read with ReadProcessMemory: what goes away meanwhile is a failed read, not a crash.
#include "gamefont.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <exception>
#include <map>
#include <vector>

namespace gamefont {
namespace {

constexpr uint32_t kFontTable = 0x6635AF0;  // build 1.0.2.1
constexpr char kFontName[] = "gta_art_deco_condensed_bold";

using Bytes = std::vector<uint8_t>;

std::string g_dir;
const unsigned char* g_base;
HANDLE g_thread, g_end;
std::atomic<bool> g_made{false};
SRWLOCK g_lock = SRWLOCK_INIT;
std::deque<std::string> g_news;

void say(const char* fmt, ...) {
    char line[480];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    AcquireSRWLockExclusive(&g_lock);
    g_news.push_back(line);
    ReleaseSRWLockExclusive(&g_lock);
}
bool ending(DWORD wait = 0) { return WaitForSingleObject(g_end, wait) == WAIT_OBJECT_0; }

bool read(uint64_t at, void* to, size_t n) {
    SIZE_T got = 0;
    return at && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), to, n, &got) && got == n;
}
template <class T>
T value(uint64_t at) {
    T v{};
    read(at, &v, sizeof v);
    return v;
}

// ---- finding it --------------------------------------------------------------------------------------------------

bool isFont(uint64_t at) {
    char name[sizeof kFontName] = "";
    return read(value<uint64_t>(at + 0x38), name, sizeof name) && memcmp(name, kFontName, sizeof name) == 0;
}

// The object, or 0. Looks through the memory the game can write to, a piece at a time.
uint64_t find(double* gigabytes) {
    const uint64_t want = reinterpret_cast<uint64_t>(g_base) + kFontTable;
    constexpr size_t kPiece = 4 << 20;
    std::vector<uint64_t> piece(kPiece / 8);
    uint64_t seen = 0;
    MEMORY_BASIC_INFORMATION m;
    for (uint64_t p = 0x10000; p < 0x7FFFFFFF0000 && VirtualQuery(reinterpret_cast<const void*>(p), &m, sizeof m);) {
        const uint64_t from = reinterpret_cast<uint64_t>(m.BaseAddress), to = from + m.RegionSize;
        if (to <= p) break;
        // not the pages shared with the graphics card that are slow to read (write-combined, uncached)
        const bool plain = m.State == MEM_COMMIT && (m.Protect == PAGE_READWRITE || m.Protect == PAGE_EXECUTE_READWRITE);
        for (uint64_t at = from; plain && at < to; at += kPiece) {
            if (ending()) return 0;
            const size_t n = static_cast<size_t>((std::min)(static_cast<uint64_t>(kPiece), to - at));
            SIZE_T got = 0;
            ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), piece.data(), n, &got);
            seen += got;
            for (size_t i = 0; i < got / 8; ++i)
                if (piece[i] == want && isFont(at + i * 8)) {
                    *gigabytes = seen / 1e9;
                    return at + i * 8;
                }
        }
        p = to;
    }
    *gigabytes = seen / 1e9;
    return 0;
}

// ---- its glyphs --------------------------------------------------------------------------------------------------

struct Point {
    int x, y;
    bool on;
    bool operator==(const Point& o) const { return x == o.x && y == o.y && on == o.on; }
};
using Contour = std::vector<Point>;

int scaled(double v) { return static_cast<int>(std::nearbyint(v)); }

// A SWF SHAPE record's outlines, turned the right way up, 2048 units to the em. False: it isn't one.
bool outline(const Bytes& data, std::vector<Contour>* out) {
    size_t pos = 0;
    bool over = false;
    const auto ub = [&](int n) {
        uint32_t v = 0;
        for (; n > 0; --n, ++pos) {
            if (pos / 8 >= data.size()) {
                over = true;
                return 0u;
            }
            v = v << 1 | (data[pos / 8] >> (7 - pos % 8) & 1);
        }
        return v;
    };
    const auto sb = [&](int n) {
        const uint32_t v = ub(n);
        return n && v >> (n - 1) ? static_cast<int>(v) - (1 << n) : static_cast<int>(v);
    };
    const auto point = [](int x, int y, bool on) { return Point{scaled(x * 0.1), scaled(-y * 0.1), on}; };
    const int fill = static_cast<int>(ub(4)), line = static_cast<int>(ub(4));
    int x = 0, y = 0;
    while (!over) {
        if (!ub(1)) {
            const uint32_t fresh = ub(1), ls = ub(1), f1 = ub(1), f0 = ub(1), move = ub(1);
            if (!(fresh || ls || f1 || f0 || move)) break;
            if (fresh) return false;
            if (move) {
                const int n = static_cast<int>(ub(5));
                x = sb(n), y = sb(n);
                out->push_back({point(x, y, true)});
            }
            ub(fill * static_cast<int>(f0 + f1) + line * static_cast<int>(ls));
            continue;
        }
        if (out->empty()) return false;
        if (ub(1)) {
            const int n = static_cast<int>(ub(4)) + 2;
            if (ub(1)) {
                x += sb(n);
                y += sb(n);
            } else if (ub(1)) {
                y += sb(n);
            } else {
                x += sb(n);
            }
        } else {
            const int n = static_cast<int>(ub(4)) + 2;
            x += sb(n);
            y += sb(n);
            out->back().push_back(point(x, y, false));
            x += sb(n);
            y += sb(n);
        }
        out->back().push_back(point(x, y, true));
    }
    if (over) return false;
    for (Contour& c : *out)
        if (c.size() > 1 && c.back() == c.front()) c.pop_back();  // closed by itself
    out->erase(std::remove_if(out->begin(), out->end(), [](const Contour& c) { return c.size() < 2; }), out->end());
    return true;
}

// ---- a TrueType file ---------------------------------------------------------------------------------------------

struct Table : Bytes {
    Table& u8(int v) { return push_back(static_cast<uint8_t>(v)), *this; }
    Table& u16(int v) { return u8(v >> 8).u8(v); }
    Table& u32(uint32_t v) { return u16(static_cast<int>(v >> 16)).u16(static_cast<int>(v & 0xFFFF)); }
    Table& words(std::initializer_list<int> all) {
        for (int v : all) u16(v);
        return *this;
    }
    void pad() {
        while (size() % 4) push_back(0);
    }
};
uint32_t sum(const Bytes& b) {  // of a table filled up to whole words
    uint32_t s = 0;
    for (size_t i = 0; i < b.size(); ++i) s += static_cast<uint32_t>(b[i]) << (24 - 8 * (i % 4));
    return s;
}

struct Font {
    std::vector<std::vector<Contour>> glyphs;
    std::vector<int> advances;
    std::map<int, int> chars;  // character, glyph
    int ascent = 0, descent = 0;
};

Table nameTable() {
    const std::string family = "RadioWheel Font";  // gametext.h asks for it
    const std::string all[] = {family, "Regular", std::string("RadioWheel ") + kFontName, family, "Version 1.000", "RadioWheelFont"};
    Table t, text;
    t.words({0, 6, 6 + 6 * 12});
    int id = 1;
    for (const std::string& s : all) {
        t.words({3, 1, 0x409, id++, static_cast<int>(s.size()) * 2, static_cast<int>(text.size())});
        for (char c : s) text.u16(c);
    }
    t.insert(t.end(), text.begin(), text.end());
    return t;
}

Table charTable(const std::map<int, int>& chars) {
    struct Run {
        int first, last, glyph;
    };
    std::vector<Run> runs;
    for (const auto& c : chars) {
        if (c.first >= 0xFFFF) continue;
        if (!runs.empty() && runs.back().last + 1 == c.first && runs.back().glyph + c.first - runs.back().first == c.second) ++runs.back().last;
        else runs.push_back({c.first, c.first, c.second});
    }
    runs.push_back({0xFFFF, 0xFFFF, 0});
    const int n = static_cast<int>(runs.size());
    int most = 1, log = 0;
    while (most * 2 <= n) most *= 2, ++log;
    Table t;
    t.words({0, 1, 3, 1}).u32(12);
    t.words({4, 16 + 8 * n, 0, n * 2, most * 2, log, (n - most) * 2});
    for (const Run& r : runs) t.u16(r.last);
    t.u16(0);
    for (const Run& r : runs) t.u16(r.first);
    for (const Run& r : runs) t.u16(r.glyph - r.first);
    for (int i = 0; i < n; ++i) t.u16(0);
    return t;
}

Bytes build(const Font& f) {
    const int count = static_cast<int>(f.glyphs.size());
    Table glyf, loca, hmtx;
    int box[4] = {32767, 32767, -32768, -32768}, points = 0, contours = 0, widest = 0, total = 0, wide = 0, left = 32767, right = 32767, extent = -32768;
    for (int i = 0; i < count; ++i) {
        loca.u32(static_cast<uint32_t>(glyf.size()));
        int b[4] = {32767, 32767, -32768, -32768}, n = 0;
        for (const Contour& c : f.glyphs[i])
            for (const Point& p : c) {
                b[0] = (std::min)(b[0], p.x), b[1] = (std::min)(b[1], p.y), b[2] = (std::max)(b[2], p.x), b[3] = (std::max)(b[3], p.y);
                ++n;
            }
        const int advance = f.advances[i];
        hmtx.words({advance, n ? b[0] : 0});
        widest = (std::max)(widest, advance);
        if (advance > 0) total += advance, ++wide;
        if (!n) continue;
        for (int k = 0; k < 2; ++k) box[k] = (std::min)(box[k], b[k]), box[k + 2] = (std::max)(box[k + 2], b[k + 2]);
        left = (std::min)(left, b[0]), right = (std::min)(right, advance - b[2]), extent = (std::max)(extent, b[2]);
        points = (std::max)(points, n), contours = (std::max)(contours, static_cast<int>(f.glyphs[i].size()));
        glyf.words({static_cast<int>(f.glyphs[i].size()), b[0], b[1], b[2], b[3]});
        int last = -1;
        for (const Contour& c : f.glyphs[i]) glyf.u16(last += static_cast<int>(c.size()));
        glyf.u16(0);  // no instructions
        for (const Contour& c : f.glyphs[i])
            for (const Point& p : c) glyf.u8(p.on);
        for (const bool up : {false, true}) {
            int at = 0;
            for (const Contour& c : f.glyphs[i])
                for (const Point& p : c) {
                    const int v = up ? p.y : p.x;
                    glyf.u16(v - at);
                    at = v;
                }
        }
        glyf.pad();
    }
    loca.u32(static_cast<uint32_t>(glyf.size()));
    if (!points) return {};

    std::map<std::string, Table> t;
    t["glyf"] = glyf, t["loca"] = loca, t["hmtx"] = hmtx, t["cmap"] = charTable(f.chars), t["name"] = nameTable();
    t["head"].words({1, 0, 1, 0}).u32(0).u32(0x5F0F3CF5).words({3, 2048}).u32(0).u32(0).u32(0).u32(0).words({box[0], box[1], box[2], box[3], 0, 3, 2, 1, 0});
    t["hhea"].words({1, 0, f.ascent, -f.descent, 0, widest, left, right, extent, 1, 0, 0, 0, 0, 0, 0, 0, count});
    t["maxp"].words({1, 0, count, points, contours, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0});
    t["post"].words({3, 0, 0, 0, -205, 102}).u32(0).u32(0).u32(0).u32(0).u32(0);
    const int first = f.chars.begin()->first, last = (std::min)(f.chars.rbegin()->first, 0xFFFF);
    Table& os = t["OS/2"];
    os.words({4, wide ? total / wide : 0, 400, 5, 0, 1331, 1433, 0, 287, 1331, 1433, 0, 983, 102, 530, 0});
    for (int i = 0; i < 10; ++i) os.u8(0);  // panose
    for (int i = 0; i < 4; ++i) os.u32(0);  // which scripts: not said
    for (const char c : {'R', 'D', 'W', 'H'}) os.u8(c);
    os.words({0x40, first, last, f.ascent, -f.descent, 0, f.ascent, f.descent}).u32(1).u32(0).words({0, 0, 0, 32, 0});

    const int n = static_cast<int>(t.size());
    int most = 1, log = 0;
    while (most * 2 <= n) most *= 2, ++log;
    Table file;
    file.words({1, 0, n, most * 16, log, (n - most) * 16});
    uint32_t at = 12 + 16 * static_cast<uint32_t>(n), head = 0;
    for (auto& e : t) {
        for (char c : e.first) file.u8(c);
        const uint32_t size = static_cast<uint32_t>(e.second.size());
        e.second.pad();
        if (e.first == "head") head = at;
        file.u32(sum(e.second)).u32(at).u32(size);
        at += static_cast<uint32_t>(e.second.size());
    }
    for (const auto& e : t) file.insert(file.end(), e.second.begin(), e.second.end());
    const uint32_t adjust = 0xB1B0AFBAu - sum(file);
    for (int i = 0; i < 4; ++i) file[head + 8 + i] = static_cast<uint8_t>(adjust >> (24 - 8 * i));
    return std::move(file);
}

// The font at `at` as a file, or nothing: what is there doesn't read as one (it may be loading, or going).
Bytes convert(uint64_t at, int* glyphs, int* chars) {
    const uint64_t table = value<uint64_t>(at + 0x60), shapes = value<uint64_t>(at + 0x48), sizes = value<uint64_t>(at + 0x68);
    uint64_t head[2] = {};
    float line[2] = {};
    if (!read(table, head, sizeof head) || !read(at + 0x10, line, sizeof line)) return {};
    const uint64_t count = head[0], mask = head[1];
    if (!count || count > 20000 || mask > 0xFFFF || (mask & (mask + 1)) || !(std::fabs(line[0]) < 8000 && std::fabs(line[1]) < 8000)) return {};
    std::vector<uint64_t> pointer(static_cast<size_t>(count));
    std::vector<float> size(static_cast<size_t>(count) * 3);
    if (!read(shapes, pointer.data(), pointer.size() * 8) || !read(sizes, size.data(), size.size() * 4)) return {};
    Font f;
    f.ascent = scaled(line[0] * 2.0), f.descent = scaled(line[1] * 2.0);
    for (size_t i = 0; i < pointer.size(); ++i) {
        const uint64_t shape = value<uint64_t>(pointer[i] + 0x10);
        Bytes data(8192);
        // a shape near the end of its memory: what there is of it
        while (data.size() > 16 && !read(shape, data.data(), data.size())) data.resize(data.size() / 2);
        std::vector<Contour> art;
        const float advance = size[i * 3] * 2;
        if (!outline(data, &art) || !(advance >= 0 && advance < 16000)) return {};
        f.glyphs.push_back(std::move(art));
        f.advances.push_back(scaled(advance));
    }
    std::vector<uint8_t> slots((static_cast<size_t>(mask) + 1) * 16);
    if (!read(table + 16, slots.data(), slots.size())) return {};
    for (size_t i = 0; i < slots.size(); i += 16) {
        int64_t next;
        uint16_t code, glyph;
        memcpy(&next, &slots[i], 8), memcpy(&code, &slots[i + 8], 2), memcpy(&glyph, &slots[i + 10], 2);
        if (next != -2 && glyph < count) f.chars[code] = glyph;
    }
    for (char c : {'A', 'Z', 'a', '0', '9'})
        if (!f.chars.count(c)) return {};
    *glyphs = static_cast<int>(count), *chars = static_cast<int>(f.chars.size());
    return build(f);
}

bool write(const Bytes& file) {
    const std::string to = g_dir + "font.ttf", part = to + ".part";
    CreateDirectoryA(g_dir.c_str(), nullptr);
    const HANDLE h = CreateFileA(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD did = 0;
    const bool ok = WriteFile(h, file.data(), static_cast<DWORD>(file.size()), &did, nullptr) && did == file.size();
    CloseHandle(h);
    if (ok && MoveFileA(part.c_str(), to.c_str())) return true;
    DeleteFileA(part.c_str());
    return false;
}

void work() {
    // The menus load it at some point of the start: looked for now and then, less often as time goes by
    for (int tries = 0; tries < 20; ++tries) {
        if (ending(tries == 0 ? 3000 : tries < 6 ? 20000 : 120000)) return;
        if (GetFileAttributesA((g_dir + "font.ttf").c_str()) != INVALID_FILE_ATTRIBUTES) return;
        const ULONGLONG since = GetTickCount64();
        double gigabytes = 0;
        const uint64_t at = find(&gigabytes);
        if (ending()) return;
        const double took = (GetTickCount64() - since) / 1000.0;
        int glyphs = 0, chars = 0;
        const Bytes file = at ? convert(at, &glyphs, &chars) : Bytes();
        if (file.empty()) {
            if (tries == 0 || at) say("font: the game's %s (%.1f GB looked through in %.1f s), trying again", at ? "font can't be read yet" : "menus haven't loaded their font yet", gigabytes, took);
            continue;
        }
        if (!write(file)) {
            say("font: font.ttf could not be written (error %lu): is the mods folder read only?", GetLastError());
            return;
        }
        say("font: made from the game's, %d glyphs for %d characters (%.1f GB looked through in %.1f s)", glyphs, chars, gigabytes, took);
        g_made = true;
        return;
    }
    say("font: the game's font was not found, so the wheel's text stays plain: is this another version of the game?");
}

DWORD WINAPI run(void*) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    try {
        work();
    } catch (const std::exception& e) {  // out of memory, say
        say("font: stopped by an error: %s", e.what());
    }
    return 0;
}

}  // namespace

void start(const std::string& dir, const unsigned char* base) {
    if (g_thread || !base || GetFileAttributesA((dir + "font.ttf").c_str()) != INVALID_FILE_ATTRIBUTES) return;
    g_dir = dir;
    g_base = base;
    if (!g_end) g_end = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (g_end) g_thread = CreateThread(nullptr, 0, run, nullptr, 0, nullptr);
}

void stop() {
    if (!g_thread) return;
    SetEvent(g_end);
    if (WaitForSingleObject(g_thread, 5000) != WAIT_OBJECT_0) {
        // this module stays in memory, so that the thread doesn't lose its code
        HMODULE keep;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&run), &keep);
        return;
    }
    CloseHandle(g_thread);
    CloseHandle(g_end);
    g_thread = g_end = nullptr;
}

bool news(std::string* line) {
    AcquireSRWLockExclusive(&g_lock);
    const bool any = !g_news.empty();
    if (any) {
        *line = g_news.front();
        g_news.pop_front();
    }
    ReleaseSRWLockExclusive(&g_lock);
    return any;
}

bool made() { return g_made.load(); }

}  // namespace gamefont
