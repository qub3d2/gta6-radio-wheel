#include "nowplaying.h"

#include <windows.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <string>
#include <vector>

#include "spotify.h"

#pragma comment(lib, "runtimeobject.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")

namespace nowplaying {
namespace {

namespace media = winrt::Windows::Media::Control;

struct Place {
    float at = 0, len = 0;
    bool playing = false;
    ULONGLONG tick = 0;  // when it was read; 0: nothing to show
};
SRWLOCK g_lock = SRWLOCK_INIT;
Place g_place;
std::atomic<ULONGLONG> g_wanted{0};
struct Asked {  // the cover, as the wheel wants it
    std::string dir;
    bool round = true, color = true, flip = false;
    ULONGLONG tick = 0, openTick = 0;
};
Asked g_asked;
Cover g_cover;
HANDLE g_thread, g_end;

void set(const Place& p) {
    AcquireSRWLockExclusive(&g_lock);
    g_place = p;
    ReleaseSRWLockExclusive(&g_lock);
}

template <class T>
bool done(const T& asked) {
    return asked.wait_for(std::chrono::seconds(2)) == winrt::Windows::Foundation::AsyncStatus::Completed;
}

// The picture file Spotify gives with its song. Empty: none.
std::string coverBytes(const media::GlobalSystemMediaTransportControlsSession& s) {
    const auto props = s.TryGetMediaPropertiesAsync();
    if (!done(props)) return "";
    const auto thumb = props.GetResults().Thumbnail();
    if (!thumb) return "";
    const auto opened = thumb.OpenReadAsync();
    if (!done(opened)) return "";
    const auto stream = opened.GetResults();
    const uint64_t size = stream.Size();
    if (!size || size > 16u << 20) return "";
    const winrt::Windows::Storage::Streams::DataReader reader(stream.GetInputStreamAt(0));
    const auto load = reader.LoadAsync(static_cast<uint32_t>(size));
    if (!done(load)) return "";
    std::vector<uint8_t> bytes(load.GetResults());
    reader.ReadBytes(bytes);
    return std::string(bytes.begin(), bytes.end());
}

// The covers of earlier runs of the game.
void clearCovers(const std::string& dir) {
    WIN32_FIND_DATAA f;
    const HANDLE h = FindFirstFileA((dir + "cover_*.png").c_str(), &f);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileA((dir + f.cFileName).c_str());
    } while (FindNextFileA(h, &f));
    FindClose(h);
}

// The cover in two tones for the black and white looks: light parts white, dark parts black, split where its own
// brightness parts best (Otsu), as tools/two_tone_logos.py does with the logos. Worked out at four times the size, so
// that the edges come out smooth. flip: light parts black, dark parts white.
std::string twoTone(const std::string& rgba, bool flip) {
    constexpr int N = spotify::kIcon, K = 4, W = N * K;
    std::vector<float> light(N * N);
    double count[256] = {}, all = 0;
    for (int i = 0; i < N * N; ++i) {
        auto p = reinterpret_cast<const unsigned char*>(rgba.data()) + 4 * static_cast<size_t>(i);
        light[i] = 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2];
        const int level = (std::min)(static_cast<int>(light[i]), 255);
        ++count[level];
        all += level;
    }
    double under = 0, sum = 0, best = -1;
    float cut = 0;
    for (int level = 0; level < 255; ++level) {
        under += count[level];
        sum += count[level] * level;
        const double over = N * N - under;
        if (!under || !over) continue;
        const double apart = sum / under - (all - sum) / over, score = under * over * apart * apart;
        if (score > best) best = score, cut = level + 1.0f;
    }
    // up to the big size, and split there
    std::vector<uint8_t> big(W * W);
    const auto at = [&](int x, int y) { return light[(std::min)((std::max)(y, 0), N - 1) * N + (std::min)((std::max)(x, 0), N - 1)]; };
    for (int y = 0; y < W; ++y) {
        const float v = (y + 0.5f) / K - 0.5f + 1;  // + 1: rounds down left of the first pixel too
        const int y0 = static_cast<int>(v) - 1;
        const float fy = v - 1 - y0;
        for (int x = 0; x < W; ++x) {
            const float u = (x + 0.5f) / K - 0.5f + 1;
            const int x0 = static_cast<int>(u) - 1;
            const float fx = u - 1 - x0;
            big[y * W + x] = (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy) + (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy >= cut;
        }
    }
    // the white pixels in a box, from sums over everything above and left
    std::vector<int> sums((W + 1) * (W + 1));
    const auto add = [&] {
        for (int y = 0; y < W; ++y)
            for (int x = 0, row = 0; x < W; ++x) sums[(y + 1) * (W + 1) + x + 1] = sums[y * (W + 1) + x + 1] + (row += big[y * W + x]);
    };
    const auto share = [&](int x0, int y0, int x1, int y1) {
        x0 = (std::max)(x0, 0), y0 = (std::max)(y0, 0), x1 = (std::min)(x1, W), y1 = (std::min)(y1, W);
        return static_cast<float>(sums[y1 * (W + 1) + x1] - sums[y0 * (W + 1) + x1] - sums[y1 * (W + 1) + x0] + sums[y0 * (W + 1) + x0]) / ((x1 - x0) * (y1 - y0));
    };
    add();
    for (int y = 0; y < W; ++y)  // specks out: each pixel goes with most of those around it
        for (int x = 0; x < W; ++x) big[y * W + x] = share(x - 2, y - 2, x + 3, y + 3) > 0.5f;
    add();
    std::string out = rgba;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            float white = share(x * K - 1, y * K - 1, x * K + K + 1, y * K + K + 1);
            if (flip) white = 1 - white;
            for (int k = 0; k < 3; ++k) out[4 * (static_cast<size_t>(y) * N + x) + k] = static_cast<char>(static_cast<int>(white * 255 + 0.5f));
        }
    return out;
}

