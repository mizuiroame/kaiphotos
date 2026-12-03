#!/bin/sh
# Starts the test servers in this container (tests/net/Dockerfile), over the
# photos in $1: Samba's share "photos" and Apache's WebDAV at /dav/, both read
# only, user kaiphotos, password 1234 (and "guest" share without a user).
# $2: empty folders anyone may write to: Samba's "upload" and WebDAV's /davup/,
# for sending photos (only there, so the photos' own stay read only).
set -e
PHOTOS=$1
UPLOAD=$2
rm -rf "$UPLOAD" && mkdir -p "$UPLOAD/smb" "$UPLOAD/dav" && chmod 777 "$UPLOAD/smb" "$UPLOAD/dav"
useradd -M -s /usr/sbin/nologin kaiphotos 2>/dev/null || true
printf '1234\n1234\n' | smbpasswd -s -a kaiphotos >/dev/null
cat > /etc/samba/smb.conf <<EOF
[global]
  server role = standalone server
  map to guest = never
  server min protocol = SMB2_10
  server signing = mandatory
  log file = /tmp/smbd.log
[photos]
  path = $PHOTOS
  read only = yes
  valid users = kaiphotos
[upload]
  path = $UPLOAD/smb
  read only = no
  valid users = kaiphotos
  create mask = 0666
EOF
smbd -D
htpasswd -bc /etc/apache2/dav.passwd kaiphotos 1234 2>/dev/null
cat > /etc/apache2/conf-available/kaiphotos-dav.conf <<EOF
Alias /dav $PHOTOS
<Directory $PHOTOS>
  Dav On
  AuthType Basic
  AuthName "KaiPhotos test"
  AuthUserFile /etc/apache2/dav.passwd
  <Limit GET HEAD OPTIONS PROPFIND>
    Require valid-user
  </Limit>
  <LimitExcept GET HEAD OPTIONS PROPFIND>
    Require all denied
  </LimitExcept>
</Directory>
DavLockDB /tmp/kaiphotos_davlock
Alias /davup $UPLOAD/dav
<Directory $UPLOAD/dav>
  Dav On
  AuthType Basic
  AuthName "KaiPhotos test"
  AuthUserFile /etc/apache2/dav.passwd
  Require valid-user
</Directory>
EOF
a2enmod -q dav dav_fs auth_basic >/dev/null
a2enconf -q kaiphotos-dav >/dev/null
chmod -R a+rX "$PHOTOS"
apachectl start
sleep 1
