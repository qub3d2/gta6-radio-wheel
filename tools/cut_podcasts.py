"""Cuts the five On Demand logos out of 16:9 screenshots of the game's radio menu (needs Pillow and numpy).

cut_podcasts.py <out folder> <screenshot>=<five shows, left to right, comma separated, - to skip> ...
Writes <out>/square/pod_<show number>.png with rounded corners, and <out>/round/pod_<show number>.png: the whole logo on
a round badge, its edges melting into a blurred copy of itself. The show numbers are those in src/ondemand.h.
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

# number, the logo's side on the round badge, how far it moves right and down there (parts of the badge)
SHOWS = {
    "DrunkKings": (10, 1.04, 0, 0),  # a round emblem on black
    "VCTrueStories": (11, 0.80, 0, 0),
    "FinalAct": (12, 0.86, -0.05, -0.04),  # its title sits in the lower right corner
    "SafeTrap": (13, 0.75, 0, 0.035),  # its title runs along the top
    "FuckMarryMurder": (14, 0.78, 0, 0),
    "SniperOfLaPerle": (24, 0.80, 0, 0.02),  # the album; the artist's name runs along the top
}
N = 320


def mask(draw):
    m = Image.new("L", (N * 4, N * 4), 0)
    draw(ImageDraw.Draw(m), N * 4 - 1)
    return m.resize((N, N), Image.LANCZOS)


def main(out, shots):
    square = mask(lambda d, e: d.rounded_rectangle((0, 0, e, e), e // 9, fill=255))
    circle = mask(lambda d, e: d.ellipse((4, 4, e - 4, e - 4), fill=255))
    for shape in ("square", "round"):
        os.makedirs(os.path.join(out, shape), exist_ok=True)
    for shot in shots:
        path, names = shot.rsplit("=", 1)
        im = Image.open(path).convert("RGB")
        k = im.width / 2000
        for i, name in enumerate(names.split(",")):
            if name == "-":
                continue
            number, fit, right, down = SHOWS[name]
            x, y = 686.2 + 129.25 * i, 38.2
            box = (x * k, y * k, (x + 110.6) * k, (y + 110.6) * k)
            cut = lambda n: im.resize((n, n), Image.LANCZOS, box=box).filter(ImageFilter.UnsharpMask(2, 60, 2))
            file = "pod_%d.png" % number
            tile = cut(N)
            tile.putalpha(square)
            tile.save(os.path.join(out, "square", file))
            n = round(N * fit)
            at = (round((N - n) / 2 + right * N), round((N - n) / 2 + down * N))
            # behind it: the logo itself, its edges carried on far enough and blurred until no line is left
            art = np.asarray(cut(n))
            pad = N
            wide = Image.fromarray(np.pad(art, ((pad, pad), (pad, pad), (0, 0)), "symmetric" if n >= pad else "reflect") if n > pad
                                   else np.pad(np.pad(art, ((n - 1, n - 1), (n - 1, n - 1), (0, 0)), "reflect"),
                                               ((pad - n + 1,) * 2, (pad - n + 1,) * 2, (0, 0)), "edge"))
            soft = wide.filter(ImageFilter.GaussianBlur(N * 0.07))
            badge = soft.crop((pad - at[0], pad - at[1], pad - at[0] + N, pad - at[1] + N))
            fade = round(N * 0.025)
            ramp = np.clip((np.minimum(np.arange(n), np.arange(n)[::-1]) + 0.5) / fade, 0, 1)
            ramp = ramp * ramp * (3 - 2 * ramp)
            badge.paste(Image.fromarray(art), at, Image.fromarray((np.minimum.outer(ramp, ramp) * 255).astype(np.uint8)))
            badge.putalpha(circle)
            badge.save(os.path.join(out, "round", file))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2:])
