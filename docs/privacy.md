# Privacy

- **Nothing leaves the console.** This version has no network code at all.
- **Photos are only read.** KaiPhotos writes in its own folder (`config`, next to the
  NRO) and nowhere else, except for making `sdmc:/photos` if you choose it on the
  first run and it isn't there.
- **Thumbnails** are kept in `config/thumbs`: they are small copies of your photos,
  **not encrypted**. Settings > Library says how much they take, limits them (512 MB
  at first, or none) and clears them.
- **The index** (`config/index-sd.bin`) has each photo's path, size, date and turn.
  Where photos were taken is never kept: it is read from the photo when its details
  show, and only shown if Settings > Display says so.
- **Favorites** (`config/favorites.txt`) are the photos' paths.
- Photos are untrusted files, and homebrew runs with wide access. Decoders are
  current versions, limits are checked before decoding (docs/formats.md), color
  profiles, text and XMP are not read, and the readers are fuzzed (docs/building.md).
