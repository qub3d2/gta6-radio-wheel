"""Draws the radio wheel's images as PNGs (no third-party modules).

badge_*.png  behind the number of a station without a logo
off.png      the cancel sign for radio off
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


def square_in(c, h, radius):
    def inside(u, v):
        dx, dy = max(abs(u - c) - (h - radius), 0), max(abs(v - c) - (h - radius), 0)
        return abs(u - c) <= h and abs(v - c) <= h and dx * dx + dy * dy <= radius * radius
    return inside


def circle_in(c, h):
    return lambda u, v: (u - c) ** 2 + (v - c) ** 2 <= h * h


def shape(inside, rgb, alpha=1.0):
    def px(x, y):
        return bytes(int(round(v * 255)) for v in (*rgb, alpha * coverage(inside, x, y)))
    return px


def cancel(size):
    """The radio off badge: a dark disc with a light circle and a bar through it."""
    c = size / 2
    disc, outer, inner = circle_in(c, c - 1), circle_in(c, size * 0.45), circle_in(c, size * 0.405)
    def line(u, v):
        return outer(u, v) and (not inner(u, v) or abs((u - c) - (v - c)) <= size * 0.045 * 2 ** 0.5 / 2)
    def px(x, y):
        a, l = 0.55 * coverage(disc, x, y), coverage(line, x, y)
        out = l + a * (1 - l)
        g = 0.92 * l / out if out else 0.0
        return bytes(int(round(v * 255)) for v in (g, g, g, out))
    return px


def main(out):
    os.makedirs(out, exist_ok=True)
    n, c = 160, 80
    dark = (0.09, 0.10, 0.12)
    for name, px in {
        "badge_round": shape(circle_in(c, 79), dark, 0.75),
        "badge_square": shape(square_in(c, 79, 17), dark, 0.75),
        "off": cancel(n),
    }.items():
        png(os.path.join(out, name + ".png"), n, n, px)


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "assets"))
