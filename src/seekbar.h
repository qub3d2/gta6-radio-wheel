// The seek bar's pictures, for the shapes and effects the overlay's plain rectangles can't draw: the bar's track with
// what goes around it (an outline, a drop shadow, a glow), and the two ends of the part that is filled.
#pragma once
#include "ring.h"

// Distance from (x, y) to a box centred on 0 of half-size (hw, hh) with corners of radius r; negative inside.
inline float barDist(float x, float y, float hw, float hh, float r) {
    const float u = std::fabs(x) - (hw - r), v = std::fabs(y) - (hh - r);
    const float a = (std::max)(u, 0.0f), b = (std::max)(v, 0.0f);
    return std::sqrt(a * a + b * b) + (std::min)((std::max)(u, v), 0.0f) - r;
}

// The corners' radius in pixels of a bar h pixels high. shape: 0 rectangle, 1 rounded corners, 2 round.
inline float barRadius(int shape, int h) { return shape == 2 ? h / 2.0f : shape == 1 ? (std::min)((std::max)(h * 0.3f, 2.0f), h / 2.0f) : 0.0f; }
// The room around the bar that its effect needs, in pixels. line: the outline's width.
inline int barMargin(int bits, float line) { return static_cast<int>(std::ceil(line * (bits & 4 ? 5.0f : bits & 2 ? 3.5f : 1.0f))) + 1; }

// The track, w by h pixels, in a picture with barMargin() around it. bits: 1 an outline, 2 a drop shadow, 4 a glow,
// all in black.
inline bool writeBarBack(const std::string& path, int w, int h, int shape, int bits, float line) {
    const int m = barMargin(bits, line), W = w + 2 * m, H = h + 2 * m;
    const float r = barRadius(shape, h), hw = w / 2.0f, hh = h / 2.0f;
    std::string raw;
    raw.reserve(static_cast<size_t>(H) * (W * 4 + 1));
    for (int row = 0; row < H; ++row) {
        raw += '\0';
        for (int col = 0; col < W; ++col) {
            const float x = col + 0.5f - W / 2.0f, y = row + 0.5f - H / 2.0f;
            const float d = barDist(x, y, hw, hh, r);
            float c = 0, a = 0;  // grey level and alpha so far; each layer goes over the ones before
            auto over = [&](float grey, float alpha) {
                const float out = alpha + a * (1 - alpha);
                if (out > 0) c = (grey * alpha + c * a * (1 - alpha)) / out;
                a = out;
            };
            if (bits & 4) {  // a glow: fades out over four line widths
                const float t = (std::max)(d, 0.0f) / (line * 2.2f);
                over(0, 0.75f * std::exp(-t * t));
            }
            if (bits & 2) {  // a drop shadow: down and to the right, soft
                const float off = line * 1.3f, ds = barDist(x - off, y - off, hw, hh, r);
                const float t = (std::min)((std::max)(1 - ds / (line * 1.6f), 0.0f), 1.0f);
                over(0, 0.7f * t * t);
            }
            if (bits & 1) over(0, 0.75f * edge(d - line));
            over(0x60 / 255.0f, 0.8f * edge(d));
            const char grey = static_cast<char>(static_cast<int>(c * 255 + 0.5f));
            raw += grey;
            raw += grey;
            raw += grey;
            raw += static_cast<char>(static_cast<int>((std::min)(a, 1.0f) * 255 + 0.5f));
        }
    }
    return writePng(path, W, H, raw);
}

// One end of the filled part: capWidth() by h pixels, round on its outer side. right: the right end.
inline int barCapWidth(int shape, int h) { return static_cast<int>(std::ceil(barRadius(shape, h))); }
inline bool writeBarCap(const std::string& path, int h, int shape, uint32_t rgb, bool right) {
    const int w = barCapWidth(shape, h);
    if (w <= 0) return false;
    const float r = barRadius(shape, h), deep = 4096;
    std::string raw;
    for (int row = 0; row < h; ++row) {
        raw += '\0';
        for (int col = 0; col < w; ++col) {
            const float x = right ? w - col - 0.5f : col + 0.5f;  // from the outer edge inwards
            const float a = edge(barDist(x - deep, row + 0.5f - h / 2.0f, deep, h / 2.0f, r));
            raw += static_cast<char>(rgb >> 16);
            raw += static_cast<char>(rgb >> 8);
            raw += static_cast<char>(rgb);
            raw += static_cast<char>(static_cast<int>(a * 255 + 0.5f));
        }
    }
    return writePng(path, w, h, raw);
}
