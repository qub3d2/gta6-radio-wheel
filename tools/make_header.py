"""Draws the header and thumbnail pictures (needs Pillow, numpy and Windows' Bahnschrift and Office's Century Gothic fonts).

make_header.py <out folder> <a 16:9 screenshot of the game> <mods/RadioWheel/logos/round>   (round_bw beside it)

The screenshot is blurred into a background; the wheel on it is drawn here, from the round logos.
"""
import math, os, sys
import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageEnhance, ImageFilter, ImageFont
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cut_logos

out, shot, logos = sys.argv[1:4]
S = 2  # drawn at twice the size, for smooth edges
W, H = 1280 * S, 720 * S
PINK, SKY = (255, 92, 205), (255, 204, 128)  # SKY: the tags, now a warm sand
RED = (145, 32, 41)  # the red of the V-Rock logo
F = "C:/Windows/Fonts/bahnschrift.ttf"


def font(size, wght=700, wdth=75):
    f = ImageFont.truetype(F, round(size * S))
    try:
        f.set_variation_by_axes([wght, wdth])
    except Exception:
        pass
    return f


def blurred(im, r):
    return im.filter(ImageFilter.GaussianBlur(r * S))


def glow_text(img, xy, text, f, fill, glow, r, strength=1.0, anchor="la"):
    """Text with a neon glow: a tight and a wide blur of it added to the picture, the text itself on top."""
    layer = Image.new("RGB", img.size, (0, 0, 0))
    ImageDraw.Draw(layer).text(xy, text, font=f, fill=glow, anchor=anchor, stroke_width=round(1.5 * S), stroke_fill=glow)
    for radius, k in ((r * 0.25, 0.9), (r, 0.75), (r * 2.6, 0.45)):
        img = ImageChops.add(img, ImageEnhance.Brightness(blurred(layer, radius)).enhance(k * strength))
    ImageDraw.Draw(img).text(xy, text, font=f, fill=fill, anchor=anchor)
    return img


# background: the screenshot, out of focus, a little darker, darker still behind the words
bg = Image.open(shot).convert("RGB").resize((W, H), Image.LANCZOS)
bg = ImageEnhance.Color(blurred(bg, 13)).enhance(1.05)
bg = ImageEnhance.Brightness(bg).enhance(0.95)
x = np.linspace(0, 1, W)[None, :, None]
shade = 1 - 0.45 * np.clip((x - 0.38) / 0.62, 0, 1) ** 1.2
img = Image.fromarray((np.asarray(bg) * shade).astype(np.uint8))
grain = np.random.default_rng(6).normal(0, 2.2, (H, W, 1))
img = Image.fromarray(np.clip(np.asarray(img) + grain, 0, 255).astype(np.uint8))

# the wheel: a dark glass disc, the logos on a ring, the one that plays larger with a neon ring
cx, cy, R = 322 * S, 360 * S, 222 * S
disc = Image.new("L", (W, H), 0)
ImageDraw.Draw(disc).ellipse((cx - R - 62 * S, cy - R - 62 * S, cx + R + 62 * S, cy + R + 62 * S), fill=82)
ImageDraw.Draw(disc).ellipse((cx - R + 58 * S, cy - R + 58 * S, cx + R - 58 * S, cy + R - 58 * S), fill=102)
img = Image.composite(Image.new("RGB", (W, H), (12, 13, 20)), img, blurred(disc, 3))
d = ImageDraw.Draw(img)
d.ellipse((cx - R - 62 * S, cy - R - 62 * S, cx + R + 62 * S, cy + R + 62 * S), outline=(86, 90, 104), width=S)

