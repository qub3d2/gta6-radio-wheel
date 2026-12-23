// The Spotify station of c4k3ss's GTA VI Spotify Radio (github.com/c4k3ss/GTA-VI-Spotify-Radio): what of it is outside
// the game. Its module, found by a function only it exports as its file can have any name; its settings file; its icon.
#pragma once
#include <windows.h>
#include <psapi.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "gametext.h"
#include "ring.h"

namespace spotify {

constexpr uint32_t kNameText = 0xDFA218BD;  // joaat("vi_radio_station_name"): the text of its row on the game's wheel

// The mod's module, or null.
inline HMODULE module() {
    static HMODULE found = nullptr;
    static ULONGLONG next = 0;
    if (found || GetTickCount64() < next) return found;
    next = GetTickCount64() + 5000;
    std::vector<HMODULE> all(1024);
    DWORD size = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), all.data(), static_cast<DWORD>(all.size() * sizeof(HMODULE)), &size)) return nullptr;
    all.resize((std::min)(all.size(), size / sizeof(HMODULE)));
    for (HMODULE m : all)
        if (GetProcAddress(m, "vi_link_stop") && GetProcAddress(m, "vi_icon_install")) return found = m;
    return nullptr;
}

// Its folder, with a trailing backslash.
inline std::wstring folder() {
    wchar_t path[1024] = L"";
    HMODULE m = module();
    if (!m || !GetModuleFileNameW(m, path, 1024)) return L"";
    std::wstring p = path;
    return p.substr(0, p.find_last_of(L"\\/") + 1);
}

inline std::string readFile(const std::wstring& path, size_t most) {
    std::string t;
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"rb") || !f) return t;
    t.resize(most);
    t.resize(fread(&t[0], 1, most, f));
    fclose(f);
    return t;
}

// A yes-or-no setting of vi_radio.toml. The last line wins, as in the mod.
inline bool setting(const std::string& toml, const std::string& key, bool on) {
    for (size_t at = 0; at < toml.size();) {
        size_t end = toml.find('\n', at);
        if (end == std::string::npos) end = toml.size();
        std::string l;
        for (size_t i = at; i < end && toml[i] != '#'; ++i)
            if (static_cast<unsigned char>(toml[i]) > ' ') l += toml[i];
        if (l == key + "=false") on = false;
        if (l == key + "=true") on = true;
        at = end + 1;
    }
    return on;
}

// With D-pad Left held the mod takes B as the next song and X as the previous one, read from the controller itself.
inline bool skips() {
    static int on = -1;  // the mod reads its settings once, as the game starts
    if (on < 0 && module()) on = setting(readFile(folder() + L"vi_radio.toml", 1 << 16), "controller_skip", true);
    return on == 1;
}

// album_art: the station shows the cover of its song instead of the icon. On the game's own wheel the mod does that.
inline bool covers() {
    static int on = -1;
    if (on < 0 && module()) on = setting(readFile(folder() + L"vi_radio.toml", 1 << 16), "album_art", false);
    return on == 1;
}

// A PNG kept in a module: the mod's built-in icon. Empty: none.
inline std::string pngIn(const unsigned char* p, size_t n) {
    static const char mark[] = "\x89PNG\r\n\x1a\n";
    for (size_t i = 0; i + 33 < n; ++i) {
        if (p[i] != 0x89 || memcmp(p + i, mark, 8) != 0) continue;
        size_t at = i + 8;
        while (at + 12 <= n) {
            const size_t len = static_cast<size_t>(p[at]) << 24 | p[at + 1] << 16 | p[at + 2] << 8 | p[at + 3];
            if (len > n - at - 12) break;
            const bool end = memcmp(p + at + 4, "IEND", 4) == 0;
            at += 12 + len;
            if (end) return std::string(reinterpret_cast<const char*>(p + i), at - i);
        }
    }
    return "";
}

inline std::string builtInIcon() {
    auto base = reinterpret_cast<const unsigned char*>(module());
    if (!base) return "";
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i)
        if (memcmp(s[i].Name, ".rdata", 7) == 0) return pngIn(base + s[i].VirtualAddress, s[i].Misc.VirtualSize);
    return "";
}

constexpr int kIcon = 256;

