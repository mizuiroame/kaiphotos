# Formats and limits

What a file is, its first bytes say, not its name. The names only pick which files
are looked at: jpg, jpeg, jpe, png, webp, gif, heic, heif, avif.

| Format | Shown | Notes |
|---|---|---|
| JPEG | yes | libjpeg-turbo 3.2.1; gray, CMYK and progressive too; 8 bits |
| PNG | yes | libpng 1.6.59; alpha over gray; color profiles are ignored |
| WebP | yes | libwebp 1.6.0; the first picture of an animation |
| GIF | yes | its first picture (stb_image) |
| HEIC, AVIF | no | listed, with a message |

Checked from the file's header, before anything is reserved for it:

| Limit | |
|---|---|
| File | 200 MB |
| Side | 32 768 pixels |
| Picture | 200 megapixels |
| Progressive JPEG's coefficients | 384 MB; 500 passes |
| Interlaced PNG, lossless WebP (held whole) | 64 megapixels |
| GIF | 16 megapixels |
| Time to decode | 30 seconds |
| Decodes under way together | 640 MB |

A photo over a limit says so, and its small EXIF preview is shown if it has one.

Photos are decoded at the screen's size. Zoomed in, what is on the screen is decoded
again at the detail it needs, a third of a second after it stops moving.

Dates: EXIF's, else the one in the name (`IMG_20240131_153000.jpg`), else the file's.

The console hides files whose names have anything but plain ASCII (accents, ñ,
Japanese): copy them with KaiDrop, under plain names.
