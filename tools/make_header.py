"""Draws the header and thumbnail pictures: python tools/make_header.py docs/images (needs Pillow, and Windows' Bahnschrift font)."""
import math, sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter
S = 2
W, H = 1280 * S, 720 * S
BG = (18, 21, 30)
img = Image.new("RGB", (W, H), BG)
# soft glows
glow = Image.new("RGB", (W, H), BG)
g = ImageDraw.Draw(glow)
cx, cy = 340 * S, 360 * S
g.ellipse((cx - 420 * S, cy - 420 * S, cx + 420 * S, cy + 420 * S), fill=(30, 36, 56))
g.ellipse((880 * S, -260 * S, 1500 * S, 360 * S), fill=(40, 30, 26))
img = Image.blend(img, glow.filter(ImageFilter.GaussianBlur(120 * S)), 0.9)
d = ImageDraw.Draw(img)
cols = [(190, 70, 130), (255, 140, 26), (190, 160, 40), (40, 150, 65), (22, 150, 150), (33, 84, 150), (110, 50, 190), (165, 30, 30)]
R = 215 * S
# faint track
d.ellipse((cx - R, cy - R, cx + R, cy + R), outline=(38, 44, 62), width=3 * S)
from PIL import ImageChops
a1 = math.radians(-45); hx, hy = cx + R * math.cos(a1), cy + R * math.sin(a1); hr = 74 * S * 1.5
halo = Image.new("RGB", (W, H), (0, 0, 0)); hd = ImageDraw.Draw(halo)
hd.ellipse((hx - hr, hy - hr, hx + hr, hy + hr), fill=(120, 60, 0))
img = ImageChops.add(img, halo.filter(ImageFilter.GaussianBlur(40 * S)))
d = ImageDraw.Draw(img)
for i, c in enumerate(cols):
    a = math.radians(-90 + 45 * i)
    x, y = cx + R * math.cos(a), cy + R * math.sin(a)
    r = (74 if i == 1 else 56) * S
    if i == 1:
        d.ellipse((x - r - 9 * S, y - r - 9 * S, x + r + 9 * S, y + r + 9 * S), fill=(255, 255, 255))
    d.ellipse((x - r, y - r, x + r, y + r), fill=c)
# waveform
bars = [0.42, 0.72, 1.0, 0.58, 0.86, 0.46]
bw, gap = 15 * S, 13 * S
x0 = cx - (len(bars) * bw + (len(bars) - 1) * gap) / 2
for i, h in enumerate(bars):
    hh = 62 * S * h
    x = x0 + i * (bw + gap)
    d.rounded_rectangle((x, cy - hh, x + bw, cy + hh), radius=bw / 2, fill=(255, 255, 255))
# text
F = "C:/Windows/Fonts/bahnschrift.ttf"
def font(size, wght=700, wdth=100):
    f = ImageFont.truetype(F, size * S)
    try: f.set_variation_by_axes([wght, wdth])
    except Exception: pass
    return f
tx = 664 * S
big = font(168, 700, 82)
d.text((tx, 150 * S), "RADIO", font=big, fill=(255, 255, 255))
d.text((tx, 300 * S), "WHEEL", font=big, fill=(255, 140, 26))
d.text((tx + 4 * S, 476 * S), "Every station on one ring, for GTA VI", font=font(34, 400, 100), fill=(196, 202, 216))
# chips
x = tx + 4 * S; y = 548 * S; cf = font(20, 600, 100)
for t in ("SONGS", "ON DEMAND", "FAVORITES", "CONTROLLER"):
    w = d.textlength(t, font=cf)
    d.rounded_rectangle((x, y, x + w + 28 * S, y + 44 * S), radius=22 * S, outline=(86, 94, 118), width=2 * S)
    d.text((x + 14 * S, y + 11 * S), t, font=cf, fill=(214, 219, 232))
    x += w + 28 * S + 10 * S
out = img.resize((1280, 720), Image.LANCZOS)
out.save(sys.argv[1] + "/header.png", optimize=True)
out.resize((640, 360), Image.LANCZOS).save(sys.argv[1] + "/thumbnail.png", optimize=True)
print("ok")
