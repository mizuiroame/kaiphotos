# Menus

How the + menu and Settings are laid out since 1.1, and how they were before.
Pictures of each page: `testcopy/menus-preview/` (made by `make -C tests/preview`).

## The rules

- The + menu's first page lists what people do most, in this order: look at the
  photos (View), play them (Slideshow), mark them (Favorites), copy and share them,
  then where they come from (Sources). Settings and Exit follow, after a thin line,
  as in KaiCards' grouped menu.
- Each group has an arrow and opens its own page, with a Back pill; B goes back to
  the first page, on the group's row. + asks to exit from any page.
- A row with a value (‹ Newest first ›) is a choice: ← / → change it, and so do A
  and a tap (the next one). A row with an arrow opens a page or a panel.
- Settings keeps KaiPlayer's pages and order: Library, then the sources' pages
  (Network folder), then Slideshow (KaiPlayer's Playback), Display, About.
- On every page, the rows that choose come first, then those that do something,
  and those that remove something last.
- Every control on the screen has a button too, and its badge shows next to it or
  in the help line. The preview fails when one doesn't (tests/preview/preview_paths.c).

## + menu

Before (1.1 as tested on the console, 2026-12-03):

    KaiPhotos 1.1.0
    ├── Look for photos again
    ├── Slideshow ›
    │   ├── Play these photos
    │   ├── Play these photos shuffled
    │   └── Play the favorites
    ├── View ›
    │   ├── Order ‹ › / Groups ‹ › / Size ‹ ›
    ├── Copy and share ›
    │   ├── Photos ‹ This photo | Those shown (N) | Favorites (N) ›
    │   ├── Copy to the microSD
    │   ├── Send to the network folder
    │   └── Share on the local network      (only in the separate SHARE=1 test build)
    ├── Settings
    └── Exit KaiPhotos › Exit / Cancel

After:

    KaiPhotos 1.1.0
    ├── View ›
    │   ├── Order ‹ Newest first | Oldest first | By name ›
    │   ├── Groups ‹ By month | By day | Not grouped ›
    │   └── Size ‹ Small | Medium | Large ›
    ├── Slideshow ›
    │   ├── Play these photos
    │   ├── Play these photos shuffled
    │   └── Play the favorites
    ├── Favorites ›
    │   ├── Add this photo to the favorites      (or Remove..., when a photo is picked)
    │   └── Show the favorites                   (opens the Favorites tab)
    ├── Copy and share ›
    │   ├── Photos ‹ This photo | Those shown (N) | Favorites (N) ›
    │   ├── Copy to the microSD
    │   ├── Send to the network folder
    │   └── Share on the local network
    ├── Sources ›
    │   ├── Look for photos again
    │   ├── Photos folder ›                      (the folder picker; Cancel comes back here)
    │   ├── Console captures ‹ In Photos and Albums | Album only | Off ›
    │   └── Network folder ›                     (Settings > Network folder; Back comes back here)
    ├── ─────────
    ├── Settings
    └── Exit KaiPhotos › Exit / Cancel

What changed: "Look for photos again" moved from the first row into Sources, with
the photos' folder, the captures and the network folder, which were only in
Settings before; Favorites is a group of its own (before, only Y, a held finger or
the viewer's star); View comes first and Slideshow second; a line sets Settings and
Exit apart.

## Settings

Before:

    Settings
    ├── Library ›        Photos folder, Copies on the microSD, Console captures,
    │                    Captures in the console's memory, Look for photos again,
    │                    Thumbnails kept, at most, Clear the thumbnails
    ├── Network folder › Address, User and password, Sign in to Nextcloud,
    │                    Test the connection, Servers that don't sign (SMB),
    │                    Forget the network folder
    ├── Slideshow ›      Time for each photo, Order of the slideshow, Transition, Only wide photos
    ├── Display ›        Language, Accent color, Background, Background blur, Clock,
    │                    Photo quality, Show where photos were taken
    └── About ›          Credits and licenses, Check once a day, Look for an update

After: the same pages in the same order (KaiPlayer's). One page changed, so its
switch sits with the other choices, before what tests and what forgets:

    ├── Network folder › Address, User and password, Sign in to Nextcloud,
    │                    Servers that don't sign (SMB), Test the connection,
    │                    Forget the network folder

## The photo's top bar

Before, its five round buttons showed only icons; Copy and share had no button at
all, and the help line left some out when it didn't fit. Now each shows its button:

    [ZL] Copy and share   [Y] favorite   [X] details   [RS] turn   [ZR] slideshow

and the help line keeps only what isn't on the bar: ← / → photo, ↑ zoom, A 100 %,
− bars, B back.
