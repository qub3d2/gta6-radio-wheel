// The ring around the picked station, written as a PNG in any colour (the overlay can't tint an image).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

inline uint32_t pngCrc(const std::string& s) {
    uint32_t c = ~0u;
    for (unsigned char b : s) {
        c ^= b;
        for (int k = 0; k < 8; ++k) c = c & 1 ? c >> 1 ^ 0xEDB88320u : c >> 1;
    }
    return ~c;
}

inline std::string be32(uint32_t v) {
    return {static_cast<char>(v >> 24), static_cast<char>(v >> 16), static_cast<char>(v >> 8), static_cast<char>(v)};
}

// How much of the pixel at distance d from the edge (negative: inside) is covered.
inline float edge(float d) { return (std::min)((std::max)(0.5f - d, 0.0f), 1.0f); }

// raw: h rows of a zero byte and w pixels, four bytes each (RGBA).
inline bool writePng(const std::string& path, int w, int h, const std::string& raw) {
    uint32_t s1 = 1, s2 = 0;
    for (unsigned char b : raw) {
        s1 = (s1 + b) % 65521;
        s2 = (s2 + s1) % 65521;
    }
    std::string z("\x78\x01", 2);  // stored, not compressed
    for (size_t at = 0; at < raw.size(); at += 65535) {
        size_t len = (std::min)(raw.size() - at, size_t(65535));
        z += at + len == raw.size() ? '\1' : '\0';
        z += static_cast<char>(len);
        z += static_cast<char>(len >> 8);
        z += static_cast<char>(~len);
        z += static_cast<char>(~len >> 8);
        z.append(raw, at, len);
    }
    z += be32(s2 << 16 | s1);
    std::string png("\x89PNG\r\n\x1a\n", 8);
    auto chunk = [&](const std::string& body) { png += be32(static_cast<uint32_t>(body.size() - 4)) + body + be32(pngCrc(body)); };
    chunk("IHDR" + be32(w) + be32(h) + std::string("\x08\x06\0\0\0", 5));
    chunk("IDAT" + z);
    chunk("IEND");
    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "wb") || !f) return false;
    bool ok = fwrite(png.data(), 1, png.size(), f) == png.size();
    return fclose(f) == 0 && ok;
}
inline bool writePng(const std::string& path, int n, const std::string& raw) { return writePng(path, n, n, raw); }

// inner: the hole's half-width, of 79 for the ring's own.
inline bool writeRing(const std::string& path, bool round, uint32_t rgb, float inner) {
    const int n = 160;
    const float c = n / 2.0f, corner = inner * 14 / 72;  // the logo's own rounding
    // distance to a circle, or to a square with rounded corners, of half-width h
    auto dist = [&](float x, float y, float h, float corner) {
        if (round) return std::sqrt(x * x + y * y) - h;
        float u = std::fabs(x) - (h - corner), v = std::fabs(y) - (h - corner);
        float a = (std::max)(u, 0.0f), b = (std::max)(v, 0.0f);
        return std::sqrt(a * a + b * b) + (std::min)((std::max)(u, v), 0.0f) - corner;
    };
    std::string raw;
    for (int y = 0; y < n; ++y) {
        raw += '\0';
        for (int x = 0; x < n; ++x) {
            float px = x + 0.5f - c, py = y + 0.5f - c;
            float a = edge(dist(px, py, 79, corner + 79 - inner)) - edge(dist(px, py, inner, corner));
            raw += static_cast<char>(rgb >> 16);
            raw += static_cast<char>(rgb >> 8);
            raw += static_cast<char>(rgb);
            raw += static_cast<char>(static_cast<int>((std::max)(a, 0.0f) * 255 + 0.5f));
        }
    }
    return writePng(path, n, raw);
}

// A favorite's star: gold with a dark rim.
inline bool writeStar(const std::string& path) {
    const int n = 96;
    std::string raw;
    for (int row = 0; row < n; ++row) {
        raw += '\0';
        for (int col = 0; col < n; ++col) {
            // distance to a five-pointed star, folded onto half of one point (after Inigo Quilez)
            const float c1 = 0.809016994f, s1 = 0.587785252f, R = 36, inner = 0.45f;
            float x = std::fabs(col + 0.5f - n / 2.0f), y = n / 2.0f + 3 - row - 0.5f;
            float d = 2 * (std::max)(c1 * x - s1 * y, 0.0f);
            x -= d * c1;
            y += d * s1;
            d = 2 * (std::max)(-c1 * x - s1 * y, 0.0f);
            x += d * c1;
            y += d * s1;
            x = std::fabs(x);
            y -= R;
            const float bx = inner * s1, by = inner * c1 - 1;
            const float h = (std::min)((std::max)((x * bx + y * by) / (bx * bx + by * by), 0.0f), R);
            const float dx = x - bx * h, dy = y - by * h;
            const float dist = std::sqrt(dx * dx + dy * dy) * (y * bx - x * by < 0 ? -1.0f : 1.0f);
            const float gold = edge(dist), all = edge(dist - 7);
            const int rgb[] = {255, 205, 50};
            for (int v : rgb) raw += static_cast<char>(static_cast<int>(v * gold + 20 * (1 - gold)));
            raw += static_cast<char>(static_cast<int>(all * 255 + 0.5f));
        }
    }
    return writePng(path, n, raw);
}

// "#2B70C2", "2B70C2", "0x2B70C2" or a name; false when it is none of them.
inline bool ringColor(std::string s, uint32_t* rgb) {
    static const struct { const char* name; uint32_t rgb; } named[] = {
        {"blue", 0x2B70C2}, {"white", 0xFFFFFF}, {"black", 0x000000}, {"red", 0xE02828}, {"orange", 0xFF8A1E},
        {"yellow", 0xFFD93B}, {"green", 0x35C759}, {"teal", 0x1EC8C8}, {"purple", 0x8E44FF}, {"pink", 0xFF5FA8}};
    for (auto& c : named)
        if (_stricmp(s.c_str(), c.name) == 0) return *rgb = c.rgb, true;
    if (s.rfind("#", 0) == 0) s = s.substr(1);
    else if (s.rfind("0x", 0) == 0 || s.rfind("0X", 0) == 0) s = s.substr(2);
    if (s.size() != 6 || s.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return false;
    *rgb = static_cast<uint32_t>(strtoul(s.c_str(), nullptr, 16));
    return true;
}
