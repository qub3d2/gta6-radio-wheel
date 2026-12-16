"""Draws the radio wheel's images as PNGs (no third-party modules).

disc.png       the wheel's translucent background with a thin outer ring
tile.png       a station's rounded square, for one without a logo
tile_sel.png   the frame behind the picked one
"""
import os
import struct
import sys
import zlib


def png(path, w, h, pixel):
    rows = bytearray()
    for y in range(h):
        rows.append(0)
        for x in range(w):
            rows.extend(pixel(x, y))
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(bytes(rows), 9)))
        f.write(chunk(b"IEND", b""))


def coverage(fn, x, y, n=4):
    """Fraction of 4x4 subsamples of pixel (x, y) inside fn."""
    hit = 0
    for j in range(n):
        for i in range(n):
            if fn(x + (i + 0.5) / n, y + (j + 0.5) / n):
                hit += 1
    return hit / (n * n)


def over(dst, src):
    """Porter-Duff over, straight alpha, floats 0..1."""
    sr, sg, sb, sa = src
    dr, dg, db, da = dst
    a = sa + da * (1 - sa)
    if a <= 0:
        return (0.0, 0.0, 0.0, 0.0)
    return ((sr * sa + dr * da * (1 - sa)) / a, (sg * sa + dg * da * (1 - sa)) / a, (sb * sa + db * da * (1 - sa)) / a, a)


def disc(size):
    c = size / 2
    r_out = c - 2
    ring = size * 0.012
    def px(x, y):
        dx, dy = x + 0.5 - c, y + 0.5 - c
        d = (dx * dx + dy * dy) ** 0.5
        if d > r_out + 1.5:
            return b"\0\0\0\0"
        fill = coverage(lambda u, v: ((u - c) ** 2 + (v - c) ** 2) ** 0.5 <= r_out - ring, x, y)
        rim = coverage(lambda u, v: r_out - ring < ((u - c) ** 2 + (v - c) ** 2) ** 0.5 <= r_out, x, y)
        # darker toward the edge, a soft vignette
        t = min(d / r_out, 1.0)
        col = (0.04, 0.05, 0.08, 0.80 * fill * (0.75 + 0.25 * t))
        col = over(col, (0.95, 0.95, 1.0, 0.55 * rim))
        return bytes(int(round(v * 255)) for v in col)
    return px


def tile(size, radius, fill_rgba):
    """A rounded square: behind a logo, or (white, drawn a little larger) the picked station's frame."""
    c, h = size / 2, size / 2 - 1
    def inside(u, v):
        dx, dy = max(abs(u - c) - (h - radius), 0), max(abs(v - c) - (h - radius), 0)
        return abs(u - c) <= h and abs(v - c) <= h and dx * dx + dy * dy <= radius * radius
    def px(x, y):
        col = (*fill_rgba[:3], fill_rgba[3] * coverage(inside, x, y))
        return bytes(int(round(v * 255)) for v in col)
    return px


def main(out):
    os.makedirs(out, exist_ok=True)
    png(os.path.join(out, "disc.png"), 512, 512, disc(512))
    png(os.path.join(out, "tile.png"), 128, 128, tile(128, 14, (0.16, 0.18, 0.24, 0.95)))
    png(os.path.join(out, "tile_sel.png"), 128, 128, tile(128, 15, (1.0, 1.0, 1.0, 1.0)))


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "assets"))
