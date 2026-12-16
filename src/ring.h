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
    chunk("IHDR" + be32(n) + be32(n) + std::string("\x08\x06\0\0\0", 5));
    chunk("IDAT" + z);
    chunk("IEND");
    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "wb") || !f) return false;
    bool ok = fwrite(png.data(), 1, png.size(), f) == png.size();
    return fclose(f) == 0 && ok;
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