// The middle square of a picture file (PNG, JPEG) as 256 x 256 RGBA. Empty: it can't be read.
inline std::string picturePixels(const std::string& png) {
    using namespace Gdiplus;
    std::string out;
    ULONG_PTR token = 0;
    GdiplusStartupInput in;
    if (GdiplusStartup(&token, &in, nullptr) != Ok) return out;
    IStream* stream = nullptr;
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, png.size());
    if (mem) {
        if (void* p = GlobalLock(mem)) {
            memcpy(p, png.data(), png.size());
            GlobalUnlock(mem);
        }
        if (CreateStreamOnHGlobal(mem, TRUE, &stream) != S_OK) GlobalFree(mem), stream = nullptr;
    }
    if (stream) {
        {
            Bitmap from(stream), to(kIcon, kIcon, PixelFormat32bppARGB);
            Graphics g(&to);
            g.SetCompositingMode(CompositingModeSourceCopy);
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);
            BitmapData d;
            Rect all(0, 0, kIcon, kIcon);
            const int w = static_cast<int>(from.GetWidth()), h = static_cast<int>(from.GetHeight()), side = (std::min)(w, h);
            ImageAttributes edges;
            edges.SetWrapMode(WrapModeTileFlipXY);  // or the outermost pixels are mixed with nothing
            if (from.GetLastStatus() == Ok && side > 0 &&
                g.DrawImage(&from, all, (w - side) / 2, (h - side) / 2, side, side, UnitPixel, &edges) == Ok && to.LockBits(&all, ImageLockModeRead, PixelFormat32bppARGB, &d) == Ok) {
                for (int y = 0; y < kIcon; ++y) {
                    auto row = reinterpret_cast<const uint32_t*>(static_cast<const BYTE*>(d.Scan0) + static_cast<ptrdiff_t>(y) * d.Stride);
                    for (int x = 0; x < kIcon; ++x)
                        for (int shift : {16, 8, 0, 24}) out += static_cast<char>(row[x] >> shift);
                }
                to.UnlockBits(&d);
            }
        }
        stream->Release();
    }
    GdiplusShutdown(token);
    return out;
}

// The icon cut to the wheel's shape, as the other logos are: a circle, or a square with their rounded corners.
inline bool writeIcon(const std::string& path, const std::string& rgba, bool round, bool color) {
    if (rgba.size() != static_cast<size_t>(kIcon) * kIcon * 4) return false;
    const float half = kIcon / 2.0f, corner = round ? half : half * 14 / 72;
    std::string raw;
    raw.reserve(rgba.size() + kIcon);
    for (int y = 0; y < kIcon; ++y) {
        raw += '\0';
        for (int x = 0; x < kIcon; ++x) {
            const float u = std::fabs(x + 0.5f - half) - (half - corner), v = std::fabs(y + 0.5f - half) - (half - corner);
            const float a = (std::max)(u, 0.0f), b = (std::max)(v, 0.0f);
            const float dist = std::sqrt(a * a + b * b) + (std::min)((std::max)(u, v), 0.0f) - corner;
            auto p = reinterpret_cast<const unsigned char*>(rgba.data()) + 4 * (static_cast<size_t>(y) * kIcon + x);
            const int grey = (p[0] * 54 + p[1] * 183 + p[2] * 19) >> 8;
            for (int k = 0; k < 3; ++k) raw += static_cast<char>(color ? p[k] : grey);
            raw += static_cast<char>(static_cast<int>(p[3] * edge(dist) + 0.5f));
        }
    }
    return writePng(path, kIcon, raw);
}

// The station's icon as a file for the wheel, made once from the mod's own: icon_rgba.bin beside it, which is the
// player's, or the one built in. Empty: none.
inline std::string icon(const std::string& dir, bool round, bool color) {
    static std::string rgba;
    static bool tried = false;
    if (!tried && module()) {
        tried = true;
        rgba = readFile(folder() + L"icon_rgba.bin", static_cast<size_t>(kIcon) * kIcon * 4 + 1);
        if (rgba.size() != static_cast<size_t>(kIcon) * kIcon * 4) rgba = picturePixels(builtInIcon());
    }
    if (rgba.empty()) return "";
    char name[64];
    snprintf(name, sizeof name, "spotify_%s_%08X.png", round ? color ? "round" : "round_bw" : color ? "square" : "square_bw", pngCrc(rgba));
    const std::string path = dir + name;
    return GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES || writeIcon(path, rgba, round, color) ? path : "";
}

}  // namespace spotify
