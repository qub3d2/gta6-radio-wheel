// Where the stations sit: on a circle, on a square with rounded corners, or on a square. And the pictures of the wheel's
// background: a filled shape and its border, stretched to the wheel's size when drawn.
#pragma once
#include "seekbar.h"

const float kWheelPi = 3.14159265358979f;
// shape: 0 a circle, 1 a square with rounded corners, 2 a square.
// A square's corners, as a part of its half-width.
inline float squareCorner(int shape) { return shape == 1 ? 0.35f : 0.0f; }
// A square's half-width beside the circle's radius: chosen so the way round is as long, and the stations as far apart.
inline float squareHalf(int shape) {
    const float c = squareCorner(shape);
    return shape ? 2 * kWheelPi / (8 * (1 - c) + 2 * kWheelPi * c) : 1.0f;
}

// The point a part t (0..1) of the way round: from the bottom, clockwise on screen (y grows downwards). The circle has
// radius 1; the squares reach from -1 to 1.
inline void wheelPoint(int shape, float t, float& x, float& y) {
    t -= std::floor(t);
    if (!shape) {
        const float a = kWheelPi / 2 + 2 * kWheelPi * t;
        x = std::cos(a);
        y = std::sin(a);
        return;
    }
    const float c = squareCorner(shape), side = 2 * (1 - c), arc = kWheelPi * c / 2, in = 1 - c;
    float s = t * (4 * side + 4 * arc);
    // half the bottom side to the left, then corner and side in turn: left, top, right, and back along the bottom
    if (s < side / 2) return x = -s, y = 1, void();
    s -= side / 2;
    static const float cornerX[] = {-1, -1, 1, 1}, cornerY[] = {1, -1, -1, 1};  // bottom left, top left, top right, bottom right
    static const float dirX[] = {0, 1, 0, -1}, dirY[] = {-1, 0, 1, 0};          // along the side after each corner
    for (int k = 0; k < 4; ++k) {
        if (s < arc) {
            const float a = kWheelPi / 2 * (k + 1) + s / c;
            return x = cornerX[k] * in + c * std::cos(a), y = cornerY[k] * in + c * std::sin(a), void();
        }
        s -= arc;
        // the side starts where the corner ends
        const float a = kWheelPi / 2 * (k + 2);
        const float fromX = cornerX[k] * in + c * std::cos(a), fromY = cornerY[k] * in + c * std::sin(a);
        const float len = k == 3 ? side / 2 : side;
        if (s <= len || k == 3) return x = fromX + dirX[k] * (std::min)(s, len), y = fromY + dirY[k] * (std::min)(s, len), void();
        s -= len;
    }
}

// Where station i of n sits. On the circle and the rounded square: evenly spread along the line. On the square: one
// in each corner and the others in straight rows between them, each side evenly spaced; a side has at most one
// station more than another (bottom first, then top, then left and right in place of the top). Station 0 is the
// one in the middle of the bottom row, or just right of the middle.
inline void wheelSpot(int shape, int i, int n, float& x, float& y) {
    if (shape != 2 || n < 4) return wheelPoint(shape, static_cast<float>(i) / (std::max)(n, 1), x, y);
    const int base = (n - 4) / 4, rest = (n - 4) % 4;
    // the stations between the corners: bottom, left, top, right, as the way round goes
    const int side[4] = {base + (rest ? 1 : 0), base + (rest == 3 ? 1 : 0), base + (rest == 2 ? 1 : 0), base + (rest == 3 ? 1 : 0)};
    int at = ((i + (side[0] + 1) / 2) % n + n) % n;  // counted from the bottom right corner
    static const float cornerX[] = {1, -1, -1, 1}, cornerY[] = {1, 1, -1, -1};  // where each side starts
    static const float dirX[] = {-1, 0, 1, 0}, dirY[] = {0, -1, 0, 1};
    for (int k = 0; k < 4; ++k) {
        if (at <= side[k]) {
            const float along = 2.0f * at / (side[k] + 1);
            return x = cornerX[k] + dirX[k] * along, y = cornerY[k] + dirY[k] * along, void();
        }
        at -= side[k] + 1;
    }
    x = 1, y = 1;
}
// The least distance between two neighbours among n stations, on the shape of size 1.
inline float wheelGap(int shape, int n) {
    if (n < 2) return 2;
    float least = 4, px, py;
    wheelSpot(shape, n - 1, n, px, py);
    for (int i = 0; i < n; ++i) {
        float x, y;
        wheelSpot(shape, i, n, x, y);
        least = (std::min)(least, std::sqrt((x - px) * (x - px) + (y - py) * (y - py)));
        px = x, py = y;
    }
    return least;
}

// Which of n stations the direction (px, py) from the middle points at.
inline int wheelPick(int shape, int n, float px, float py) {
    if (n <= 0) return 0;
    if (!shape) {
        float a = std::atan2(py, px) - kWheelPi / 2;  // 0 at the bottom, clockwise
        if (a < 0) a += 2 * kWheelPi;
        return static_cast<int>(std::floor(a / (2 * kWheelPi) * n + 0.5f)) % n;
    }
    const float want = std::atan2(py, px);
    int best = 0;
    float least = 10;
    for (int i = 0; i < n; ++i) {
        float x, y;
        wheelSpot(shape, i, n, x, y);
        float d = std::fabs(std::atan2(y, x) - want);
        if (d > kWheelPi) d = 2 * kWheelPi - d;
        if (d < least) least = d, best = i;
    }
    return best;
}

// The background's shape, n by n pixels, in one colour. corner: its corners' radius as a part of its half-width (1: a
// circle). border: 0 for the filled shape; else only a line that many pixels wide along its edge.
inline bool writeWheelBack(const std::string& path, int n, float corner, uint32_t rgb, float border) {
    const float h = n / 2.0f - 1, r = (std::min)((std::max)(corner, 0.0f), 1.0f) * h;
    std::string raw;
    raw.reserve(static_cast<size_t>(n) * (n * 4 + 1));
    for (int row = 0; row < n; ++row) {
        raw += '\0';
        for (int col = 0; col < n; ++col) {
            const float d = barDist(col + 0.5f - n / 2.0f, row + 0.5f - n / 2.0f, h, h, r);
            const float a = border > 0 ? edge(d) - edge(d + border) : edge(d);
            raw += static_cast<char>(rgb >> 16);
            raw += static_cast<char>(rgb >> 8);
            raw += static_cast<char>(rgb);
            raw += static_cast<char>(static_cast<int>((std::max)(a, 0.0f) * 255 + 0.5f));
        }
    }
    return writePng(path, n, n, raw);
}
