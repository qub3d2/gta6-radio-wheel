"""Makes a wheel logo from a square image, such as the Custom station's (needs Pillow and numpy).

image_logo.py <logos folder> <image> <file name>
Writes <logos>/square/<file name> and <logos>/round/<file name> as cut_logos.py does from screenshots, and their black
and white copies as grey_logos.py does. For kunaiss's GTA6 Custom Radio the file name is custom.png, and the image its
logo.png beside radio.ini or, without one, its built-in art (src/custom-default.png in its source).
"""
import os
import sys
import numpy as np
from PIL import Image, ImageOps

from cut_logos import N, mask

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


if __name__ == "__main__":
    main(*sys.argv[1:4])
