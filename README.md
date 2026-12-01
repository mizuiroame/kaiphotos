# KaiPhotos

A photo viewer for Switch 2 homebrew (kaiHEN + libounce). It only reads: no photo
is ever changed, moved or deleted, and nothing leaves the console.

**Not released.** This is the first part: photos on the microSD. It has not been
measured on the console yet.

- JPEG (progressive too), PNG, WebP and GIF (the first picture of animations),
  turned as their EXIF data says. Up to 200 megapixels.
- A timeline by month or day with a date bar, albums (folders with photos),
  favorites of its own, and folders.
- Zoom to every pixel: the part on the screen is read again at full detail.
- A slideshow: in order or shuffled, with a fade, wide photos only if you like.
- The photo's details: camera, exposure, size. Where it was taken is hidden until
  Settings says otherwise.
- Buttons and touch for everything, in nine languages.

HEIC, AVIF and videos are not shown yet. See [docs/](docs/):
[controls](docs/controls.md), [formats and limits](docs/formats.md),
[privacy](docs/privacy.md), [building](docs/building.md), [legal](docs/legal.md).

MIT License. Not affiliated with Nintendo.
