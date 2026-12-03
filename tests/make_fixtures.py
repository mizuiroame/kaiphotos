"""Makes the test pictures (no real photos): gradients with marked corners, in every
format and kind the decoders read.

  python3 make_fixtures.py OUTDIR

The picture is W x H; its corners are red, green, blue and white squares
(top left, top right, bottom left, bottom right), so a wrong turn, crop or
channel order shows.
"""
import struct
import sys
import zlib
from pathlib import Path

from PIL import Image, ImageDraw

W, H, MARK = 320, 200, 40


def picture(w: int = W, h: int = H) -> Image.Image:
    im = Image.new("RGB", (w, h))
    px = im.load()
    for y in range(h):
        for x in range(w):
            px[x, y] = (x * 255 // w, y * 255 // h, 128)
    d = ImageDraw.Draw(im)
    for (x, y), c in (((0, 0), "#ff0000"), ((w - MARK, 0), "#00ff00"), ((0, h - MARK), "#0000ff"),
                      ((w - MARK, h - MARK), "#ffffff")):
        d.rectangle((x, y, x + MARK - 1, y + MARK - 1), fill=c)
    return im


def ifd(entries: list, big: bool, base: int, next_ifd: int = 0) -> bytes:
    """An EXIF list at offset base: entries are (tag, type, count, bytes)."""
    e = ">" if big else "<"
    body, extra = b"", b""
    data_at = base + 2 + len(entries) * 12 + 4
    for tag, kind, count, value in entries:
        if len(value) <= 4:
            field = value.ljust(4, b"\0")
        else:
            field = struct.pack(e + "I", data_at + len(extra))
            extra += value + (b"\0" if len(value) & 1 else b"")
        body += struct.pack(e + "HHI", tag, kind, count) + field
    return struct.pack(e + "H", len(entries)) + body + struct.pack(e + "I", next_ifd) + extra


def exif(orientation: int = 1, date: str = "2024:01:31 15:30:00", big: bool = False, offset: str = "+05:30",
         gps: bool = True, thumb: bytes = b"") -> bytes:
    e = ">" if big else "<"
    short = lambda v: struct.pack(e + "H", v)
    rat = lambda *v: b"".join(struct.pack(e + "II", a, b) for a, b in v)
    text = lambda s: s.encode() + b"\0"
    head = (b"MM\0*" if big else b"II*\0") + struct.pack(e + "I", 8)

    def main(exif_at: int, gps_at: int, thumb_at: int) -> bytes:
        long = lambda v: struct.pack(e + "I", v)
        rows = [(0x010F, 2, 10, text("Mizu Cams")), (0x0110, 2, 9, text("Pebble 7")), (0x0112, 3, 1, short(orientation)),
                (0x0132, 2, 20, text("2020:02:02 02:02:02")), (0x8769, 4, 1, long(exif_at)), (0x8825, 4, 1, long(gps_at))]
        return ifd(rows, big, 8, thumb_at)

    sub_rows = [(0x829A, 5, 1, rat((1, 250))), (0x829D, 5, 1, rat((18, 10))), (0x8827, 3, 1, short(400)),
                (0x9003, 2, 20, text(date)), (0x9011, 2, 7, text(offset)), (0x920A, 5, 1, rat((67, 10))),
                (0xA434, 2, 8, text("Lens 24"))]
    gps_rows = [(1, 2, 2, b"S\0"), (2, 5, 3, rat((4, 1), (36, 1), (30, 1))), (3, 2, 2, b"W\0"),
                (4, 5, 3, rat((74, 1), (4, 1), (54, 1)))] if gps else []
    exif_at = 8 + len(main(0, 0, 0))
    sub = ifd(sub_rows, big, exif_at)
    gps_at = exif_at + len(sub)
    g = ifd(gps_rows, big, gps_at)
    thumb_at = gps_at + len(g) if thumb else 0
    out = head + main(exif_at, gps_at, thumb_at) + sub + g
    if thumb:
        rows = lambda at: [(0x0201, 4, 1, struct.pack(e + "I", at)), (0x0202, 4, 1, struct.pack(e + "I", len(thumb)))]
        at = thumb_at + len(ifd(rows(0), big, thumb_at))
        out += ifd(rows(at), big, thumb_at) + thumb
    return out


def jpeg_with_exif(jpeg: bytes, tiff: bytes) -> bytes:
    app1 = b"Exif\0\0" + tiff
    return jpeg[:2] + b"\xff\xe1" + struct.pack(">H", len(app1) + 2) + app1 + jpeg[2:]


def png_chunk(name: bytes, data: bytes) -> bytes:
    return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))


