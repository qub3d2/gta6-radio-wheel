"""Makes two-tone (white on clear) copies of the logos, in place of grey_logos.py's greys (needs Pillow and numpy).

two_tone_logos.py <logos folder> [name hashes, to redo only those]

Reads <folder>/round and <folder>/square, as cut_logos.py, cut_podcasts.py or image_logo.py wrote them, and writes
<folder>/round_bw and <folder>/square_bw. Each logo is split into light and dark by its own brightness; the ones that
need more than that have a rule in two_tone_recipes.py.

On round badges the art is centred and grown to fill the badge. So that the wheel doesn't jump when Color Logos is
switched, the colour round badges are then rebuilt from the square logos at the same size and place. The first run
keeps the round badges it was given in <folder>/round_source and reads them from there on later runs, so it can be
run again at any time; delete round_source after cutting new logos.
"""
import json, os, shutil, sys, numpy as np
from PIL import Image, ImageFilter, ImageDraw
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import two_tone_recipes as recipes, cut_logos, cut_podcasts
ART = {}
for name, h in cut_logos.HASH.items():
    ART['%08x' % h] = (cut_logos.FITS.get(name, cut_logos.FIT),) + tuple(cut_logos.SHIFTS.get(name, (0, 0)))
for name, (number, fit, right, down) in cut_podcasts.SHOWS.items():
    ART['%08x' % number] = (fit, right, down)
def otsu(v):
    h, _ = np.histogram(v, 256, (0, 1)); p = h / h.sum(); w = np.cumsum(p); m = np.cumsum(p * np.arange(256)); mt = m[-1]
    s = (mt * w - m) ** 2 / (w * (1 - w) + 1e-9); return (np.argmax(s[1:-1]) + 1.5) / 256
