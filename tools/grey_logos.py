"""Makes black and white copies of the logos cut_logos.py wrote (needs Pillow).

grey_logos.py <logos folder>      <folder>/round -> round_bw, square -> square_bw
"""
import glob
import os
import sys
from PIL import Image, ImageOps


def main(logos):
    for shape in ("round", "square"):
        out = os.path.join(logos, shape + "_bw")
        os.makedirs(out, exist_ok=True)
        for path in glob.glob(os.path.join(logos, shape, "*.png")):
            im = Image.open(path).convert("RGBA")
            alpha = im.getchannel("A")
            # stretched to full black and white, as colours of like brightness turn into like greys
            grey = ImageOps.autocontrast(im.convert("L"), cutoff=1, mask=alpha.point(lambda v: 255 if v > 250 else 0))
            Image.merge("LA", (grey, alpha)).convert("RGBA").save(os.path.join(out, os.path.basename(path)))


if __name__ == "__main__":
    main(sys.argv[1])