def interlaced_png(im: Image.Image, level: int = 9) -> bytes:
    """Adam7, which Pillow doesn't write."""
    w, h = im.size
    raw = b""
    px = im.load()
    for x0, y0, dx, dy in ((0, 0, 8, 8), (4, 0, 8, 8), (0, 4, 4, 8), (2, 0, 4, 4), (0, 2, 2, 4), (1, 0, 2, 2), (0, 1, 1, 2)):
        for y in range(y0, h, dy):
            row = b"".join(bytes(px[x, y]) for x in range(x0, w, dx))
            if row:
                raw += b"\0" + row
    head = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 1)
    return b"\x89PNG\r\n\x1a\n" + png_chunk(b"IHDR", head) + png_chunk(b"IDAT", zlib.compress(raw, level)) + png_chunk(b"IEND", b"")


def index_file() -> bytes:
    """A kept index (photoindex.c) of 40 photos."""
    root = b"sdmc:/photos"
    body = b"KPIX" + struct.pack("<II", 1, 40) + struct.pack("<H", len(root)) + root
    for i in range(40):
        path = b"sdmc:/photos/%04d/img_%02d.jpg" % (2000 + i // 10, i)
        body += struct.pack("<H", len(path)) + path + struct.pack("<qqqII4B", 1000 + i, 1700000000, 1700000000 - i, 4000, 3000,
                                                                i % 8 + 1, 1, 1, 0)
    h = 2166136261
    for b in body:
        h = (h ^ b) * 16777619 & 0xFFFFFFFF
    return body + struct.pack("<I", h)


DAV_LISTING = """<?xml version="1.0" encoding="utf-8"?>
<d:multistatus xmlns:d="DAV:" xmlns:oc="http://owncloud.org/ns">
<d:response><d:href>/dav/photos/</d:href><d:propstat><d:prop><d:resourcetype><d:collection/></d:resourcetype>
<d:getlastmodified>Tue, 01 Dec 2026 10:00:00 GMT</d:getlastmodified></d:prop><d:status>HTTP/1.1 200 OK</d:status></d:propstat></d:response>
<d:response><d:href>/dav/photos/Trips/</d:href><d:propstat><d:prop><d:resourcetype><d:collection/></d:resourcetype>
</d:prop><d:status>HTTP/1.1 200 OK</d:status></d:propstat></d:response>
<d:response><d:href>/dav/photos/a%20b.jpg</d:href><d:propstat><d:prop><d:resourcetype/>
<d:getcontentlength>123456</d:getcontentlength><d:getlastmodified>Mon, 30 Nov 2026 08:01:02 GMT</d:getlastmodified>
</d:prop><d:status>HTTP/1.1 200 OK</d:status></d:propstat></d:response>
</d:multistatus>
"""
NC_START = ('{"poll":{"token":"mQUYQdffOSAMJYtm8pVpkOsVqXt5hglnuSpO5EMbgJMNEPFGaiDe8OUjvrJ2WcYcBSLgqynu9jaPFvP",'
            '"endpoint":"https://cloud.example.com/login/v2/poll"},'
            '"login":"https://cloud.example.com/login/v2/flow/guyjGtcKPTKCi4epIRIupIexgJ8wNInMFSfHabACRPZUkmEaWZSM54bFkFuzWksbps7jmTFQjeskLpyJXyhpHlgK8sZBn9HXLXjohIx5iXgJKdOkkZTYCzUWHlsg3YFg"}')
NC_DONE = ('{"server":"https://cloud.example.com","loginName":"username",'
           '"appPassword":"yKTVA4zgxjfivy52WqD8kW3M2pKGQr6srmUXMipRdunxjPFripJn0GMfmtNOqOolYSuJ6sCN"}')


def main() -> None:
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    im = picture()
    save = lambda name, **k: im.save(out / name, **k)
    save("base.jpg", quality=92)
    save("full.jpg", quality=92, subsampling=0)
    save("progressive.jpg", quality=90, progressive=True)
    im.convert("L").save(out / "gray.jpg", quality=92)
    im.convert("CMYK").save(out / "cmyk.jpg", quality=92)
    picture(161, 99).save(out / "odd.jpg", quality=92)
    small = im.resize((160, 100))
    small.save(out / "thumb.jpg", quality=80)
    thumb = (out / "thumb.jpg").read_bytes()
    base = (out / "base.jpg").read_bytes()
    for o in range(1, 9):
        (out / f"exif{o}.jpg").write_bytes(jpeg_with_exif(base, exif(orientation=o, big=o % 2 == 0, thumb=thumb)))
    (out / "exif.bin").write_bytes(exif(orientation=6, thumb=thumb))
    (out / "exif_big.bin").write_bytes(exif(orientation=6, thumb=thumb, big=True))
    (out / "exif_nodate.bin").write_bytes(exif(date="0000:00:00 00:00:00", offset="xx", gps=False).replace(
        b"2020:02:02 02:02:02", b"2020:13:02 02:02:02"))
    save("rgb.png")
    im.convert("P", palette=Image.ADAPTIVE).save(out / "palette.png")
    im.convert("L").convert("I").point(lambda v: v * 257).convert("I;16").save(out / "gray16.png")
    rgba = im.convert("RGBA")
    rgba.putalpha(Image.linear_gradient("L").resize(im.size))
    rgba.save(out / "alpha.png")
    (out / "interlaced.png").write_bytes(interlaced_png(im))
    # Not compressed: the fuzzer's changes reach the filters and the pixels.
    (out / "stored_interlaced.png").write_bytes(interlaced_png(picture(64, 40), 0))
    picture(64, 40).save(out / "stored.png", compress_level=0)
    picture(64, 40).convert("P", palette=Image.ADAPTIVE).save(out / "stored_palette.png", compress_level=0)
    png = (out / "rgb.png").read_bytes()
    (out / "exif.png").write_bytes(png[:33] + png_chunk(b"eXIf", exif(orientation=3)) + png[33:])
    save("lossy.webp", quality=90)
    save("lossless.webp", lossless=True)
    rgba.save(out / "alpha.webp", quality=90)
    save("exif.webp", quality=90, exif=b"Exif\0\0" + exif(orientation=8))
    frames = [picture(), Image.new("RGB", (W, H), "#102030")]
    frames[0].save(out / "anim.webp", save_all=True, append_images=frames[1:], duration=200)
    frames[0].save(out / "anim.gif", save_all=True, append_images=frames[1:], duration=200)
    im.convert("P", palette=Image.ADAPTIVE).save(out / "still.gif")
    (out / "not.txt").write_bytes(b"This is not a picture at all.")
    (out / "brand.heic").write_bytes(struct.pack(">I", 24) + b"ftypheic\0\0\0\0mif1heic" + b"\0" * 32)
    (out / "brand.avif").write_bytes(struct.pack(">I", 24) + b"ftypavif\0\0\0\0mif1avif" + b"\0" * 32)
    (out / "index.idx").write_bytes(index_file())
    # What servers answer, for the fuzzer: a WebDAV listing and Nextcloud's sign-in.
    (out / "listing.xml").write_text(DAV_LISTING, encoding="utf-8")
    (out / "start.json").write_text(NC_START, encoding="utf-8")
    (out / "done.json").write_text(NC_DONE, encoding="utf-8")
    # A big one in passes, and one over the coefficient limit by its header alone.
    picture(2400, 1600).save(out / "big.jpg", quality=85)
    prog = bytearray((out / "progressive.jpg").read_bytes())
    at = prog.index(b"\xff\xc2")
    prog[at + 5:at + 9] = struct.pack(">HH", 13000, 15000)
    (out / "huge_progressive.jpg").write_bytes(prog)
    huge = bytearray(base)
    at = huge.index(b"\xff\xc0")
    huge[at + 5:at + 9] = struct.pack(">HH", 65535, 65535)
    (out / "huge.jpg").write_bytes(huge)


if __name__ == "__main__":
    main()
