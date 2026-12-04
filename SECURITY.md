# Security policy

Only the [latest release](../../releases/latest) gets security fixes.

Please don't open a public issue for a security problem: report it privately on the
repository's **Security** tab, with the version, what you did and, if you can, the
photo that shows it (or how to make one like it: don't send private photos).

In scope: KaiPhotos' own code and how it uses its libraries. For instance, a photo, its
EXIF data, a damaged index or a network folder's answer that can crash it, make it run code, or read or write files
it shouldn't, or an update that installs something other than KaiPhotos' own
release. Out of scope: kaiHEN, the console's system software, and bugs of a bundled
library alone (please report those upstream too).

How it keeps that small: docs/privacy.md and docs/formats.md. Besides the network folder
you set (SMB or WebDAV, only listed and read; HTTPS certificates always checked; its
listings and Nextcloud's sign-in answers fuzzed like the files), and Share on the local
network (a read-only web server, only while its page is open: GET and HEAD of a fixed
list of routes, photos by number only, its request parser tested and fuzzed), its only
network use is the update check (once a day at most, off in Settings > About): one HTTPS request to
GitHub's API, and, if you install, the release's `KaiPhotos.nro`, accepted only from
`github.com/mizuiroame/kaiphotos/releases/download/...` with GitHub's SHA-256, and put
only in place of `sdmc:/switch/.../KaiPhotos.nro`.
