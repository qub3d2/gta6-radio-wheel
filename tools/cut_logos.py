"""Cuts station logos out of 16:9 screenshots of the game's radio list (needs Pillow and numpy).

cut_logos.py <out folder> <screenshot>=<five stations, left to right, comma separated, - to skip> ...
Writes <out>/square/<station name hash>.png with rounded corners, and <out>/round/<hash>.png: the same logo a little
smaller on a round badge, its edge colours carried on to the rim. The wheel draws the set LogoShape in RadioWheel.ini names.
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw

# The hash the game's GET_RADIO_STATION_NAME returns for each station.
HASH = {
    "AfroBank": 0xF3992334,
    "BackCountry": 0xF2082835,
    "Chamber": 0x5869FB39,
    "Circoloco": 0xE3D4F136,
    "Cocoteo": 0xA9A65866,
    "DirtySouth": 0xCBC02B72,
    "Emotion": 0x6C585BEC,
    "Flash": 0x89290E4E,
    "Gloriana": 0xBD3EE99F,
    "Honey": 0xBD4F1E73,
    "Kaleidoscope": 0xEF31C3E4,
    "LeonidaJazz": 0x0D1D1DEF,
    "LaOla": 0x1E46DD6F,
    "OnU": 0x2D31AB60,
    "Stockyard": 0xCBECB4F9,
    "Symphony": 0x52D5C2C4,
    "Wipe": 0xCBCA9AA8,
    "Thrillbilly": 0xFD094486,  # joins the list once picked up in the game
    "Vault": 0x914C61B6,  # The Vault Radio, unlocked in the story
    "VCRR": 0xA7E557A1,
    "ViceCity": 0xF7AA5DA0,
    "VRock": 0xC93A6878,
    "WKTT": 0x8AA15692,
    "Worldwide": 0xACBC6409,
}
N = 160
FIT = 0.80  # the square logo's side on the round badge
FITS = {
    "Thrillbilly": 0.96,  # busy up to its edges, with nothing in its corners
    "Vault": 0.74,  # its title runs the full width
    "AfroBank": 0.76,  # its art reaches the corners of the square
    "BackCountry": 0.90,
    "Kaleidoscope": 0.88,
    "OnU": 0.88,
    "Worldwide": 0.88,
    "Stockyard": 1.0,  # a pattern for a background: fills the badge, as carrying its edge colours on would smear it
}
# Art that looks off centre on a round badge though it is centred in its square, moved right and down by these
# fractions of the badge: the guitar's body is all on the left, and the map sits in a corner, close to the rim.
SHIFTS = {"BackCountry": (0.02, 0.01), "AfroBank": (-0.02, 0.02), "ViceCity": (-0.035, 0), "Vault": (0, 0.035)}
# A pattern for a background: mirrored on to the rim, where carrying the edge colours on would smear it.
MIRRORED = {"Stockyard"}


def badge(cut, name, size, circle):
    """The round badge of `size` pixels: cut(n) gives the square logo at n pixels."""
    n = round(size * FITS.get(name, FIT) / 2) * 2
    pad = (size - n) // 2 + 2
    art = np.asarray(cut(n))[2:-2, 2:-2]
    dx, dy = (round(size * v) for v in SHIFTS.get(name, (0, 0)))
    room = pad + max(abs(dx), abs(dy))
    wide = np.pad(art, ((room, room), (room, room), (0, 0)), "symmetric" if name in MIRRORED else "edge")
    at = room - pad
    out = Image.fromarray(np.ascontiguousarray(wide[at - dy : at - dy + size, at - dx : at - dx + size]))
    out.putalpha(circle)
    return out


def mask(draw):
    m = Image.new("L", (N * 4, N * 4), 0)
    draw(ImageDraw.Draw(m), N * 4 - 1)
    return m.resize((N, N), Image.LANCZOS)


def main(out, shots):
    square = mask(lambda d, e: d.rounded_rectangle((0, 0, e, e), e // 9, fill=255))
    circle = mask(lambda d, e: d.ellipse((2, 2, e - 2, e - 2), fill=255))
    for shape in ("square", "round"):
        os.makedirs(os.path.join(out, shape), exist_ok=True)
    for shot in shots:
        path, names = shot.rsplit("=", 1)
        im = Image.open(path).convert("RGB")
        k = im.width / 2000
        for i, name in enumerate(names.split(",")):
            if name == "-":
                continue
            x, y = 686.2 + 129.25 * i, 38.2
            cut = lambda n: im.resize((n, n), Image.LANCZOS, box=(x * k, y * k, (x + 110.6) * k, (y + 110.6) * k))
            file = "%08x.png" % HASH[name]
            tile = cut(N)
            tile.putalpha(square)
            tile.save(os.path.join(out, "square", file))
            badge(cut, name, N, circle).save(os.path.join(out, "round", file))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2:])
