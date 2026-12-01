"""Makes the photos for trying KaiPhotos on the console: generated (gradients, a grid of fine
lines, and big text saying what each is), never real ones, with made-up EXIF data.

  python tools/make_testphotos.py OUTDIR     (needs numpy and Pillow)

Their names say what they are, and so do the pictures.
"""
import io
import struct
import sys
import zlib
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tests"))

from make_fixtures import exif, interlaced_png, jpeg_with_exif  # noqa: E402

FONT = Path(__file__).resolve().parents[1] / "data" / "font_bold.ttf"
GRAIN = 5
COLORS = [((250, 190, 120), (60, 50, 130)), ((120, 220, 240), (20, 60, 100)), ((240, 130, 160), (70, 20, 60)),
          ((170, 240, 150), (20, 80, 60)), ((240, 230, 140), (130, 60, 20)), ((190, 170, 250), (40, 30, 90))]


def picture(w: int, h: int, text: str, n: int, grain: int = 0) -> Image.Image:
    """A gradient with fine lines in its middle (to see the detail at 100 %) and its text.
    grain: noise, so a file weighs, and takes to decode, what a camera's does."""
    noise = np.random.default_rng(n)
    top, bottom = (np.array(c, dtype=np.float32) for c in COLORS[n % len(COLORS)])
    out = np.empty((h, w, 3), dtype=np.uint8)
    xs = np.linspace(0, 1, w, dtype=np.float32)
    for y0 in range(0, h, 256):  # In bands: 100 MP at once takes gigabytes.
        ys = np.arange(y0, min(y0 + 256, h), dtype=np.float32)[:, None] / h
        t = np.clip(ys * 0.8 + xs * 0.2, 0, 1)[..., None]
        band = top + (bottom - top) * t
        if grain:
            band = band + noise.normal(0, grain, band.shape[:2])[..., None]
        out[y0:y0 + 256] = np.clip(band, 0, 255).astype(np.uint8)
    im = Image.fromarray(out)
    d = ImageDraw.Draw(im)
    side = min(w, h) // 5
    cx, cy = w // 2, h * 3 // 4
    for i in range(0, side, 4):  # Lines a pixel wide, one in four: sharp only at 100 %.
        d.line((cx - side // 2 + i, cy - side // 2, cx - side // 2 + i, cy + side // 2), fill=(255, 255, 255))
    d.rectangle((cx - side // 2, cy - side // 2, cx + side // 2, cy + side // 2), outline=(255, 255, 255), width=3)
    lines = text.split("\n")
    size = int(min(h / (len(lines) * 5), w / (max(len(s) for s in lines) * 0.62)))
    font = ImageFont.truetype(str(FONT), size)
    for i, line in enumerate(lines):
        d.text((w // 2, h // 4 + int((i - (len(lines) - 1) / 2) * size * 1.2)), line, font=font, anchor="mm", fill="white",
               stroke_width=max(1, size // 30), stroke_fill=(20, 20, 30))
    arrow = min(w, h) // 12  # Up is up: which way a turned photo stands.
    d.polygon([(w // 2, 10), (w // 2 - arrow, 10 + arrow), (w // 2 + arrow, 10 + arrow)], fill="white")
    return im


Image.MAX_IMAGE_PIXELS = None  # The 100 MP one is ours.


def jpeg(im: Image.Image, **options) -> bytes:
    f = io.BytesIO()
    im.save(f, "JPEG", quality=options.pop("quality", 90), **options)
    return f.getvalue()


def stored(im: Image.Image, orientation: int) -> Image.Image:
    """The pixels as a camera stores them, to be turned upright by the orientation."""
    back = {1: None, 2: Image.FLIP_LEFT_RIGHT, 3: Image.ROTATE_180, 4: Image.FLIP_TOP_BOTTOM, 5: Image.TRANSPOSE,
            6: Image.ROTATE_90, 7: Image.TRANSVERSE, 8: Image.ROTATE_270}[orientation]
    return im.transpose(back) if back is not None else im


def add_exif(data: bytes, date: str, orientation: int = 1, gps: bool = False) -> bytes:
    thumb = Image.open(io.BytesIO(data))
    thumb.draft("RGB", (160, 160))
    thumb.thumbnail((160, 160))
    small = jpeg(thumb.convert("RGB"), quality=70)
    return jpeg_with_exif(data, exif(orientation=orientation, date=date, gps=gps, thumb=small))


def sizes(out: Path) -> None:
    for n, (mp, w, h) in enumerate(((12, 4000, 3000), (24, 6000, 4000), (48, 8000, 6000), (100, 11600, 8700))):
        im = picture(w, h, f"{mp} MP\n{w} x {h}", n, GRAIN)
        name = out / "Sizes" / f"{mp}MP_baseline.jpg"
        name.write_bytes(add_exif(jpeg(im), f"2026:0{n + 1}:10 12:00:00", gps=n == 0))
        if mp in (24, 48):
            im = picture(w, h, f"{mp} MP progressive\n{w} x {h}", n + 1, GRAIN)
            (out / "Sizes" / f"{mp}MP_progressive.jpg").write_bytes(
                add_exif(jpeg(im, progressive=True), f"2026:0{n + 1}:11 12:00:00"))


def formats(out: Path) -> None:
    f = out / "Formats"
    picture(3000, 2000, "PNG", 0).save(f / "png.png", compress_level=3)
    (f / "png_interlaced.png").write_bytes(interlaced_png(picture(800, 600, "PNG interlaced", 1)))
    clear = picture(1600, 1200, "PNG with alpha", 2).convert("RGBA")
    clear.putalpha(Image.linear_gradient("L").resize(clear.size))
    clear.save(f / "png_alpha.png")
    picture(3000, 2000, "WebP", 3).save(f / "webp.webp", quality=88)
    picture(1600, 1200, "WebP lossless", 4).save(f / "webp_lossless.webp", lossless=True, method=2)
    picture(800, 600, "WebP animated\n(first picture)", 5).save(f / "webp_animated.webp", save_all=True, append_images=[
        picture(800, 600, "SECOND PICTURE", 0)], duration=300)
    picture(800, 600, "GIF", 1).convert("P", palette=Image.ADAPTIVE).save(f / "gif.gif")
    picture(1600, 1200, "Gray JPEG", 2).convert("L").save(f / "gray.jpg", quality=90)
    picture(1600, 1200, "CMYK JPEG", 3).convert("CMYK").save(f / "cmyk.jpg", quality=90)
    picture(120, 90, "tiny", 4).save(f / "tiny.png")
    picture(9000, 1500, "Panorama", 5).save(f / "panorama.jpg", quality=88)


def odd(out: Path) -> None:
    f = out / "Odd"
    (f / "heic.heic").write_bytes(struct.pack(">I", 24) + b"ftypheic\0\0\0\0mif1heic" + b"\0" * 64)
    good = add_exif(jpeg(picture(2000, 1500, "Cut in half", 0)), "2025:05:05 05:05:05")
    (f / "cut_in_half.jpg").write_bytes(good[:len(good) // 2])
    huge = bytearray(add_exif(jpeg(picture(2000, 1500, "Says it is 65535 x 65535", 1)), "2025:05:06 05:05:05"))
    at = huge.rindex(b"\xff\xc0\x00\x11\x08")
    huge[at + 5:at + 9] = struct.pack(">HH", 65535, 65535)
    (f / "too_big.jpg").write_bytes(huge)
    (f / "not_a_photo.jpg").write_bytes(b"This is text, not a photo.\n" * 20)
    (f / "empty.jpg").write_bytes(b"")


def turns(out: Path) -> None:
    for o in range(1, 9):
        im = picture(1600, 1200, f"Orientation {o}\nup is up", o)
        data = jpeg(stored(im, o))
        (out / "Turns" / f"orientation_{o}.jpg").write_bytes(add_exif(data, f"2024:08:0{o} 10:00:00", orientation=o))


def years(out: Path) -> None:
    """Many small ones over the years: the grid, its dates and scrolling."""
    for i in range(240):
        year, month, day = 2026 - i // 40, 12 - i // 4 % 12, 1 + i * 7 % 28
        im = picture(1200, 900 if i % 4 else 1600, f"{year}-{month:02d}-{day:02d}\n#{i + 1}", i)
        folder = out / "Years" / f"{year}"
        folder.mkdir(parents=True, exist_ok=True)
        if i % 9 == 8:  # Its date only in its name.
            (folder / f"IMG_{year}{month:02d}{day:02d}_1{i % 10}3000.jpg").write_bytes(jpeg(im, quality=80))
        else:
            (folder / f"DSC_{i + 1:04d}.jpg").write_bytes(
                add_exif(jpeg(im, quality=80), f"{year}:{month:02d}:{day:02d} 1{i % 10}:30:00"))


def main() -> None:
    out = Path(sys.argv[1])
    for name in ("Sizes", "Formats", "Odd", "Turns", "Years"):
        (out / name).mkdir(parents=True, exist_ok=True)
    for make in (sizes, formats, odd, turns, years):
        make(out)
        print(make.__name__)


if __name__ == "__main__":
    main()
