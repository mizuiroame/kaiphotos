# The host image for KaiPhotos' tests, fuzzers and previews: the same decoder
# versions as the devkit (devkit/Dockerfile), built twice: /opt/asan with the
# sanitizers and no SIMD, so a bad read in a decoder is seen, and /opt/plain
# as they ship. The flags come at make time: configure's test programs hang with
# GCC 12's ASan on kernels with high mmap entropy.
#   docker build -t kaiphotos-host tests
ARG HOST_IMAGE=debian:bookworm-slim
FROM ${HOST_IMAGE}

ARG JPEG_VERSION=3.2.1
ARG JPEG_SHA256=c27ad72a68da151177929aa969ae773a2da5ac2af9ce946079314fdac8cece7f
ARG PNG_VERSION=1.6.59
ARG PNG_SHA256=d80dd2a38a37f803cb9b6ac7b14bd6e74ddc3b654780a8380bdf93523fdb4389
ARG WEBP_VERSION=1.6.0
ARG WEBP_SHA256=e4ab7009bf0629fd11982d4c2aa83964cf244cffba7347ecd39019a9e38c4564
ARG JOBS=3

RUN apt-get update && apt-get install -y --no-install-recommends gcc make libc6-dev util-linux ca-certificates cmake ninja-build nasm curl xz-utils file \
      zlib1g-dev python3 python3-pil fonts-dejavu-core \
 && rm -rf /var/lib/apt/lists/*

WORKDIR /tmp/images
RUN curl -fsSL -o jpeg.tar.gz "https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/${JPEG_VERSION}/libjpeg-turbo-${JPEG_VERSION}.tar.gz" \
 && echo "${JPEG_SHA256}  jpeg.tar.gz" | sha256sum -c - \
 && curl -fsSL -o png.tar.xz "https://downloads.sourceforge.net/project/libpng/libpng16/${PNG_VERSION}/libpng-${PNG_VERSION}.tar.xz" \
 && echo "${PNG_SHA256}  png.tar.xz" | sha256sum -c - \
 && curl -fsSL -o webp.tar.gz "https://storage.googleapis.com/downloads.webmproject.org/releases/webp/libwebp-${WEBP_VERSION}.tar.gz" \
 && echo "${WEBP_SHA256}  webp.tar.gz" | sha256sum -c - \
 && mkdir jpeg png webp \
 && tar xf jpeg.tar.gz -C jpeg --strip-components=1 \
 && tar xf png.tar.xz -C png --strip-components=1 \
 && tar xf webp.tar.gz -C webp --strip-components=1

RUN set -e; for kind in asan plain; do \
      if [ $kind = asan ]; then flags="-g -O1 -fsanitize=address -fno-omit-frame-pointer"; simd=0; webp="--disable-sse2 --disable-sse4.1"; \
      else flags="-O2"; simd=1; webp=""; fi; \
      cmake -G Ninja -S jpeg -B jpeg/$kind -DCMAKE_BUILD_TYPE=None -DCMAKE_C_FLAGS="$flags" -DENABLE_SHARED=0 \
        -DWITH_TURBOJPEG=0 -DWITH_SIMD=$simd -DWITH_TOOLS=0 -DWITH_TESTS=0 -DWITH_ARITH_ENC=0; \
      cmake --build jpeg/$kind -j $JOBS --target jpeg-static; \
      mkdir -p /opt/$kind/lib /opt/$kind/include; \
      cp jpeg/$kind/libjpeg.a /opt/$kind/lib/; \
      cp jpeg/$kind/jconfig.h jpeg/src/jpeglib.h jpeg/src/jmorecfg.h jpeg/src/jerror.h /opt/$kind/include/; \
      mkdir png/$kind && cd png/$kind && ../configure --prefix=/opt/$kind --disable-shared --enable-hardware-optimizations=no \
        && make CFLAGS="$flags" -j$JOBS libpng16.la && make CFLAGS="$flags" install-libLTLIBRARIES install-data && ln -sf libpng16.a /opt/$kind/lib/libpng.a; \
      cd /tmp/images; mkdir webp/$kind && cd webp/$kind && ../configure --prefix=/opt/$kind --disable-shared --disable-libwebpmux \
        --disable-libwebpdemux --disable-png --disable-jpeg --disable-tiff --disable-gif --disable-gl --disable-sdl --disable-threading $webp \
        && make CFLAGS="$flags" -j$JOBS -C sharpyuv && make CFLAGS="$flags" -j$JOBS -C src && make CFLAGS="$flags" -C sharpyuv install && make CFLAGS="$flags" -C src install; \
      cd /tmp/images; \
    done; rm -rf /tmp/images
WORKDIR /src
