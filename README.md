# KaiPhotos

An **open-source homebrew photo viewer** for **Switch 2** running
[kaiHEN](https://github.com/ouncebrew/kaihen). Copy your photos to the microSD
card, or share a folder on your home network, and KaiPhotos shows them by date,
album and folder, with the console's own screenshots too. No photo is ever changed,
moved or deleted. It writes only when you ask it to: copies on the microSD, or photos
sent to your network folder, always as new files. Besides the network folder you set,
the only thing it asks is a daily question to GitHub for its latest version, which you
can turn off.

| Photos | Albums | Folders |
|--------|--------|---------|
| ![Photos by month](docs/screenshots/photos.png) | ![Albums](docs/screenshots/albums.png) | ![Folders](docs/screenshots/folders.png) |

| A photo | Its details | Zoomed in |
|---------|-------------|-----------|
| ![A photo](docs/screenshots/photo.png) | ![A photo's details](docs/screenshots/details.png) | ![A photo at 100 %](docs/screenshots/zoom.png) |

The photos in these pictures are drawn by a program, not real ones.

> KaiPhotos is an independent project. It is not affiliated with, endorsed by
> or sponsored by Nintendo. See the [legal notice](docs/legal.md).

## What it can do

- **JPEG** (progressive too), **PNG**, **WebP** and **GIF** (the first picture of
  animations), up to 200 megapixels, turned as their EXIF data says.
  [Formats and limits](docs/formats.md)
- **A timeline** by month or day, with the years at the side to jump to.
- **Albums** (the folders that have photos), **favorites** of its own, and folders.
- **The console's captures**: the screenshots the console saved on the microSD
  (`Nintendo/Album`) are an album of their own, **Captures**, and are in the timeline
  by the date in their names. Settings > Library > Console captures shows them
  there, only in their album, or not at all. **Captures in the console's memory**
  join them if you turn that row on (off at first): they are read through the
  system's album service, the way NXGallery's Switch 2 build reads them, and a
  capture both in the memory and on the card shows once.
- **A network folder**: a Windows shared folder or Samba (SMB), or a
  WebDAV folder (a NAS, Nextcloud). Settings > Network folder; **Sign in to Nextcloud**
  shows a code to open on your phone, and keeps only an app password that Nextcloud
  can revoke. Its photos join the
  timeline and its folders are albums. A shared folder's password is kept on the card
  as its NT hash; a WebDAV one is only encoded. KaiPhotos writes there only when you
  send photos to it (below); if you never will, use a user that can only read.
  [Privacy](docs/privacy.md)
- **Copy and share** (+ > Copy and share, or the arrow button over a photo): the photo
  picked, all those shown (the album or tab), or the favorites.
  - **Copy to the microSD**: photos from the console's memory or the network folder
    are copied into `KaiPhotos` in your photos' folder (Settings > Library > Copies on
    the microSD chooses another). Photos already on the card are left out.
  - **Send to the network folder**: photos from the card or the console's memory are
    written into the folder `KaiPhotos` at the network folder's top. Photos already
    in the network folder are left out.
  - **Share on the local network**: while its page is open, phones and computers on
    the same Wi-Fi open the address (or scan the QR code) to see the photos in a
    browser, as a grid with a full-size view, and download them, one or all. They
    can only look and download. Closing the page stops it. [Privacy](docs/privacy.md)
  - Each copy is a new file with a plain name (accents dropped, as the console hides
    other names); if the name is taken, `-2`, `-3`... is added. Nothing is ever
    replaced, changed or deleted. A panel shows how far it is, with a Stop.
- **Zoom to every pixel**: the part on the screen is read again at full detail.
- **A slideshow**, in order or shuffled, with a fade, and only wide photos if you like.
- **The photo's details**: camera, exposure and size. Where it was taken stays hidden
  until Settings says otherwise. [Privacy](docs/privacy.md)
- **Buttons and touch** for every control. [Controls](docs/controls.md)
- **In nine languages**: English, Spanish, French, Italian, Portuguese, German,
  Japanese, Chinese and Korean, and any other you add as a text file.
- **Tells you when there is a new version** (Settings > About), and installs it
  itself when it runs from `sdmc:/switch/`. See [Updates](#updates).

## Not in this version

- **No photo servers** (Immich, Google Photos, iCloud): only shared and WebDAV folders.
- **No videos**, and the pictures of an animation don't move. The console's video
  captures (`.mp4`) are not listed anywhere.
- **No HEIC or AVIF**: they are listed, with a message. Many iPhone photos are HEIC.
- **No editing, moving or deleting**, on purpose.
- Colors are shown as sRGB: color profiles (Display P3, Adobe RGB) and HDR are ignored.

## Install

1. Download `KaiPhotos.nro` from the latest release on the **[Releases](../../releases)** page.
2. In hbmenu, open **OunceShell** and start its FTP server. It shows the console's
   address and port.
3. Connect to it from your PC, make a `kaiphotos` folder inside the `switch` folder and
   copy `KaiPhotos.nro` into it, so it is `sdmc:/switch/kaiphotos/KaiPhotos.nro`.
4. Copy your photos to a folder on the card, for example `photos`, with their subfolders.
5. Open hbmenu (launch a game while holding **R**) and select **KaiPhotos**. The first
   time it asks where your photos are: `sdmc:/photos`, or another folder.

## Updates

Once a day at most (Settings > About > Check once a day, on at first), KaiPhotos asks
GitHub's API for its latest release: one HTTPS request to `api.github.com`, with
nothing about you or your photos. **Look for an update** asks at once.

- Installed from **Brewstore** (`sdmc:/brewstore/apps/...`): it only says a new version
  is out; Brewstore updates it.
- In **`sdmc:/switch/`** as `KaiPhotos.nro`: A on Look for an update downloads the new
  `KaiPhotos.nro` from the release, checks its size and SHA-256 against GitHub's, and
  puts it in place of the old one. It never replaces another file.
- Anywhere else, or under another name: it only says a new version is out.

Or replace `KaiPhotos.nro` with the new one by hand.

> **Don't take the microSD card out while kaiHEN is running.** Removing it means
> restarting the console, and kaiHEN has to be started again after that.

> **Use plain letters (A–Z, no accents) in file and folder names.** On Switch 2, names
> with accents (`á é ñ ü`), typographic quotes (`’`) or Japanese are hidden by the
> console's file system, in every app. Upload with
> [KaiDrop](https://github.com/mizuiroame/kaidrop), which gives the copies plain names.

KaiPhotos keeps its settings, favorites, index and thumbnails in a `config` folder next
to its NRO (`sdmc:/switch/kaiphotos/config`). An NRO in a folder of another name, or
straight in `switch`, gets a `kaiphotos/config` folder there.

## Documentation

- [Controls](docs/controls.md)
- [Formats and limits](docs/formats.md)
- [Privacy](docs/privacy.md), and [how to report a security problem](SECURITY.md)
- [Building and testing](docs/building.md)
- [Legal notice and licenses](docs/legal.md)

## License

KaiPhotos is released under the [MIT License](LICENSE). Copyright (c) 2026 Mizuiro.
It uses libjpeg-turbo, libpng, libwebp, stb, zlib and the Noto Sans font; the full list
is in [docs/legal.md](docs/legal.md). This software is based in part on the work of the
Independent JPEG Group.
