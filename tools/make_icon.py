"""KaiPhotos' icon (icon.jpg, 256x256) and About's picture (data/about_icon.png), in the
Kai apps' style: the symbol (a photo with hills and a sun) in a gradient with a soft glow,
on a dark background tinted with its color, and Mizuiro's seal (brand.py of
switch2homebrew-submit, only read) at the corner.

Usage: python tools/make_icon.py     (needs numpy and Pillow)
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parent / "switch2homebrew-submit" / "tools"))

import brand  # noqa: E402

SIZE, WORK = 256, 1024
K = WORK // SIZE
# Around the app's turquoise, #2FD0C4.
LIGHT, DEEP = np.array((130, 240, 228)) / 255, np.array((18, 156, 148)) / 255
DARK = np.array((12, 13, 19)) / 255
SEAL_H, SEAL_OPACITY = 46, 0.42
ABOUT, RADIUS = 126, 26


def symbol() -> np.ndarray:
    im = Image.new("L", (WORK, WORK), 0)
    d = ImageDraw.Draw(im)
    box = lambda x0, y0, x1, y1: tuple(v * K for v in (x0, y0, x1, y1))
    d.rounded_rectangle(box(40, 58, 216, 198), 22 * K, fill=255)
    d.polygon([(x * K, y * K) for x, y in ((58, 180), (104, 104), (134, 152), (158, 120), (198, 180))], fill=0)
    d.ellipse(box(153, 77, 187, 111), fill=0)
    return np.asarray(im, dtype=np.float64) / 255


def icon(sealed: bool) -> Image.Image:
    mask = symbol()
    yy, xx = np.mgrid[0:WORK, 0:WORK].astype(np.float64)
    accent = (LIGHT + DEEP) / 2
    t = np.clip((xx + yy) / (2 * WORK), 0, 1)[..., None]
    img = (DARK + (accent - DARK) * 0.2) * (1 - t) + DARK * t
    r = np.hypot(xx - WORK / 2, yy - WORK / 2) / (WORK * 0.6)
    img = img + (accent - img) * (np.clip(1 - r, 0, 1) ** 2 * 0.25)[..., None]
    glow = Image.fromarray((mask * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(WORK * 0.035))
    img = img + (DEEP - img) * (np.asarray(glow, dtype=np.float64)[..., None] / 255 * 0.6)
    tt = np.clip(((xx - WORK / 2) * 0.5 + (yy - WORK / 2)) / (WORK * 0.62) * 0.8 + 0.5, 0, 1)[..., None]
    a = mask[..., None]
    img = img * (1 - a) + (LIGHT * (1 - tt) + DEEP * tt) * a
    out = Image.fromarray((np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8)).resize((SIZE, SIZE), Image.LANCZOS)
    out = out.convert("RGBA")
    if sealed:
        mark = brand.faded(brand.seal(SEAL_H), SEAL_OPACITY)
        out.alpha_composite(mark, (SIZE - mark.width - 10, SIZE - mark.height - 10))
    return out.convert("RGB")


def rounded(im: Image.Image) -> Image.Image:
    im = im.resize((ABOUT, ABOUT), Image.LANCZOS).convert("RGBA")
    mask = Image.new("L", (ABOUT * 4, ABOUT * 4), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, ABOUT * 4 - 1, ABOUT * 4 - 1), RADIUS * 4, fill=255)
    im.putalpha(mask.resize((ABOUT, ABOUT), Image.LANCZOS))
    return im


def main() -> None:
    icon(True).save(ROOT / "icon.jpg", "JPEG", quality=97, subsampling=0)
    rounded(icon(False)).save(ROOT / "data" / "about_icon.png", optimize=True)


if __name__ == "__main__":
    main()