# the diagonal that splits the wheel: 255 above and right of it (colour logos), 0 below and left (two-tone)
yy, xx = np.mgrid[0:H, 0:W]
side = Image.fromarray((np.clip(((xx - cx) - (yy - cy)) / math.sqrt(2) / S + 0.5, 0, 1) * 255).astype(np.uint8))
names = list(cut_logos.HASH)
files = [os.path.join(logos, "%08x.png" % cut_logos.HASH[n]) for n in names]
have = [(n, f) for n, f in zip(names, files) if os.path.exists(f)]
custom = os.path.join(logos, "custom.png")
if os.path.exists(custom):
    have.append(("Custom", custom))
picked = next((i for i, (n, _) in enumerate(have) if n == "VRock"), 0)
count = len(have)
small, large = 2 * math.pi * R / count * 0.93, 2 * math.pi * R / count * 1.75
for order in (0, 1):  # the one that plays last, over its neighbours
    for i, (name, path) in enumerate(have):
        if (i == picked) != bool(order):
            continue
        a = -math.pi / 2 + 2 * math.pi * (i - picked) / count + math.radians(38)
        size = round(large if i == picked else small)
        r = R + (10 * S if i == picked else 0)
        x0, y0 = round(cx + r * math.cos(a) - size / 2), round(cy + r * math.sin(a) - size / 2)
        logo = Image.open(path).convert("RGBA").resize((size, size), Image.LANCZOS)
        if i == picked:
            ring = Image.new("RGB", (W, H), (0, 0, 0))
            e = 5 * S
            ImageDraw.Draw(ring).ellipse((x0 - e, y0 - e, x0 + size + e, y0 + size + e), outline=PINK, width=7 * S)
            for radius, k in ((3, 1.0), (12, 0.8), (30, 0.5)):
                img = ImageChops.add(img, ImageEnhance.Brightness(blurred(ring, radius)).enhance(k))
            ImageDraw.Draw(img).ellipse((x0 - e, y0 - e, x0 + size + e, y0 + size + e), outline=(255, 226, 246), width=4 * S)
        # colour above the diagonal, two-tone below it
        part = side.crop((x0, y0, x0 + size, y0 + size))
        img.paste(logo, (x0, y0), ImageChops.multiply(logo.getchannel("A"), part))
        mono = os.path.join(logos + "_bw", os.path.basename(path))
        mono = Image.open(mono).convert("RGBA").resize((size, size), Image.LANCZOS) if os.path.exists(mono) else logo
        img.paste(mono, (x0, y0), ImageChops.multiply(mono.getchannel("A"), ImageChops.invert(part)))

# the split, as a thin line across the ring on both sides of the middle
far, near = (R + 62 * S) / math.sqrt(2), (R - 58 * S) / math.sqrt(2)
d = ImageDraw.Draw(img)
for a, b in ((-far, -near), (near, far)):
    d.line((cx + a, cy + a, cx + b, cy + b), fill=(150, 154, 168), width=S)

# the middle: station, artist, song, and the seek bar
d = ImageDraw.Draw(img)
d.text((cx, cy - 58 * S), "V-ROCK", font=font(34, 700, 78), fill=(255, 255, 255), anchor="mm", stroke_width=round(2.5 * S), stroke_fill=(0, 0, 0))
d.text((cx, cy - 20 * S), "CHRISTOPHER CROSS", font=font(23, 600, 78), fill=(236, 238, 244), anchor="mm")
d.text((cx, cy + 9 * S), "Ride Like The Wind", font=font(22, 400, 82), fill=(190, 194, 206), anchor="mm")
bw, bh, by = 190 * S, 7 * S, cy + 46 * S
d.rounded_rectangle((cx - bw / 2, by - bh / 2, cx + bw / 2, by + bh / 2), radius=bh / 2, fill=(70, 72, 84))
d.rounded_rectangle((cx - bw / 2, by - bh / 2, cx - bw / 2 + bw * 0.62, by + bh / 2), radius=bh / 2, fill=RED)
tf = font(15, 500, 85)
d.text((cx - bw / 2, by + 20 * S), "2:36", font=tf, fill=(170, 174, 188), anchor="lm")
d.text((cx + bw / 2, by + 20 * S), "4:12", font=tf, fill=(170, 174, 188), anchor="rm")

