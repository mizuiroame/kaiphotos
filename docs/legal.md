# Legal notice and licenses

[Back to the README](../README.md)

## Legal notice

- **Independent project.** KaiPhotos is not affiliated with, endorsed by or
  sponsored by Nintendo Co., Ltd. or its subsidiaries.
- **Trademarks.** "Nintendo", "Nintendo Switch" and "Switch 2" are trademarks of
  their owners. They, HEIC, AVIF and other names are used here only to say what
  this program works with.
- **No Nintendo material.** This repository and its releases contain no Nintendo
  code, SDK, firmware, cryptographic keys, games, or graphics or audio assets.
- **No circumvention.** KaiPhotos does not circumvent any technical protection
  measure. It shows the photos that users put on their own card.
- **User responsibility.** Show only photos you have the right to show. Running
  homebrew (kaiHEN) can put your console at risk, can affect its warranty and can
  go against the manufacturer's terms of service. You do it at your own risk.
- **No warranty.** The software is provided "as is", without warranty of any kind.
  See [LICENSE](../LICENSE).

This notice is not legal advice.

## Licenses

KaiPhotos is released under the [MIT License](../LICENSE). Copyright (c) 2026 Mizuiro.
Parts of it come from KaiRadio, KaiVideo and KaiPlayer, also MIT, by the same author.
The update check is KaiRadio's, with a rule of KaiCards' (by the same author, who
licenses that part here under the MIT License too).
Reading the captures in the console's memory (`source/capsmem.c`, `source/capsmem_switch.c`)
follows [NXGallery](https://github.com/wowilookgood/NXGallery)'s Switch 2 build
(2.0.0-switch2-1, by wowilookgood, on Jonathan Verbeek's NXGallery):
[MIT](../third_party/NXGallery-LICENSE.txt), Copyright (c) 2020-2022 Jonathan Verbeek.

In `third_party/` and `data/`:

| Part | Used for | License |
|------|----------|---------|
| [stb_image](https://github.com/nothings/stb) | GIF photos, the app's own pictures | Public domain or MIT (in the file) |
| [stb_truetype](https://github.com/nothings/stb) | Drawing text | Public domain or MIT (in the file) |
| [Noto Sans](https://github.com/notofonts/latin-greek-cyrillic) | Interface font | [SIL OFL 1.1](../third_party/NotoSans-OFL.txt) |
| [cJSON](https://github.com/DaveGamble/cJSON) 1.7.18 | Reading GitHub's answer in the update check | [MIT](../third_party/cJSON-LICENSE.txt) |

Linked into the `.nro` from the devkit image (their licenses are in `third_party/`):

| Library | Used for | License |
|---------|----------|---------|
| [libjpeg-turbo](https://libjpeg-turbo.org/) 3.2.1 | JPEG | [IJG and BSD-3-Clause](../third_party/libjpeg-turbo-LICENSE.md) ([README.ijg](../third_party/libjpeg-README.ijg)) |
| [libpng](http://www.libpng.org/) 1.6.59 | PNG | [PNG Reference Library License v2](../third_party/libpng-LICENSE.txt) |
| [libwebp](https://developers.google.com/speed/webp) 1.6.0 | WebP | [BSD-3-Clause](../third_party/libwebp-COPYING.txt) ([patent grant](../third_party/libwebp-PATENTS.txt)) |
| [zlib](https://zlib.net/) 1.3.1 | Used by libpng | [zlib](../third_party/zlib-LICENSE.txt) |
| [curl](https://curl.se/) (devkitPro's `switch-curl`) | The update check, WebDAV folders | [curl](../third_party/curl-LICENSE.txt) |
| [QR Code generator](https://github.com/nayuki/QR-Code-generator) 1.8.0, by Project Nayuki | Nextcloud's sign-in code | MIT ([its notice](../third_party/qrcodegen.h)) |
| [libsmb2](https://github.com/sahlberg/libsmb2) 6.0.0 | Network folders over SMB | [LGPL 2.1](../third_party/libsmb2-LGPL-2.1.txt) ([its notice](../third_party/libsmb2-COPYING.txt)) |
| [OunceVK](https://github.com/ouncebrew/ouncevk) (Mesa) | Drawing on the GPU (EGL and OpenGL ES) | [MIT](../third_party/Mesa-MIT.txt) ([Mesa's notes](../third_party/Mesa-license.rst)) |
| [libounce](https://github.com/ouncebrew/libounce) (a libnx fork, with mimalloc) | The Switch 2 system library | ISC: [libounce](../third_party/libounce-ISC.txt), [libnx](../third_party/libnx-ISC.txt); [MIT](../third_party/mimalloc-MIT.txt) (mimalloc) |
| [newlib](https://sourceware.org/newlib/) | The C library | [BSD and similar](../third_party/newlib-COPYING.txt) |

libsmb2 is linked statically under the LGPL 2.1: the script that builds it is in
`devkit/smb.Dockerfile` (KaiVideo's), and the rest of KaiPhotos' source is here, so
KaiPhotos can be rebuilt with a changed libsmb2 and relinked.

GCC's runtime (libgcc, libstdc++) is under the GPL 3 with its Runtime Library Exception.

This software is based in part on the work of the Independent JPEG Group.
