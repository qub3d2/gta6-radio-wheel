"""Makes a TrueType file of one of the game's interface fonts, read from the running game (needs fonttools).

extract_font.py <out.ttf> [font name]      (default gta_art_deco_condensed_bold, the radio list's)

Reads memory only. Each loaded font is a Scaleform font object: name +0x38, ascent/descent +0x10, glyph pointers +0x48,
character hash +0x60, advances and bounds +0x68; a glyph is a SWF SHAPE record at +0x10, 20480 units to the em.
"""
import importlib.util
import os
import struct
import sys

spec = importlib.util.spec_from_file_location("mem", os.path.join(os.path.dirname(os.path.abspath(__file__)), "read_game_memory.py"))
mem = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mem)
rd, u64 = mem.rd, mem.u64
VTABLE = 0x6635AF0  # rva, build 1.0.2.1


def find(name):
    want = struct.pack("<Q", mem.base() + VTABLE)
    for b, size, state, prot, _ in mem.regions():
        if state != 0x1000 or prot & 0xFF not in (0x04, 0x40):
            continue
        for at in range(b, b + size, 1 << 26):
            data = rd(at, min(1 << 26, b + size - at)) or b""
            i = data.find(want)
            while i >= 0:
                if mem.cstr(u64(at + i + 0x38) or 0, 64) == name:
                    return at + i
                i = data.find(want, i + 8)
    sys.exit("font %s not found in the game" % name)


def outline(data):
    """A SWF SHAPE record's contours: [(x, y), [(cx, cy) or None, (x, y)]...], y down."""
    pos = 0

    def ub(n):
        nonlocal pos
        v = 0
        for _ in range(n):
            v = v << 1 | data[pos >> 3] >> (7 - (pos & 7)) & 1
            pos += 1
        return v

    def sb(n):
        v = ub(n)
        return v - (1 << n) if n and v >> (n - 1) else v

    fill, line = ub(4), ub(4)
    x = y = 0
    out, cur = [], None
    while True:
        if not ub(1):
            new, ls, f1, f0, move = ub(1), ub(1), ub(1), ub(1), ub(1)
            if not (new or ls or f1 or f0 or move):
                return [c for c in out if len(c) > 1]
            if move:
                n = ub(5)
                x, y = sb(n), sb(n)
                cur = [(x, y)]
                out.append(cur)
            ub(fill * (f0 + f1) + line * ls)
            assert not new
        elif ub(1):
            n = ub(4) + 2
            dx = dy = 0
            if ub(1):
                dx, dy = sb(n), sb(n)
            elif ub(1):
                dy = sb(n)
            else:
                dx = sb(n)
            x, y = x + dx, y + dy
            cur.append((None, (x, y)))
        else:
            n = ub(4) + 2
            c = (x + sb(n), y + sb(n))
            x, y = c[0] + sb(n), c[1] + sb(n)
            cur.append((c, (x, y)))


def main(out, name="gta_art_deco_condensed_bold"):
    from fontTools.fontBuilder import FontBuilder
    from fontTools.pens.ttGlyphPen import TTGlyphPen
    f = find(name)
    ascent, descent = struct.unpack("<2f", rd(f + 0x10, 8))
    table = u64(f + 0x60)
    count, mask = struct.unpack("<QQ", rd(table, 16))
    ptrs = struct.unpack("<%dQ" % count, rd(u64(f + 0x48), count * 8))
    sizes = rd(u64(f + 0x68), count * 12)
    k = 0.1  # 20480 -> 2048 units to the em
    names = [".notdef"] + ["g%d" % i for i in range(1, count)]
    glyphs, metrics = {}, {}
    for i, p in enumerate(ptrs):
        pen = TTGlyphPen(None)
        q = lambda v: (round(v[0] * k), round(-v[1] * k))
        for c in outline(rd(u64(p + 0x10), 8192)):
            pen.moveTo(q(c[0]))
            for ctrl, to in c[1:]:
                pen.qCurveTo(q(ctrl), q(to)) if ctrl else pen.lineTo(q(to))
            pen.closePath()
        glyphs[names[i]] = pen.glyph()
        metrics[names[i]] = round(struct.unpack_from("<f", sizes, i * 12)[0] * 2)
    cmap = {}
    for i in range(mask + 1):
        nxt, code, glyph = struct.unpack("<qHH", rd(table + 16 + i * 16, 12))
        if nxt != -2:
            cmap[code] = names[glyph]
    fb = FontBuilder(2048, isTTF=True)
    fb.setupGlyphOrder(names)
    fb.setupCharacterMap(cmap)
    fb.setupGlyf(glyphs)
    fb.setupHorizontalMetrics({n: (w, getattr(fb.font["glyf"][n], "xMin", 0)) for n, w in metrics.items()})
    a, d = round(ascent * 2), round(descent * 2)
    fb.setupHorizontalHeader(ascent=a, descent=-d)
    # Windows refuses a font without the full set of names
    fb.setupNameTable({"familyName": "RadioWheel Font", "styleName": "Regular", "uniqueFontIdentifier": "RadioWheel " + name,
                       "fullName": "RadioWheel Font", "version": "Version 1.000", "psName": "RadioWheelFont"})
    fb.setupOS2(sTypoAscender=a, sTypoDescender=-d, usWinAscent=a, usWinDescent=d, fsSelection=0x40)
    fb.setupPost()
    fb.save(out)
    print("%s: %d glyphs, %d characters" % (out, count, len(cmap)))


if __name__ == "__main__":
    main(*sys.argv[1:])