// Makes the wheel's picture of a cover. Each one has a file of its own, as ViceHook reads a file once.
Cover makeCover(const std::string& bytes, const Asked& a) {
    Cover c;
    std::string rgba = spotify::picturePixels(bytes);
    if (rgba.empty()) return c;
    for (size_t i = 3; i < rgba.size(); i += 4) rgba[i] = '\xFF';
    const uint32_t id = pngCrc(rgba);
    auto file = [&](bool color) {
        char name[64];
        snprintf(name, sizeof name, "cover_%s%s_%08X.png", a.round ? "round" : "square", color ? "" : a.flip ? "_wb" : "_bw", id);
        const std::string path = a.dir + name;
        return GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES || spotify::writeIcon(path, color ? rgba : twoTone(rgba, a.flip), a.round, color) ? path : "";
    };
    c.file = file(a.color);
    if (c.file.empty()) return c;
    // The ring's colour comes from the cover in colour, in black and white looks too. In eight steps of each part: the
    // wheel keeps a picture of the ring per colour, and songs would add them without end.
    c.hasRgb = mainColor(a.color ? c.file : file(true), &c.rgb);
    if (c.hasRgb) {
        uint32_t rgb = 0;
        for (int shift : {16, 8, 0}) rgb |= ((((c.rgb >> shift & 255) * 7 + 127) / 255) * 255 / 7) << shift;
        c.rgb = rgb;
    }
    return c;
}

// The cover as it is now, read again each time: Spotify gives it a moment after the song's name.
class CoverReader {
public:
    void tick(const media::GlobalSystemMediaTransportControlsSession& s, const Asked& a) {
        if (a.dir != dir_) clearCovers(dir_ = a.dir);
        std::string now;
        if (s) now = coverBytes(s);
        if (now.empty()) {
            // three in a row: between two songs there may be none for a moment
            if (s && ++none_ < 3) return;
            bytes_.clear();
            show({});
            return;
        }
        none_ = 0;
        if (now == bytes_ && a.round == round_ && a.color == color_ && a.flip == flip_) return;
        bytes_ = std::move(now);
        round_ = a.round;
        color_ = a.color;
        flip_ = a.flip;
        show(makeCover(bytes_, a));
    }

private:
    static void show(const Cover& c) {
        AcquireSRWLockExclusive(&g_lock);
        g_cover = c;
        ReleaseSRWLockExclusive(&g_lock);
    }
    std::string dir_, bytes_;
    bool round_ = true, color_ = true, flip_ = false;
    int none_ = 0;
};

