// The station and podcast logos, read from the game's texture file (gametex.h) and cut to the wheel's four sets: round and
// square, each in colour and in two tones. It does what these scripts do, step for step: tools/cut_logos.py,
// cut_podcasts.py and two_tone_logos.py with two_tone_recipes.py. A change to one belongs in the other too.
#include "gamelogos.h"

#include <windows.h>
#include <objidl.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <functional>
#include <memory>
#include <set>
#include <vector>

#include <gdiplus.h>

#include "gametex.h"
#include "ring.h"

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "ole32.lib")

namespace gamelogos {
namespace {

using gametex::Bytes;

std::string g_dir, g_game;
HANDLE g_thread, g_end;
std::atomic<int> g_written{0};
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
bool ending() { return WaitForSingleObject(g_end, 0) == WAIT_OBJECT_0; }

// ---- where each logo is ------------------------------------------------------------------------------------------

struct Logo {
    uint32_t key;    // the station's name hash, or the podcast's number
    uint64_t at;     // in ttdb_ui.ttpf; 0: packed in a way this can't unpack
    uint32_t size;   // packed
    uint32_t bytes;  // unpacked: 32768 BC1, 65536 BC7
    uint32_t crc;    // of the unpacked bytes: another version of the game is left alone
    float fit;       // the square logo's side on the round badge
    float right, down;  // art that looks off centre there, moved by these parts of the badge
    float nudgeX, nudgeY;  // the same, after the art was centred
};
// build 1.0.2.1
constexpr Logo kLogo[] = {
    {0xF3992334, 0x0211DE700, 22242, 65536, 0xB56841AF, 0.76f, -0.02f, 0.02f, 0, 0.025f},  // Afro Bank FM
    {0xF2082835, 0x02DC91A00, 4913, 32768, 0xAB0F2320, 0.90f, 0.02f, 0.01f, 0, 0.025f},    // Back Country Radio
    {0x5869FB39, 0x020123000, 7519, 32768, 0x46A45D92, 0.80f, 0, 0, 0, 0.025f},            // The Chamber
    {0xE3D4F136, 0x0060C9B00, 3356, 32768, 0x0C004557, 0.80f, 0, 0, 0, 0},                 // Circoloco
    {0xA9A65866, 0x003346300, 11115, 32768, 0x01393900, 0.80f, 0, 0, 0, 0},                // Cocoteo
    {0xCBC02B72, 0x0093B3900, 4881, 32768, 0x62A212A1, 0.80f, 0, 0, 0, 0.025f},            // Dirty South Classics
    {0x6C585BEC, 0x025BA8300, 6097, 32768, 0xDE7182B2, 0.80f, 0, 0, 0, 0},                 // Emotion
    {0x89290E4E, 0x00C64B000, 5855, 32768, 0xE41E7E4E, 0.80f, 0, 0, 0, 0},                 // Flash FM
    {0xBD3EE99F, 0x008E5E900, 36224, 65536, 0x5E021985, 0.80f, 0, 0, 0, 0},                // Gloriana
    {0xBD4F1E73, 0x031F28100, 6336, 32768, 0x5E4593F6, 0.80f, 0, 0, 0, 0},                 // Honey
    {0xEF31C3E4, 0x02B810500, 6022, 32768, 0xDED66900, 0.88f, 0, 0, 0, 0},                 // Kaleidoscope
    {0x0D1D1DEF, 0x024367000, 4466, 32768, 0x579FD48A, 0.80f, 0, 0, 0, 0.025f},            // Leonida Jazz Radio
    {0x1E46DD6F, 0x003A4E600, 16058, 32768, 0xB22038DD, 0.80f, 0, 0, 0, 0},                // La Ola
    {0x2D31AB60, 0x026CCA000, 9835, 32768, 0xD2C3F6A8, 0.88f, 0, 0, 0, 0},                 // Radio ON-U
    {0xCBECB4F9, 0x00336FA00, 36784, 65536, 0x80AEB6D1, 1.00f, 0, 0, 0, 0},                // Stockyard
    {0x52D5C2C4, 0x01DC83900, 2108, 32768, 0xDBBCECAF, 0.80f, 0, 0, 0, 0},                 // Symphony FM
    {0xCBCA9AA8, 0x004885B00, 2443, 32768, 0x75BEF47E, 0.80f, 0, 0, 0, 0},                 // Wipe
    {0xFD094486, 0x00DE2B600, 55167, 65536, 0x47C237F2, 0.96f, 0, 0, 0, 0},                // Thrillbilly
    {0x914C61B6, 0, 0, 0, 0, 0.74f, 0, 0.035f, 0, 0.035f},                                 // The Vault Radio
    {0xA7E557A1, 0x02A53B900, 3729, 32768, 0x1ABCB7A7, 0.80f, 0, 0, 0, 0},                 // VCRR
    {0xF7AA5DA0, 0x025B6F200, 28342, 65536, 0xFCA3013A, 0.80f, -0.035f, 0, -0.025f, 0},    // Vice City FM
    {0xC93A6878, 0x002404C00, 7910, 32768, 0x800FA991, 0.80f, 0, 0, 0, 0.025f},            // V-Rock
    {0x8AA15692, 0x006342500, 5850, 32768, 0xAA3F9C36, 0.80f, 0, 0, 0, 0},                 // WKTT
    {0xACBC6409, 0x00D617800, 3134, 32768, 0x0AC9CE32, 0.88f, 0, 0, 0, 0},                 // Worldwide FM
    {10, 0x02F266000, 12218, 32768, 0x150C5A5B, 1.04f, 0, 0, 0, 0},                        // Drunk Kings
    {11, 0x0291D3000, 61949, 65536, 0xAFE0206D, 0.80f, 0, 0, 0, 0},                        // Vice City True Stories
    {12, 0x007FE6300, 57814, 65536, 0x95AA5BB0, 0.86f, -0.05f, -0.04f, 0, 0},              // Final Act
    {13, 0x01CB01000, 60982, 65536, 0x1B0FF608, 0.75f, 0, 0.035f, 0, 0},                   // Safe Trap
    {14, 0x00D4F7000, 55179, 65536, 0xD7FEFEE7, 0.78f, 0, 0, 0, 0},                        // Fuck Marry Murder
    {24, 0x0034FD000, 47949, 65536, 0xB9CE6899, 0.80f, 0, 0.02f, 0, 0},                    // The Sniper of La Perle
};
bool podcast(const Logo& l) { return l.key < 100; }
std::string fileOf(const Logo& l) {
    char name[24];
    snprintf(name, sizeof name, podcast(l) ? "pod_%u.png" : "%08x.png", l.key);
    return name;
}

// ---- the game's folder -------------------------------------------------------------------------------------------

constexpr wchar_t kTextures[] = L"data\\ttdb\\ui\\ttdb_ui.ttpf";

std::wstring wide(const std::string& s) {
    std::wstring w(static_cast<size_t>(MultiByteToWideChar(CP_ACP, 0, s.data(), static_cast<int>(s.size()), nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_ACP, 0, s.data(), static_cast<int>(s.size()), w.data(), static_cast<int>(w.size()));
    return w;
}

// The texture file in this folder or one around it. seen: folders already looked in.
std::wstring texturesAround(std::wstring folder, std::set<std::wstring>* seen) {
    while (!folder.empty()) {
        if (folder.back() == L'\\' || folder.back() == L'/') {
            folder.pop_back();
            continue;
        }
        if (!seen->insert(folder).second) return L"";
        const std::wstring file = folder + L"\\" + kTextures;
        if (GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES) return file;
        const size_t cut = folder.find_last_of(L"\\/");
        if (cut == std::wstring::npos) break;
        folder.resize(cut);
    }
    return L"";
}

// The game runs inside the launcher's program, which has the game's big files open: their paths say where it is. Only
// handles opened to read a file are looked at, as asking about a pipe can wait for ever.
std::wstring openTextures(std::set<std::wstring>* seen) {
    struct Entry {
        HANDLE handle;
        ULONG_PTR handles, pointers;
        ULONG access, type, attributes, reserved;
    };
    struct List {
        ULONG_PTR count, reserved;
        Entry entry[1];
    };
    using Query = LONG(NTAPI*)(HANDLE, int, void*, ULONG, ULONG*);
    static const auto query = reinterpret_cast<Query>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess"));
    if (!query) return L"";
    std::vector<ULONG_PTR> buf(1 << 15);
    for (int tries = 0;; ++tries) {
        ULONG need = 0;
        const LONG r = query(GetCurrentProcess(), 51, buf.data(), static_cast<ULONG>(buf.size() * sizeof buf[0]), &need);  // the process's handles
        if (r >= 0) break;
        if (r != static_cast<LONG>(0xC0000004) || tries == 8) return L"";
        buf.resize((std::max)(buf.size() * 2, need / sizeof buf[0] + 4096));
    }
    const auto list = reinterpret_cast<const List*>(buf.data());
    for (ULONG_PTR i = 0; i < list->count && !ending(); ++i) {
        const Entry& e = list->entry[i];
        if ((e.access & 0x187) != 0x081 || GetFileType(e.handle) != FILE_TYPE_DISK) continue;
        wchar_t path[1024];
        const DWORD n = GetFinalPathNameByHandleW(e.handle, path, 1024, 0);
        if (!n || n >= 1024) continue;
        std::wstring at(path, n);
        if (at.rfind(L"\\\\?\\UNC\\", 0) == 0) at = L"\\\\" + at.substr(8);
        else if (at.rfind(L"\\\\?\\", 0) == 0) at.erase(0, 4);
        const std::wstring found = texturesAround(at.substr(0, at.find_last_of(L'\\')), seen);
        if (!found.empty()) return found;
    }
    return L"";
}

std::wstring findTextures() {
    std::set<std::wstring> seen;
    if (!g_game.empty()) {
        const std::wstring found = texturesAround(wide(g_game), &seen);
        if (!found.empty()) return found;
    }
    std::wstring found = openTextures(&seen);
    if (!found.empty()) return found;
    wchar_t path[1024];
    for (int i = 0; i < 2; ++i) {  // beside the launcher's program, or where it was started
        const DWORD n = i ? GetCurrentDirectoryW(1024, path) : GetModuleFileNameW(nullptr, path, 1024);
        if (!n || n >= 1024) continue;
        found = texturesAround(path, &seen);
        if (!found.empty()) return found;
    }
    return L"";
}

// ---- pictures ----------------------------------------------------------------------------------------------------

struct Pic {
    int w = 0, h = 0, n = 3;  // n: values a pixel
    std::vector<float> v;     // 0..255
    Pic() = default;
    Pic(int w_, int h_, int n_) : w(w_), h(h_), n(n_), v(static_cast<size_t>(w_) * h_ * n_) {}
    float* at(int x, int y) { return &v[(static_cast<size_t>(y) * w + x) * n]; }
    const float* at(int x, int y) const { return &v[(static_cast<size_t>(y) * w + x) * n]; }
};
float level(float v) { return std::floor((std::min)((std::max)(v, 0.0f), 255.0f) + 0.5f); }

float lanczos(float x) {
    x = std::fabs(x);
    if (x < 1e-6f) return 1;
    if (x >= 3) return 0;
    const float p = 3.14159265f * x;
    return 3 * std::sin(p) * std::sin(p / 3) / (p * p);
}
float cubic(float x) {
    x = std::fabs(x);
    return x < 1 ? (1.5f * x - 2.5f) * x * x + 1 : x < 2 ? ((-0.5f * x + 2.5f) * x - 4) * x + 2 : 0;
}

// To another size, as Pillow does it: each new pixel is a weighted sum of the old ones under it.
Pic resize(const Pic& from, int w, int h, float (*filter)(float), float reach) {
    struct Span {
        int first;
        std::vector<float> weight;
    };
    const auto spans = [&](int in, int out) {
        std::vector<Span> all(out);
        const float scale = static_cast<float>(in) / out, wide = (std::max)(scale, 1.0f), r = reach * wide;
        for (int i = 0; i < out; ++i) {
            const float c = (i + 0.5f) * scale;
            const int a = (std::max)(static_cast<int>(c - r + 0.5f), 0), b = (std::min)(static_cast<int>(c + r + 0.5f), in);
            all[i].first = a;
            float sum = 0;
            for (int k = a; k < b; ++k) all[i].weight.push_back(filter((k + 0.5f - c) / wide)), sum += all[i].weight.back();
            for (float& v : all[i].weight) v /= sum;
        }
        return all;
    };
    const int n = from.n;
    Pic mid(w, from.h, n), to(w, h, n);
    const auto across = spans(from.w, w), down = spans(from.h, h);
    for (int y = 0; y < from.h; ++y)
        for (int x = 0; x < w; ++x)
            for (int k = 0; k < n; ++k) {
                float sum = 0;
                const float* p = from.at(across[x].first, y) + k;
                for (float f : across[x].weight) sum += f * *p, p += n;
                mid.at(x, y)[k] = level(sum);
            }
    std::vector<float> row(static_cast<size_t>(w) * n);
    for (int y = 0; y < h; ++y) {
        std::fill(row.begin(), row.end(), 0.0f);
        int from_y = down[y].first;
        for (float f : down[y].weight) {
            const float* p = mid.at(0, from_y++);
            for (size_t i = 0; i < row.size(); ++i) row[i] += f * p[i];
        }
        float* q = to.at(0, y);
        for (size_t i = 0; i < row.size(); ++i) q[i] = level(row[i]);
    }
    return to;
}
Pic smooth(const Pic& from, int n) { return resize(from, n, n, lanczos, 3); }

void blur(Pic* p, float radius) {
    const int r = static_cast<int>(radius * 3 + 1);
    std::vector<float> weight(2 * r + 1);
    float sum = 0;
    for (int i = -r; i <= r; ++i) sum += weight[i + r] = std::exp(-0.5f * i * i / (radius * radius));
    for (float& v : weight) v /= sum;
    const int n = p->n;
    std::vector<float> line, out;
    line.resize(static_cast<size_t>(p->w + 2 * r) * n);
    for (int y = 0; y < p->h; ++y) {
        for (int x = -r; x < p->w + r; ++x)
            for (int k = 0; k < n; ++k) line[static_cast<size_t>(x + r) * n + k] = p->at((std::min)((std::max)(x, 0), p->w - 1), y)[k];
        for (int x = 0; x < p->w; ++x)
            for (int k = 0; k < n; ++k) {
                float v = 0;
                const float* q = &line[static_cast<size_t>(x) * n + k];
                for (float f : weight) v += f * *q, q += n;
                p->at(x, y)[k] = v;
            }
    }
    const Pic from = *p;
    const size_t row = static_cast<size_t>(p->w) * n;
    for (int y = 0; y < p->h; ++y) {
        float* q = p->at(0, y);
        std::fill(q, q + row, 0.0f);
        for (int i = -r; i <= r; ++i) {
            const float* s = from.at(0, (std::min)((std::max)(y + i, 0), p->h - 1));
            const float f = weight[i + r];
            for (size_t k = 0; k < row; ++k) q[k] += f * s[k];
        }
    }
}

// How much of pixel (x, y) the badge covers: a circle that leaves `rim` pixels free, or a square with rounded corners.
float cover(int x, int y, int n, bool round, float rim) {
    const float half = n / 2.0f;
    if (round) return edge(std::hypot(x + 0.5f - half, y + 0.5f - half) - (half - rim));
    const float corner = static_cast<float>((n * 4 - 1) / 9) / 4;
    const float u = std::fabs(x + 0.5f - half) - (half - corner), v = std::fabs(y + 0.5f - half) - (half - corner);
    return edge(std::hypot((std::max)(u, 0.0f), (std::max)(v, 0.0f)) + (std::min)((std::max)(u, v), 0.0f) - corner);
}

const CLSID kPng = {0x557CF406, 0x1A04, 0x11D3, {0x9A, 0x73, 0x00, 0x00, 0xF8, 0x1E, 0xF3, 0x2E}};

// Written under another name first: the wheel looks for the file all the while. A file that is there stays.
bool save(const std::string& set, const std::string& file, const Pic& p, bool round, float rim) {
    using namespace Gdiplus;
    Bitmap bmp(p.w, p.h, PixelFormat32bppARGB);
    BitmapData d;
    Rect all(0, 0, p.w, p.h);
    if (bmp.LockBits(&all, ImageLockModeWrite, PixelFormat32bppARGB, &d) != Ok) return false;
    for (int y = 0; y < p.h; ++y) {
        auto row = reinterpret_cast<uint32_t*>(static_cast<BYTE*>(d.Scan0) + static_cast<ptrdiff_t>(y) * d.Stride);
        for (int x = 0; x < p.w; ++x) {
            const float* c = p.at(x, y);
            row[x] = static_cast<uint32_t>(cover(x, y, p.w, round, rim) * 255 + 0.5f) << 24;
            for (int k = 0; k < 3; ++k) row[x] |= static_cast<uint32_t>(level(c[p.n == 3 ? k : 0])) << (16 - 8 * k);
        }
    }
    bmp.UnlockBits(&d);
    const std::wstring to = wide(g_dir + "logos\\" + set + "\\" + file), part = to + L".part";
    if (bmp.Save(part.c_str(), &kPng, nullptr) != Ok || !MoveFileW(part.c_str(), to.c_str())) {
        DeleteFileW(part.c_str());
        return false;
    }
    ++g_written;
    return true;
}
bool missing(const std::string& set, const std::string& file) {
    return GetFileAttributesA((g_dir + "logos\\" + set + "\\" + file).c_str()) == INVALID_FILE_ATTRIBUTES;
}

// ---- two tones ---------------------------------------------------------------------------------------------------

using Mask = std::vector<uint8_t>;

// What the two-tone copy did with the art on the round badge: grown by `grow` about (cx, cy).
struct Fit {
    double grow = 1, cx = 0.5, cy = 0.5;
};

// One logo at four times its size, for the rules that say which of its pixels are white. Those are the ones in
// tools/two_tone_recipes.py, where each is explained.
class TwoTone {
public:
    // cut: the logo as it is on its badge, 256 or 320 pixels
    TwoTone(const Pic& cut, const Logo& logo, bool round, float rim)
        : l_(logo), round_(round), N_(cut.w), W_(cut.w * K), big_(resize(cut, W_, W_, cubic, 2)), inside_(size()) {
        if (round) fit_ = l_.fit, dx_ = l_.right, dy_ = l_.down;
        // the pixels all the way inside the badge
        Pic alpha(N_, N_, 1);
        for (int y = 0; y < N_; ++y)
            for (int x = 0; x < N_; ++x) *alpha.at(x, y) = std::floor(cover(x, y, N_, round, rim) * 255 + 0.5f);
        alpha = resize(alpha, W_, W_, cubic, 2);
        for (size_t i = 0; i < size(); ++i) inside_[i] = alpha.v[i] > 250;
    }

    Pic run(Fit* fit) {
        Mask white = rule();
        // where a pixel of the result comes from: x / k + mx
        double k = 1, mx = 0, my = 0;
        if (round_ && !podcast(l_)) {
            centre(white, fit);
            k = fit->grow;
            mx = fit->cx * W_ - W_ / 2.0 / k;
            my = fit->cy * W_ - W_ / 2.0 / k;
            // the nudge, and Vault's bit more
            const double g = l_.key == 0x914C61B6 ? 1.07 : 1, half = W_ / 2.0;
            mx += (half - (half + static_cast<double>(l_.nudgeX) * W_) / g) / k;
            my += (half - (half + static_cast<double>(l_.nudgeY) * W_) / g) / k;
            k *= g;
            fit->grow = k;
        }
        if (k != 1 || std::fabs(mx) > 1e-6 || std::fabs(my) > 1e-6) white = moved(white, k, mx, my);
        white = most(white, 3);  // specks out
        Pic out(W_, W_, 1);
        for (size_t i = 0; i < size(); ++i) out.v[i] = white[i] ? 255.0f : 0.0f;
        blur(&out, K * 0.45f);
        return smooth(out, N_);
    }

private:
    static constexpr int K = 4;
    struct Px {
        float r, g, b, L, S, M, H, u, v;
        bool hue(float a, float c) const { return a <= c ? H >= a && H <= c : H >= a || H <= c; }
        bool box(float x0, float y0, float x1, float y1) const { return u >= x0 && u <= x1 && v >= y0 && v <= y1; }
    };
    size_t size() const { return static_cast<size_t>(W_) * W_; }

    Px px(int x, int y) const {
        const float* c = big_.at(x, y);
        Px p;
        p.r = c[0] / 255, p.g = c[1] / 255, p.b = c[2] / 255;
        p.L = 0.299f * p.r + 0.587f * p.g + 0.114f * p.b;
        p.M = (std::max)({p.r, p.g, p.b});
        p.S = p.M - (std::min)({p.r, p.g, p.b});
        const float d = p.S + 1e-6f;
        p.H = 60 * (p.M == p.r ? (p.g - p.b) / d + (p.g < p.b ? 6 : 0) : p.M == p.g ? (p.b - p.r) / d + 2 : (p.r - p.g) / d + 4);
        p.u = (static_cast<float>(x) / W_ - 0.5f - dx_) / fit_ + 0.5f;
        p.v = (static_cast<float>(y) / W_ - 0.5f - dy_) / fit_ + 0.5f;
        return p;
    }
    template <class F>
    Mask where(F f) const {
        Mask m(size());
        for (int y = 0, i = 0; y < W_; ++y)
            for (int x = 0; x < W_; ++x, ++i) m[i] = f(px(x, y), static_cast<size_t>(i));
        return m;
    }

    // The brightness that parts light and dark best (Otsu).
    float split() const {
        double count[256] = {}, n = 0, all = 0;
        for (int y = 0, i = 0; y < W_; ++y)
            for (int x = 0; x < W_; ++x, ++i)
                if (inside_[i]) {
                    const int bin = (std::min)(static_cast<int>(px(x, y).L * 256), 255);
                    ++count[bin], ++n, all += bin;
                }
        double under = 0, sum = 0, best = -1;
        int cut = 0;
        for (int i = 0; i < 255; ++i) {
            under += count[i] / n, sum += count[i] * i / n;
            const double d = all / n * under - sum, score = d * d / (under * (1 - under) + 1e-9);
            if (i > 0 && score > best) best = score, cut = i;
        }
        return (cut + 0.5f) / 256;
    }

    // The part of `open` that reaches this point of the square logo; nothing if that is more than `limit` of the
    // picture: then the outline around it has a gap.
    Mask fill(const Mask& wall, float pu, float pv, float limit) const {
        const int x0 = static_cast<int>(((pu - 0.5f) * fit_ + 0.5f + dx_) * W_), y0 = static_cast<int>(((pv - 0.5f) * fit_ + 0.5f + dy_) * W_);
        Mask got(size());
        if (x0 < 0 || y0 < 0 || x0 >= W_ || y0 >= W_ || wall[static_cast<size_t>(y0) * W_ + x0]) return got;
        std::vector<int> todo{y0 * W_ + x0};
        got[todo[0]] = 1;
        size_t n = 0;
        while (!todo.empty()) {
            const int i = todo.back(), x = i % W_, y = i / W_;
            todo.pop_back();
            ++n;
            const auto go = [&](bool in, int j) {
                if (in && !wall[j] && !got[j]) got[j] = 1, todo.push_back(j);
            };
            go(x > 0, i - 1), go(x < W_ - 1, i + 1), go(y > 0, i - W_), go(y < W_ - 1, i + W_);
        }
        if (n > limit * size()) std::fill(got.begin(), got.end(), uint8_t(0));
        return got;
    }

    // For each pixel, whether over `share` of the box of r pixels around it is set.
    Mask around(const Mask& m, int r, float share) const {
        std::vector<int> sums(static_cast<size_t>(W_ + 1) * (W_ + 1));
        const auto sum = [&](int x, int y) -> int& { return sums[static_cast<size_t>(y) * (W_ + 1) + x]; };
        for (int y = 0; y < W_; ++y)
            for (int x = 0, row = 0; x < W_; ++x) sum(x + 1, y + 1) = sum(x + 1, y) + (row += m[static_cast<size_t>(y) * W_ + x]);
        Mask out(size());
        for (int y = 0, i = 0; y < W_; ++y)
            for (int x = 0; x < W_; ++x, ++i) {
                const int x0 = (std::max)(x - r, 0), y0 = (std::max)(y - r, 0), x1 = (std::min)(x + r + 1, W_), y1 = (std::min)(y + r + 1, W_);
                out[i] = static_cast<float>(sum(x1, y1) - sum(x0, y1) - sum(x1, y0) + sum(x0, y0)) > share * ((x1 - x0) * (y1 - y0));
            }
        return out;
    }
    Mask most(const Mask& m, int r) const { return around(m, r, 0.5f); }
    Mask grown(const Mask& m, float part) const { return around(m, static_cast<int>(part * W_ * fit_), 0); }

    // How far inside the triangle a point is (below zero outside), its corners given clockwise on screen.
    static float tri(const Px& p, const float (&c)[3][2]) {
        float d = 1e9f;
        for (int i = 0; i < 3; ++i) {
            const float x0 = c[i][0], y0 = c[i][1], x1 = c[(i + 1) % 3][0], y1 = c[(i + 1) % 3][1];
            d = (std::min)(d, ((x1 - x0) * (p.v - y0) - (y1 - y0) * (p.u - x0)) / std::hypot(x1 - x0, y1 - y0));
        }
        return d;
    }

    Mask rule() const {
        const float light = split();
        switch (l_.key) {
        case 0x2D31AB60: return where([](const Px& p, size_t) { return p.S < 0.25f && p.L > 0.55f; });
        case 0x6C585BEC: {
            const Mask wall = where([](const Px& p, size_t) { return p.M < 0.4f; });
            const Mask a = fill(wall, 0.207f, 0.5f, 0.1f), b = fill(wall, 0.387f, 0.5f, 0.1f);
            return where([&](const Px& p, size_t i) { return (p.S < 0.3f && p.L > 0.75f) || a[i] || b[i]; });
        }
        case 0xA9A65866:
            return where([](const Px& p, size_t) { return p.L > 0.80f || (p.hue(8, 48) && p.L > 0.2f && p.S > 0.15f) || (p.hue(140, 200) && p.S > 0.2f); });
        case 0xFD094486:
            return where([](const Px& p, size_t) {
                return p.box(0, 0.26f, 1, 0.70f) && ((p.S < 0.40f && p.L > 0.65f) || (p.hue(350, 14) && p.S > 0.5f && p.L > 0.3f));
            });
        case 11: return where([=](const Px& p, size_t) { return p.box(0, 0, 1, 1) && p.L < light; });
        case 12: return where([](const Px& p, size_t) { return p.box(0, 0, 1, 1) && p.L > 0.5f; });
        case 14:
            return where([](const Px& p, size_t) {
                return p.box(0, 0, 1, 1) && ((p.S > 0.3f && p.hue(300, 350)) || (p.box(0.2f, 0.02f, 1, 0.45f) && p.L > 0.93f));
            });
        case 24: return where([](const Px& p, size_t) { return p.box(0, 0, 1, 1) && p.M > 0.45f; });
        case 0xC93A6878: {
            const Mask art = where([](const Px& p, size_t) { return p.L > 0.2f && !(p.hue(345, 10) && p.S > 0.38f && p.L < 0.5f); });
            const Mask near_art = grown(most(art, 5), 0.03f);
            static const float v[3][2] = {{0.10f, 0.215f}, {0.90f, 0.215f}, {0.498f, 0.95f}};
            return where([&](const Px& p, size_t i) {
                const float d = tri(p, v);
                return art[i] || (p.M < 0.3f && d > -0.01f && d < 0.05f && !near_art[i]);
            });
        }
        case 0xF7AA5DA0: return viceCity();
        }
        Mask m = where([=](const Px& p, size_t) { return p.L > light; });
        size_t in = 0, on = 0;
        for (size_t i = 0; i < size(); ++i) in += inside_[i], on += inside_[i] && m[i];
        if (on * 2 > in)
            for (uint8_t& b : m) b = !b;
        return m;
    }
    Mask viceCity() const {
        const auto blue = [](const Px& p) { return p.hue(180, 225) && p.S > 0.4f; };
        const Mask shadow = where([&](const Px& p, size_t) { return p.L < 0.25f || blue(p); });
        const Mask wall = where([&](const Px& p, size_t i) { return shadow[i] || (p.S < 0.25f && p.L > 0.75f); });
        Mask art;
        for (float seal : {0.0f, 0.004f, 0.008f, 0.012f}) {
            const Mask w = seal > 0 ? grown(wall, seal) : wall;
            Mask back(size());
            for (const auto& at : {std::pair<float, float>{0.03f, 0.03f}, {0.03f, 0.97f}, {0.97f, 0.5f}}) {
                const Mask one = fill(w, at.first, at.second, 1);
                for (size_t i = 0; i < size(); ++i) back[i] |= one[i];
            }
            if (seal > 0) back = grown(back, seal);
            art.assign(size(), 0);
            size_t n = 0;
            for (size_t i = 0; i < size(); ++i) n += art[i] = !shadow[i] && !back[i];
            if (n > (round_ ? 0.15 : 0.24) * size()) break;  // else the background got into the letters
        }
        const Mask near_art = grown(most(art, 5), 0.025f);
        static const float t[3][2] = {{0.755f, 0.055f}, {0.92f, 0.955f}, {0.07f, 0.615f}};
        return where([&](const Px& p, size_t i) {
            const float d = tri(p, t);
            return art[i] || (blue(p) && d > 0 && d < 0.035f && !near_art[i]);
        });
    }

    // Art that stands clear of the rim is centred, and grown to fill the badge.
    void centre(const Mask& white, Fit* fit) const {
        std::vector<size_t> across(W_), down(W_);
        std::vector<std::pair<int, int>> on;
        size_t rim = 0;
        for (int y = 0, i = 0; y < W_; ++y)
            for (int x = 0; x < W_; ++x, ++i)
                if (white[i] && inside_[i]) {
                    ++across[x], ++down[y];
                    on.push_back({x, y});
                    rim += std::hypot(x - W_ / 2.0, y - W_ / 2.0) > 0.93 * W_ / 2;
                }
        if (on.empty() || rim >= 0.004 * on.size()) return;
        const auto part = [&](const std::vector<size_t>& count, double p) {
            size_t left = static_cast<size_t>(p * (on.size() - 1));
            int i = 0;
            while (left >= count[i]) left -= count[i++];
            return i;
        };
        const double cx = (part(across, 0.003) + part(across, 0.997)) / 2.0, cy = (part(down, 0.003) + part(down, 0.997)) / 2.0;
        std::vector<double> far_(on.size());
        for (size_t i = 0; i < on.size(); ++i) far_[i] = std::hypot(on[i].first - cx, on[i].second - cy);
        const auto nth = far_.begin() + static_cast<ptrdiff_t>(0.997 * (on.size() - 1));
        std::nth_element(far_.begin(), nth, far_.end());
        fit->grow = (std::min)(1.6, (std::max)(1.0, 0.92 * W_ / 2 / *nth));
        fit->cx = cx / W_;
        fit->cy = cy / W_;
    }
    Mask moved(const Mask& m, double k, double mx, double my) const {
        const auto at = [&](int x, int y) { return x >= 0 && y >= 0 && x < W_ && y < W_ && m[static_cast<size_t>(y) * W_ + x]; };
        Mask out(size());
        for (int y = 0, i = 0; y < W_; ++y)
            for (int x = 0; x < W_; ++x, ++i) {
                const double u = (x + 0.5) / k + mx - 0.5, v = (y + 0.5) / k + my - 0.5, fu = std::floor(u), fv = std::floor(v), a = u - fu, b = v - fv;
                const int x0 = static_cast<int>(fu), y0 = static_cast<int>(fv);
                out[i] = (at(x0, y0) * (1 - a) + at(x0 + 1, y0) * a) * (1 - b) + (at(x0, y0 + 1) * (1 - a) + at(x0 + 1, y0 + 1) * a) * b >= 0.5;
            }
        return out;
    }

    const Logo& l_;
    bool round_;
    int N_, W_;
    Pic big_;
    Mask inside_;
    float fit_ = 1, dx_ = 0, dy_ = 0;
};

// ---- the four sets -----------------------------------------------------------------------------------------------

// The square logo at n pixels on a round badge of N, its middle at (ax, ay), and its edge colours carried on to the rim;
// a pattern for a background is mirrored instead.
Pic stationBadge(const Pic& logo, int N, int n, int left, int top, bool mirrored) {
    const Pic art = smooth(logo, n);
    Pic out(N, N, 3);
    const int side = n - 4;  // without its outermost pixels
    const auto pick = [&](int i) {
        if (!mirrored) return (std::min)((std::max)(i, 0), side - 1);
        i = ((i % (2 * side)) + 2 * side) % (2 * side);
        return i < side ? i : 2 * side - 1 - i;
    };
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) memcpy(out.at(x, y), art.at(pick(x - left) + 2, pick(y - top) + 2), 3 * sizeof(float));
    return out;
}

// numpy's round, to the even one of two as near
int nearest(double v) { return static_cast<int>(std::nearbyint(v)); }

// The whole logo on a round badge, its edges melting into a blurred copy of itself.
Pic podcastBadge(const Pic& logo, const Logo& l, int N) {
    const int n = nearest(static_cast<double>(N) * l.fit), left = nearest((N - n) / 2.0 + l.right * N), top = nearest((N - n) / 2.0 + l.down * N);
    const Pic art = smooth(logo, n);
    const int room = static_cast<int>(N * 0.07f * 3 + 2);
    Pic back(N + 2 * room, N + 2 * room, 3);
    const auto pick = [&](int i) {
        if (n >= N) return i < 0 ? -1 - i : i >= n ? 2 * n - 1 - i : i;
        return (std::min)((std::max)(i < 0 ? -i : i >= n ? 2 * n - 2 - i : i, 0), n - 1);
    };
    for (int y = 0; y < back.h; ++y)
        for (int x = 0; x < back.w; ++x) memcpy(back.at(x, y), art.at(pick(x - room - left), pick(y - room - top)), 3 * sizeof(float));
    blur(&back, N * 0.07f);
    const float fade = static_cast<float>(nearest(N * 0.025));
    const auto ramp = [&](int i) {
        const float t = (std::min)(((std::min)(i, n - 1 - i) + 0.5f) / fade, 1.0f);
        return t * t * (3 - 2 * t);
    };
    Pic out(N, N, 3);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const int ax = x - left, ay = y - top;
            const float a = ax < 0 || ay < 0 || ax >= n || ay >= n ? 0 : ramp(ax) * ramp(ay);
            for (int k = 0; k < 3; ++k) out.at(x, y)[k] = back.at(x + room, y + room)[k] * (1 - a) + (a > 0 ? art.at(ax, ay)[k] * a : 0);
        }
    return out;
}

const char* const kSets[4] = {"round", "square", "round_bw", "square_bw"};

// Writes those of the logo's four files that aren't there. False: one couldn't be written.
bool make(const Logo& l, const Pic& logo) {
    const std::string file = fileOf(l);
    const int N = podcast(l) ? 320 : 256;
    const float rim = podcast(l) ? 1.0f : 0.5f;
    bool need[4], ok = true;
    for (int i = 0; i < 4; ++i) need[i] = missing(kSets[i], file);
    if (need[1] || need[3]) {
        const Pic cut = N == logo.w ? logo : smooth(logo, N);
        if (need[1]) ok &= save("square", file, cut, false, 0);
        if (need[3] && !ending()) ok &= save("square_bw", file, TwoTone(cut, l, false, 0).run(nullptr), false, 0);
    }
    if ((!need[0] && !need[2]) || ending()) return ok;
    if (podcast(l)) {
        const Pic badge = podcastBadge(logo, l, N);
        if (need[0]) ok &= save("round", file, badge, true, rim);
        if (need[2] && !ending()) ok &= save("round_bw", file, TwoTone(badge, l, true, rim).run(nullptr), true, rim);
        return ok;
    }
    const bool mirrored = l.key == 0xCBECB4F9;  // Stockyard, where carrying the edge colours on would smear it
    int n = nearest(static_cast<double>(N) * l.fit / 2) * 2;
    const int first = (N - n) / 2 + 2;
    Pic badge = stationBadge(logo, N, n, first + nearest(static_cast<double>(N) * l.right), first + nearest(static_cast<double>(N) * l.down), mirrored);
    Fit fit;
    const Pic tones = TwoTone(badge, l, true, rim).run(&fit);
    if (need[2]) ok &= save("round_bw", file, tones, true, rim);
    if (!need[0]) return ok;
    if (fit.grow != 1 || fit.cx != 0.5 || fit.cy != 0.5 || l.nudgeX != 0 || l.nudgeY != 0) {
        // the colour badge in the size and place the two-tone one got, so that nothing jumps between them
        const double ax = (0.5 + l.right - fit.cx) * fit.grow + 0.5 + l.nudgeX, ay = (0.5 + l.down - fit.cy) * fit.grow + 0.5 + l.nudgeY;
        n = nearest(N * static_cast<double>(l.fit) * fit.grow);
        const double half = (n - 4) / 2.0;
        badge = stationBadge(logo, N, n, N - nearest(N + half - ax * N), N - nearest(N + half - ay * N), mirrored);
    }
    return ok & save("round", file, badge, true, rim);
}

// The Vault Radio's logo is packed in Xbox's own way (BCPack), which this doesn't read: a plain badge with its name.
bool makeVault(const Logo& l) {
    using namespace Gdiplus;
    const std::string file = fileOf(l);
    constexpr int N = 256;
    bool ok = true;
    for (int i = 0; i < 4 && !ending(); ++i) {
        if (!missing(kSets[i], file)) continue;
        const bool round = i % 2 == 0, color = i < 2;
        Bitmap bmp(N, N, PixelFormat32bppARGB);
        {
            Graphics g(&bmp);
            g.SetTextRenderingHint(TextRenderingHintAntiAlias);
            g.Clear(color ? Color(255, 38, 30, 22) : Color(255, 0, 0, 0));
            FontFamily impact(L"Impact"), arial(L"Arial");
            const FontFamily& family = impact.IsAvailable() ? impact : arial;
            SolidBrush ink(color ? Color(255, 222, 178, 92) : Color(255, 255, 255, 255));
            StringFormat middle;
            middle.SetAlignment(StringAlignmentCenter);
            middle.SetLineAlignment(StringAlignmentCenter);
            const struct { const wchar_t* text; float size, y; } line[] = {{L"THE", 38, 58}, {L"VAULT", 92, 124}, {L"RADIO", 38, 192}};
            for (const auto& t : line) {
                Font font(&family, t.size, FontStyleRegular, UnitPixel);
                g.DrawString(t.text, -1, &font, RectF(0, t.y - 60, N, 120), &middle, &ink);
            }
        }
        Pic p(N, N, 3);
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                Color c;
                bmp.GetPixel(x, y, &c);
                p.at(x, y)[0] = c.GetR(), p.at(x, y)[1] = c.GetG(), p.at(x, y)[2] = c.GetB();
            }
        ok &= save(kSets[i], file, p, round, 0.5f);
    }
    return ok;
}

uint32_t crc(const Bytes& b) { return pngCrc(std::string(b.begin(), b.end())); }

void work() {
    std::vector<const Logo*> todo;
    for (const Logo& l : kLogo)
        for (const char* set : kSets)
            if (missing(set, fileOf(l))) {
                todo.push_back(&l);
                break;
            }
    if (todo.empty()) return;
    std::wstring path;
    for (int tries = 0; (path = findTextures()).empty(); ++tries) {
        if (tries == 0) say("logos: %d are missing, looking for the game's files", static_cast<int>(todo.size()));
        if (tries == 60) {
            say("logos: the game's data\\ttdb\\ui\\ttdb_ui.ttpf was not found, so stations without a logo show a number. Set "
                "GameFolder in RadioWheel.ini to the game's folder, the one that has data in it, and start the game again");
            return;
        }
        if (WaitForSingleObject(g_end, 5000) == WAIT_OBJECT_0) return;
    }
    char shown[MAX_PATH * 2] = "";
    WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1, shown, sizeof shown - 1, nullptr, nullptr);
    say("logos: making the %d that are missing from %.300s", static_cast<int>(todo.size()), shown);
    const HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        say("logos: that file can't be opened (error %lu)", GetLastError());
        return;
    }
    CreateDirectoryA(g_dir.c_str(), nullptr);
    CreateDirectoryA((g_dir + "logos").c_str(), nullptr);
    for (const char* set : kSets) CreateDirectoryA((g_dir + "logos\\" + set).c_str(), nullptr);
    int other = 0, unwritten = 0, made = 0;
    const ULONGLONG since = GetTickCount64();
    for (const Logo* l : todo) {
        if (ending()) break;
        bool ok = true;
        if (!l->at) {
            ok = makeVault(*l);
        } else {
            LARGE_INTEGER at;
            at.QuadPart = static_cast<LONGLONG>(l->at);
            Bytes packed(l->size);
            DWORD got = 0;
            Bytes piece;
            if (SetFilePointerEx(f, at, nullptr, FILE_BEGIN) && ReadFile(f, packed.data(), l->size, &got, nullptr) && got == l->size)
                piece = gametex::Inflate::run(packed.data(), packed.size(), l->bytes);
            if (piece.empty() || crc(piece) != l->crc) {
                ++other;
                continue;
            }
            const Bytes rgb = gametex::picture(piece);
            Pic logo(gametex::kSide, gametex::kSide, 3);
            std::copy(rgb.begin(), rgb.end(), logo.v.begin());
            ok = make(*l, logo);
        }
        if (ending()) break;
        ++(ok ? made : unwritten);
    }
    CloseHandle(f);
    if (ending()) return;
    say("logos: %d made in %.1f s", made, (GetTickCount64() - since) / 1000.0);
    if (other) say("logos: %d are not where they are in game build 1.0.2.1, so they were left out: is this another version of the game?", other);
    if (unwritten) say("logos: %d could not be written: is the mods folder read only?", unwritten);
}

DWORD WINAPI run(void*) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartupInput in;
    if (Gdiplus::GdiplusStartup(&token, &in, nullptr) != Gdiplus::Ok) return 1;
    try {
        work();
    } catch (const std::exception& e) {  // out of memory, say
        say("logos: stopped by an error: %s", e.what());
    }
    Gdiplus::GdiplusShutdown(token);
    return 0;
}

}  // namespace

void start(const std::string& dir, const std::string& game) {
    if (g_thread) return;
    g_dir = dir;
    g_game = game;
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

int written() { return g_written.load(); }

}  // namespace gamelogos
