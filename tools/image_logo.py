"""Makes wheel logos from pictures (needs Pillow and numpy).

image_logo.py <logos folder> <folder of pictures>
    Each picture named after its station, as you like: "Flash FM.png", "flash.jpg", "V-Rock.webp", "custom.png".
    The file names the wheel needs are worked out for you; pictures it can't place are listed.
image_logo.py <logos folder> <picture> <file name>
    One picture, saved under the file name given (<station name hash>.png, or custom.png).

Writes <logos>/square/<file> and <logos>/round/<file> as cut_logos.py does from screenshots, and their black and white
copies as grey_logos.py does. Pictures that aren't square are cut to their middle square. For kunaiss's GTA6 Custom
Radio the file is custom.png, and the picture its logo.png beside radio.ini or its built-in art (src/custom-default.png).
"""
import os
import sys
import numpy as np
from PIL import Image, ImageOps

from cut_logos import HASH, N, mask

FIT = 0.96  # station art fills its square up to the edges, as Thrillbilly's (cut_logos.py FITS)


def main(logos, image, file):
    square = mask(lambda d, e: d.rounded_rectangle((0, 0, e, e), e // 9, fill=255))
    circle = mask(lambda d, e: d.ellipse((2, 2, e - 2, e - 2), fill=255))
    im = Image.open(image).convert("RGB")
    side = min(im.size)
    im = im.crop(((im.width - side) // 2, (im.height - side) // 2, (im.width + side) // 2, (im.height + side) // 2))
    tile = im.resize((N, N), Image.LANCZOS)
    tile.putalpha(square)
    n = round(N * FIT / 2) * 2
    pad = (N - n) // 2 + 2
    badge = Image.fromarray(np.pad(np.asarray(im.resize((n, n), Image.LANCZOS))[2:-2, 2:-2], ((pad, pad), (pad, pad), (0, 0)), "edge"))
    badge.putalpha(circle)
    for shape, logo in (("square", tile), ("round", badge)):
        for folder in (shape, shape + "_bw"):
            os.makedirs(os.path.join(logos, folder), exist_ok=True)
        logo.save(os.path.join(logos, shape, file))
        alpha = logo.getchannel("A")
        grey = ImageOps.autocontrast(logo.convert("L"), cutoff=1, mask=alpha.point(lambda v: 255 if v > 250 else 0))
        Image.merge("LA", (grey, alpha)).convert("RGBA").save(os.path.join(logos, shape + "_bw", file))


# The names the game shows, besides the short ones in cut_logos.HASH
FULL = {
    "AfroBank FM": "AfroBank", "Back Country Radio": "BackCountry", "The Chamber 106.6": "Chamber",
    "Circoloco Records Radio": "Circoloco", "Cocoteo FM": "Cocoteo", "Dirty South Classics": "DirtySouth",
    "Emotion 98.3": "Emotion", "Flash FM": "Flash", "Gloriana Blues Radio": "Gloriana", "Honey FM": "Honey",
    "Kaleidoscope FM": "Kaleidoscope", "Leonida Jazz Radio": "LeonidaJazz", "Radio La Ola": "LaOla",
    "Radio On-U": "OnU", "Stockyard FM": "Stockyard", "Symphony FM": "Symphony", "The Wipe": "Wipe",
    "Thrillbilly Mud Club Radio": "Thrillbilly", "VCRR": "VCRR", "Vice City FM": "ViceCity", "V-Rock": "VRock",
    "WKTT": "WKTT", "Worldwide FM": "Worldwide",
}
PICTURES = (".png", ".jpg", ".jpeg", ".webp", ".bmp", ".gif")


def plain(name):
    """flash fm, Flash_FM, FLASH-FM -> flashfm; and the same without words like FM and Radio."""
    words = "".join(c if c.isalnum() else " " for c in name.lower().replace("-", "")).split()
    whole = "".join(words)
    short = "".join(w for w in words if w not in ("fm", "radio", "the", "records", "blues", "classics", "jazz") and not w.replace(".", "").isdigit())
    return whole, short


def file_for(stem):
    """The logo file for a picture's name, or None."""
    if stem.lower() in ("custom", "spotify"):
        return stem.lower() + ".png"
    if len(stem) == 8 and all(c in "0123456789abcdefABCDEF" for c in stem):
        return stem.lower() + ".png"
    names = {}
    for full, key in FULL.items():
        for n in plain(full) + plain(key):
            names.setdefault(n, key)
    for n in plain(stem):
        if n in names:
            return "%08x.png" % HASH[names[n]]
    return None


def folder(logos, pictures):
    missed = []
    for name in sorted(os.listdir(pictures)):
        stem, ext = os.path.splitext(name)
        if ext.lower() not in PICTURES:
            continue
        file = file_for(stem)
        if not file:
            missed.append(name)
            continue
        main(logos, os.path.join(pictures, name), file)
        print("%s -> %s" % (name, file))
    if missed:
        print("Not a station name, so skipped: %s. Names that work: %s, custom, spotify" % (", ".join(missed), ", ".join(FULL)))


if __name__ == "__main__":
    if len(sys.argv) == 3 and os.path.isdir(sys.argv[2]):
        folder(sys.argv[1], sys.argv[2])
    elif len(sys.argv) == 4:
        main(*sys.argv[1:4])
    else:
        print(__doc__)
        sys.exit(1)