// session: Spotify's, or null.
Place read(media::GlobalSystemMediaTransportControlsSessionManager& manager, media::GlobalSystemMediaTransportControlsSession& session) {
    Place p;
    if (!manager) {
        auto asked = media::GlobalSystemMediaTransportControlsSessionManager::RequestAsync();
        if (asked.wait_for(std::chrono::seconds(2)) != winrt::Windows::Foundation::AsyncStatus::Completed) return p;
        manager = asked.GetResults();
    }
    for (const auto& s : manager.GetSessions()) {
        std::wstring app{s.SourceAppUserModelId()};
        std::transform(app.begin(), app.end(), app.begin(), [](wchar_t c) { return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + 32) : c; });
        if (app.find(L"spotify") == std::wstring::npos) continue;
        session = s;
        const auto line = s.GetTimelineProperties();
        using seconds = std::chrono::duration<double>;
        const double len = seconds(line.EndTime() - line.StartTime()).count();
        double at = seconds(line.Position() - line.StartTime()).count();
        p.playing = s.GetPlaybackInfo().PlaybackStatus() == media::GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;
        // Spotify gives its place now and then, with the time it was there
        if (p.playing) at += (std::max)(seconds(winrt::clock::now() - line.LastUpdatedTime()).count(), 0.0);
        if (!(len > 1)) return Place{};
        p.len = static_cast<float>(len);
        p.at = static_cast<float>((std::min)((std::max)(at, 0.0), len));
        p.tick = GetTickCount64();
        return p;
    }
    return p;
}

DWORD WINAPI run(void*) {
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
    } catch (...) {
        return 1;
    }
    {
        media::GlobalSystemMediaTransportControlsSessionManager manager{nullptr};
        CoverReader covers;
        ULONGLONG last = 0, rest = 0;
        while (WaitForSingleObject(g_end, 50) == WAIT_TIMEOUT) {
            AcquireSRWLockShared(&g_lock);
            const Asked asked = g_asked;
            ReleaseSRWLockShared(&g_lock);
            const ULONGLONG now = GetTickCount64(), wanted = g_wanted.load();
            auto since = [&](ULONGLONG t, ULONGLONG ms) { return t && (now < t || now - t <= ms); };
            const bool cover = since(asked.tick, 5000), soon = since(wanted, 2000) || (cover && since(asked.openTick, 1000));
            if ((!cover && !soon) || now < rest || now - last < (soon ? 500u : 2000u)) continue;
            last = now;
            try {
                media::GlobalSystemMediaTransportControlsSession session{nullptr};
                set(read(manager, session));
                if (cover) covers.tick(session, asked);
            } catch (...) {  // the media service went away, or a session as it was read: asked again
                manager = nullptr;
                set({});
                rest = now + 2000;
            }
        }
    }
    winrt::clear_factory_cache();
    winrt::uninit_apartment();
    return 0;
}

}  // namespace

static void start() {
    if (g_thread) return;
    if (!g_end) g_end = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (g_end) g_thread = CreateThread(nullptr, 0, run, nullptr, 0, nullptr);
}

void want() {
    g_wanted = GetTickCount64();
    start();
}

void wantCover(const std::string& dir, bool round, bool color, bool whiteOnBlack, bool open) {
    const ULONGLONG now = GetTickCount64();
    AcquireSRWLockExclusive(&g_lock);
    g_asked.dir = dir;
    g_asked.round = round;
    g_asked.color = color;
    g_asked.flip = whiteOnBlack;
    g_asked.tick = now;
    if (open) g_asked.openTick = now;
    ReleaseSRWLockExclusive(&g_lock);
    start();
}

Cover cover() {
    AcquireSRWLockShared(&g_lock);
    const Cover c = g_cover;
    ReleaseSRWLockShared(&g_lock);
    return c;
}

bool time(float& at, float& len) {
    AcquireSRWLockShared(&g_lock);
    const Place p = g_place;
    ReleaseSRWLockShared(&g_lock);
    const ULONGLONG now = GetTickCount64();
    if (!p.tick || now - p.tick > 3000) return false;
    len = p.len;
    at = (std::min)(p.at + (p.playing ? (now - p.tick) / 1000.0f : 0), len);
    return true;
}

void stop() {
    if (!g_thread) return;
    SetEvent(g_end);
    if (WaitForSingleObject(g_thread, 3000) != WAIT_OBJECT_0) {
        // Windows' media service doesn't answer: this module stays in memory, so that the thread doesn't lose its code
        HMODULE keep;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&run), &keep);
        return;
    }
    CloseHandle(g_thread);
    CloseHandle(g_end);
    g_thread = g_end = nullptr;
}

}  // namespace nowplaying
