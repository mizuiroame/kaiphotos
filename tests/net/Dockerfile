# The network folder's tests (tests/net): KaiPhotos' WebDAV and SMB code,
# built on the PC against servers in the same container, so one container
# does it all: Samba (smbd) and Apache's WebDAV, each with a user, read only.
# libsmb2 is the devkit's version (KaiVideo's smb/Dockerfile).
#   docker build -t kaiphotos-nettest tests/net
ARG HOST_IMAGE=kaiphotos-host:latest
FROM ${HOST_IMAGE}

ARG LIBSMB2_VERSION=6.0.0
ARG LIBSMB2_SHA256=c65a7a2b7a6e967a4fd5b6168fca4f1f7d0362a3510767700609c770e3ead1e8

RUN apt-get update && apt-get install -y --no-install-recommends samba apache2 apache2-utils libcurl4-openssl-dev \
      procps \
 && rm -rf /var/lib/apt/lists/*

WORKDIR /tmp/libsmb2
RUN curl -fsSL -o libsmb2.tar.gz "https://github.com/sahlberg/libsmb2/archive/refs/tags/v${LIBSMB2_VERSION}.tar.gz" \
 && echo "${LIBSMB2_SHA256}  libsmb2.tar.gz" | sha256sum -c - \
 && tar xzf libsmb2.tar.gz --strip-components=1 \
 && cmake -S . -B build -DCMAKE_INSTALL_PREFIX=/usr/local -DBUILD_SHARED_LIBS=OFF -DENABLE_EXAMPLES=OFF \
 && cmake --build build -j2 && cmake --install build && rm -rf /tmp/libsmb2

WORKDIR /src
