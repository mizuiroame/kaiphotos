# Privacy

- **No photo leaves the console.** Besides the network folder you set (below), the one thing KaiPhotos sends is the update
  check: at most once a day (Settings > About > Check once a day, on at first; off
  stops it), and when you choose **Look for an update**, an HTTPS request to GitHub's
  API (`api.github.com/repos/mizuiroame/kaiphotos/releases/latest`) with KaiPhotos'
  version in its User-Agent. If you then install a new version, its `KaiPhotos.nro`
  comes from GitHub's download hosts. Nothing else: no accounts, no statistics.
  GitHub sees the request like any web request (your address, the time). The
  network is started only for this, and not at all while the check is off.
- **The network folder** (Settings > Network folder) is only read: KaiPhotos lists
  its folders and reads its photos, over SMB (signed, unless you allow servers that
  don't sign) or WebDAV (HTTP or HTTPS; HTTPS certificates are always checked). Its
  address, user and password are in `config/network.txt`: a shared folder's password
  as its NT hash (it opens that share as the password does, but isn't the password),
  a WebDAV one only encoded (base64), because WebDAV's Basic sign-in needs the password
  itself. Use a user that can only read the photos. **Sign in to Nextcloud** asks
  your server (`/index.php/login/v2`) for a sign-in page, shows it as a QR code, and
  asks the server every 2 seconds, for up to 20 minutes, whether you allowed it; then
  it keeps the app password Nextcloud made (revoke it in Nextcloud's Security
  settings), never your own password. Its photos' thumbnails are copies
  on the card like any other's (below). Forget the network folder removes the address,
  user and password, and those thumbnails.
- **The console's captures** are read from `sdmc:/Nintendo/Album` on the card, as
  files, like your photos. Those in the console's memory are read only if Settings >
  Library > Captures in the console's memory is on (off at first), through the
  system's album service (`caps:a`), which is opened the first time they're read and
  only asked to list and read screenshots. Their thumbnails are kept on the card like
  any photo's (below), so they are **copies outside the console's memory**.
- **Photos are only read.** KaiPhotos writes in its own folder (`config`, next to the
  NRO) and nowhere else, except for making `sdmc:/photos` if you choose it on the
  first run and it isn't there.
- **Thumbnails** are kept in `config/thumbs`: they are small copies of your photos,
  **not encrypted**. Settings > Library says how much they take, limits them (512 MB
  at first, or none) and clears them.
- **The index** (`config/index-sd.bin`) has each photo's (and capture's) path, size,
  date and turn.
  Where photos were taken is never kept: it is read from the photo when its details
  show, and only shown if Settings > Display says so.
- **Favorites** (`config/favorites.txt`) are the photos' paths.
- Photos are untrusted files, and homebrew runs with wide access. Decoders are
  current versions, limits are checked before decoding (docs/formats.md), color
  profiles, text and XMP are not read, and the readers are fuzzed (docs/building.md).