def convert(path, key, shape):
    im = Image.open(path).convert('RGBA'); size = im.width
    # a small logo is worked out at 256 pixels: the rules' fills and filters need that much to hold
    if size < 256: im = im.resize((256, 256), Image.LANCZOS)
    N = im.width; K = 4
    a = im.getchannel('A')
    big = np.asarray(im.convert('RGB').resize((N * K, N * K), Image.BICUBIC)).astype(np.float32) / 255
    r, g, b = big[..., 0], big[..., 1], big[..., 2]
    L = 0.299 * r + 0.587 * g + 0.114 * b
    mx, mn = big.max(-1), big.min(-1); S = mx - mn
    d = S + 1e-6
    H = np.where(mx == r, ((g - b) / d) % 6, np.where(mx == g, (b - r) / d + 2, (r - g) / d + 4)) * 60
    yy, xx = np.mgrid[0:N * K, 0:N * K] / (N * K)
    inside = np.asarray(a.resize((N * K, N * K), Image.BICUBIC)) > 250
    fit, dx, dy = ART.get(key, (0.8, 0, 0)) if shape == 'round' else (1, 0, 0)
    u, v = (xx - 0.5 - dx) / fit + 0.5, (yy - 0.5 - dy) / fit + 0.5
    box = lambda x0, y0, x1, y1: (u >= x0) & (u <= x1) & (v >= y0) & (v <= y1)
    hue = lambda a, b: ((H >= a) & (H <= b)) if a <= b else ((H >= a) | (H <= b))
    def fill(wall, pu, pv, most=0.1):
        m = Image.fromarray(np.where(wall, 0, 128).astype(np.uint8)).copy()
        px = int(((pu - 0.5) * fit + 0.5 + dx) * N * K), int(((pv - 0.5) * fit + 0.5 + dy) * N * K)
        if m.getpixel(px) == 128: ImageDraw.floodfill(m, px, 255)
        got = np.asarray(m) == 255
        if got.mean() > most: print('leak', key, shape, pu, pv); got[:] = False
        return got
    def vclose(m, frac):
        k = int(frac * N * K); d = m.copy()
        for i in range(1, k + 1): d[i:] |= m[:-i]; d[:-i] |= m[i:]
        e = d.copy()
        for i in range(1, k + 1): e[i:] &= d[:-i]; e[:-i] &= d[i:]
        return e
    def grow(m, frac):
        return np.asarray(Image.fromarray((m * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(int(frac * N * K * fit) * 2 + 1))) > 127
    def tri(ax, ay, bx, by, cx, cy):
        # how far inside the triangle a point is (below zero outside), its corners given clockwise on screen
        d = None
        for (x0, y0), (x1, y1) in (((ax, ay), (bx, by)), ((bx, by), (cx, cy)), ((cx, cy), (ax, ay))):
            n = np.hypot(x1 - x0, y1 - y0); e = ((x1 - x0) * (v - y0) - (y1 - y0) * (u - x0)) / n
            d = e if d is None else np.minimum(d, e)
        return d
    solid = lambda m: np.asarray(Image.fromarray((m * 255).astype(np.uint8)).filter(ImageFilter.MedianFilter(11))) > 127
    f = dict(solid=solid, grow=grow, tri=tri, vclose=vclose, fill=fill, u=u, v=v, box=box, hue=hue, M=mx, r=r, g=g, b=b, L=L, S=S, H=H, x=xx, y=yy, np=np, shape=shape, otsu=lambda v: otsu(v[inside]))
    rec = recipes.R.get(key)
    auto = L > otsu(L[inside])
    if auto[inside].mean() > 0.5: auto = ~auto
    f['auto'] = auto
    if rec is None:
        w = auto
    else:
        w = rec(f)
    out = Image.fromarray((w * 255).astype(np.uint8))
    if shape == 'round': FIT[key] = [1, 0.5, 0.5]
    if shape == 'round' and not key.startswith('000000'):
        # art that stands clear of the rim is centred, and grown to fill the badge
        W = N * K; ys, xs = np.nonzero(w & inside)
        if len(xs) and (np.hypot(xs - W / 2, ys - W / 2) > 0.93 * W / 2).mean() < 0.004:
            cx, cy = (np.percentile(xs, 0.3) + np.percentile(xs, 99.7)) / 2, (np.percentile(ys, 0.3) + np.percentile(ys, 99.7)) / 2
            far = np.percentile(np.hypot(xs - cx, ys - cy), 99.7)
            want, most = recipes.FILL.get(key, (0.92, 1.6))
            k = min(most, max(1.0, want * W / 2 / far))
            out = out.transform((W, W), Image.AFFINE, (1 / k, 0, cx - W / 2 / k, 0, 1 / k, cy - W / 2 / k), Image.BICUBIC)
            FIT[key] = [k, cx / W, cy / W]
    if shape == 'round' and key in recipes.NUDGE:
        nx, ny = recipes.NUDGE[key]; W = N * K; g = recipes.GROW.get(key, 1)
        out = out.transform((W, W), Image.AFFINE, (1 / g, 0, W / 2 - (W / 2 + nx * W) / g, 0, 1 / g, W / 2 - (W / 2 + ny * W) / g), Image.BICUBIC)
        FIT[key][0] *= g
    clean = recipes.CLEAN.get(key, 3)
    if clean: out = out.filter(ImageFilter.MedianFilter(clean * 2 + 1))
    out = out.filter(ImageFilter.GaussianBlur(K * 0.45)).resize((N, N), Image.LANCZOS)
    out = Image.merge('LA', (out, a)).convert('RGBA')
    return out if size == N else out.resize((size, size), Image.LANCZOS)
FIT = {}


def match_colour(fit, logos, only):
    """The colour round badges again, with the size and place the two-tone ones got."""
    SOFT = {'Vault'}  # a textured background: its mirror image, blurred, in place of streaks
    for name, h in cut_logos.HASH.items():
        key = '%08x' % h
        src = os.path.join(logos, 'square', key + '.png')
        if key not in fit or not os.path.exists(src) or (only and key not in only): continue
        k, cx, cy, nx, ny = fit[key]
        if (k, cx, cy, nx, ny) == (1, 0.5, 0.5, 0, 0): continue
        N = Image.open(os.path.join(logos, 'round_source', key + '.png')).width
        m = Image.new('L', (N * 4, N * 4), 0); ImageDraw.Draw(m).ellipse((2, 2, N * 4 - 3, N * 4 - 3), fill=255)
        circle = m.resize((N, N), Image.LANCZOS)
        f0 = cut_logos.FITS.get(name, cut_logos.FIT); sx, sy = cut_logos.SHIFTS.get(name, (0, 0))
        ax, ay = (0.5 + sx - cx) * k + 0.5 + nx, (0.5 + sy - cy) * k + 0.5 + ny  # where the art's middle goes
        n = round(N * f0 * k)
        art = np.asarray(Image.open(src).convert('RGB').resize((n, n), Image.LANCZOS))[2:-2, 2:-2]
        wide = np.pad(art, ((N, N), (N, N), (0, 0)), 'symmetric' if name in cut_logos.MIRRORED else 'edge')
        if name in SOFT:
            soft = Image.fromarray(np.pad(art, ((N, N), (N, N), (0, 0)), 'symmetric')).filter(ImageFilter.GaussianBlur(N * 0.06))
            side = art.shape[0]; fade = round(N * 0.03)
            ramp = np.clip((np.minimum(np.arange(side), np.arange(side)[::-1]) + 0.5) / fade, 0, 1); ramp = ramp * ramp * (3 - 2 * ramp)
            soft.paste(Image.fromarray(art), (N, N), Image.fromarray((np.minimum.outer(ramp, ramp) * 255).astype(np.uint8)))
            wide = np.asarray(soft)
        x0, y0 = round(N + art.shape[1] / 2 - ax * N), round(N + art.shape[0] / 2 - ay * N)
        im = Image.fromarray(np.ascontiguousarray(wide[y0:y0 + N, x0:x0 + N])); im.putalpha(circle)
        im.save(os.path.join(logos, 'round', key + '.png'))


def main(logos, only):
    source = os.path.join(logos, 'round_source')
    if not os.path.isdir(source): shutil.copytree(os.path.join(logos, 'round'), source)
    for shape, folder in (('round', source), ('square', os.path.join(logos, 'square'))):
        os.makedirs(os.path.join(logos, shape + '_bw'), exist_ok=True)
        for f in sorted(os.listdir(folder)):
            if not f.endswith('.png'): continue
            stem = f[:-4]; key = stem
            if stem.startswith('pod_'): key = '%08x' % int(stem[4:])
            if only and key not in only: continue
            convert(os.path.join(folder, f), key, shape).save(os.path.join(logos, shape + '_bw', f))
    fit = {k: v + list(recipes.NUDGE.get(k, (0, 0))) for k, v in FIT.items()}
    match_colour(fit, logos, only)


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2:])