# the words
tx = 690 * S
d = ImageDraw.Draw(img)
title = ImageFont.truetype("C:/Windows/Fonts/GOTHICB.TTF", 142 * S)  # Century Gothic Bold, which comes with Office


def title_word(img, xy, word, top, bottom):
    """A word of the title: plain letters, one colour running into another down them, on a soft shadow."""
    face = Image.new("L", img.size, 0)
    ImageDraw.Draw(face).text(xy, word, font=title, fill=255)
    shadow = blurred(ImageChops.offset(face, 0, 5 * S), 9).point(lambda v: v * 0.55)
    img.paste((6, 6, 12), (0, 0), shadow)
    x0, y0, x1, y1 = face.getbbox()
    t = np.clip((np.arange(img.size[1]) - y0) / (y1 - y0), 0, 1)[:, None]
    rows = np.array(top) * (1 - t) + np.array(bottom) * t
    img.paste(Image.fromarray(np.repeat(rows[:, None, :], img.size[0], 1).astype(np.uint8)), (0, 0), face)


title_word(img, (tx - 8 * S, 150 * S), "RADI", (255, 255, 255), (232, 236, 246))
# the O of RADIO: a small wheel, eight stations on a ring the size of the letter, one of them picked
ox0, oy0, ox1, oy1 = title.getbbox("O")
ox = tx - 8 * S + title.getlength("RADI") + (ox0 + ox1) / 2
oy = 150 * S + (oy0 + oy1) / 2
dot = (oy1 - oy0) * 0.145
ring = (oy1 - oy0) / 2 - dot
spots = [(190, 70, 130), (255, 140, 26), (214, 180, 44), (48, 168, 78), (26, 164, 164), (52, 110, 196), (128, 70, 210), (200, 44, 48)]
soft = Image.new("L", img.size, 0)
for i in range(8):
    a = math.radians(-90 + 45 * i)
    r = dot * (1.35 if i == 1 else 1)
    ImageDraw.Draw(soft).ellipse((ox + ring * math.cos(a) - r, oy + ring * math.sin(a) - r + 5 * S, ox + ring * math.cos(a) + r, oy + ring * math.sin(a) + r + 5 * S), fill=140)
img.paste((6, 6, 12), (0, 0), blurred(soft, 9))
d = ImageDraw.Draw(img)
for i, c in enumerate(spots):
    a = math.radians(-90 + 45 * i)
    x, y = ox + ring * math.cos(a), oy + ring * math.sin(a)
    r = dot * (1.35 if i == 1 else 1)
    if i == 1:
        d.ellipse((x - r - 3 * S, y - r - 3 * S, x + r + 3 * S, y + r + 3 * S), fill=(255, 255, 255))
    d.ellipse((x - r, y - r, x + r, y + r), fill=c)
title_word(img, (tx - 8 * S, 296 * S), "WHEEL", (255, 190, 64), (240, 62, 84))
d = ImageDraw.Draw(img)
for i, line in enumerate(("A ViceHook plugin that adds a ring-shaped", "radio selector to GTA VI")):
    d.text((tx, (500 + 38 * i) * S), line, font=font(29, 600, 80), fill=(244, 245, 250))
x = tx
tag = font(21, 600, 80)
for i, t in enumerate(("SEEKBARS", "ON DEMAND", "FAVORITES")):
    if i:
        d.text((x, 592 * S), "/", font=tag, fill=(170, 140, 100))
        x += d.textlength("/", font=tag) + 12 * S
    d.text((x, 592 * S), t, font=tag, fill=SKY)
    x += d.textlength(t, font=tag) + 12 * S

final = img.resize((1280, 720), Image.LANCZOS)
final.save(os.path.join(out, "header.png"), optimize=True)
final.resize((640, 360), Image.LANCZOS).save(os.path.join(out, "thumbnail.png"), optimize=True)
print("ok")
