"""The network folder's photos for tests/net: four photos (one in a folder
with a space in its name), a file that isn't one, and one on the "microSD"."""
import os
import sys

from PIL import Image


def photo(path, size, color, kind="JPEG"):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    Image.new("RGB", size, color).save(path, kind, quality=95)


net, sd = sys.argv[1], sys.argv[2]
photo(os.path.join(net, "top.jpg"), (640, 480), (200, 40, 40))
photo(os.path.join(net, "Trips", "a.jpg"), (320, 240), (40, 200, 40))
photo(os.path.join(net, "Trips", "Snow day", "b.jpg"), (480, 320), (40, 40, 200))
photo(os.path.join(net, "Trips", "Snow day", "c.png"), (64, 64), (90, 90, 90), "PNG")
with open(os.path.join(net, "notes.txt"), "w") as f:
    f.write("not a photo\n")
photo(os.path.join(sd, "card.jpg"), (100, 100), (10, 10, 10))
