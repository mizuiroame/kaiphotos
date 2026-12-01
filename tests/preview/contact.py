"""Puts the preview's pictures on one sheet, to look at them together.

  python3 contact.py BUILD OUT.png [NAME...]
"""
import sys
from pathlib import Path

from PIL import Image


def main() -> None:
    folder, out, names = Path(sys.argv[1]), sys.argv[2], sys.argv[3:]
    files = [folder / f"{n}.ppm" for n in names] or sorted(folder.glob("*.ppm"))
    columns, w, h = 2, 960, 540
    sheet = Image.new("RGB", (columns * w, (len(files) + columns - 1) // columns * h))
    for i, f in enumerate(files):
        sheet.paste(Image.open(f).resize((w, h), Image.LANCZOS), (i % columns * w, i // columns * h))
    sheet.save(out)


if __name__ == "__main__":
    main()
