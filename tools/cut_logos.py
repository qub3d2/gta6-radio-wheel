"""Cuts station logos out of 16:9 screenshots of the game's radio list (needs Pillow).

cut_logos.py <out folder> <screenshot>=<five stations, left to right, comma separated, - to skip> ...
Writes <out>/<station name hash>.png with rounded corners, which the wheel draws in place of the station's number.
"""
import os
import sys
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
    "LeonidaJazz": 0x1E46DD6F,
    "LaOla": 0x0D1D1DEF,
    "OnU": 0x2D31AB60,
    "Stockyard": 0xCBECB4F9,
    "Symphony": 0x52D5C2C4,
    "Wipe": 0xCBCA9AA8,
    "VCRR": 0xA7E557A1,
    "ViceCity": 0xF7AA5DA0,
    "VRock": 0xC93A6878,
    "WKTT": 0x8AA15692,
    "Worldwide": 0xACBC6409,
}
N = 128


def rounded():
    m = Image.new("L", (N * 4, N * 4), 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, N * 4 - 1, N * 4 - 1), N * 4 // 9, fill=255)
    return m.resize((N, N), Image.LANCZOS)


def main(out, shots):
    os.makedirs(out, exist_ok=True)
    mask = rounded()
    for shot in shots:
        path, names = shot.rsplit("=", 1)
        im = Image.open(path).convert("RGB")
        k = im.width / 2000
        for i, name in enumerate(names.split(",")):
            if name == "-":
                continue
            x, y = 686.2 + 129.25 * i, 38.2
            tile = im.resize((N, N), Image.LANCZOS, box=(x * k, y * k, (x + 110.6) * k, (y + 110.6) * k)).convert("RGBA")
            tile.putalpha(mask)
            tile.save(os.path.join(out, "%08x.png" % HASH[name]))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2:])
