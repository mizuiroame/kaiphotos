#!/bin/sh
# The WebDAV folder for trying sending on the console: /davup/ (user kaiphotos,
# password 1234), writable, with the test photos (photos.py) and a folder
# "Many" of 24 coloured ones. Runs until the container is stopped:
#   docker run -d --rm --name kaiphotos-dav-test -m 512m -p 8097:80 \
#     -v D:/ns2homebrew/kaiphotos:/src -w /src/tests/net kaiphotos-nettest sh davtest.sh
# What the console sends ends up in /davup/KaiPhotos/ (see it with
#   docker exec kaiphotos-dav-test ls -l /tmp/kaiphotos_dav_test/dav/KaiPhotos).
set -e
UPLOAD=/tmp/kaiphotos_dav_test
mkdir -p /tmp/kaiphotos_dav_photos
sh servers.sh /tmp/kaiphotos_dav_photos "$UPLOAD"
python3 photos.py "$UPLOAD/dav" /tmp/kaiphotos_dav_sd
python3 - "$UPLOAD/dav/Many" <<'EOF'
import os, sys
from PIL import Image
os.makedirs(sys.argv[1], exist_ok=True)
for i in range(24):
    color = ((i * 47) % 256, (i * 91 + 60) % 256, (i * 23 + 120) % 256)
    Image.new("RGB", (800, 600), color).save(os.path.join(sys.argv[1], f"color_{i + 1:02d}.jpg"), quality=90)
EOF
chown -R www-data "$UPLOAD/dav"
echo "WebDAV ready on port 80 (/davup/)"
exec sleep infinity
