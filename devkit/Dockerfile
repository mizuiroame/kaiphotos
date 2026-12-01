# KaiPhotos' devkit: the image decoders, current, for Switch 2. The portlibs
# carry old ones (libjpeg-turbo 2.1.2, libpng 1.6.48, libwebp 1.0.2, with known
# bugs in what reads untrusted pictures); these go to the Switch 2 portlibs,
# which come first in every include and library path.
#   docker build -t kaiphotos-devkit devkit
# libjpeg-turbo's signatures and libwebp's and libpng's sums were checked against
# GitHub's asset digests and Homebrew's formulas when they were pinned.
ARG DEVKIT_IMAGE=kaivideo-devkit:latest
FROM ${DEVKIT_IMAGE}

ARG JPEG_VERSION=3.2.1
ARG JPEG_SHA256=c27ad72a68da151177929aa969ae773a2da5ac2af9ce946079314fdac8cece7f
ARG PNG_VERSION=1.6.59
ARG PNG_SHA256=d80dd2a38a37f803cb9b6ac7b14bd6e74ddc3b654780a8380bdf93523fdb4389
ARG WEBP_VERSION=1.6.0
ARG WEBP_SHA256=e4ab7009bf0629fd11982d4c2aa83964cf244cffba7347ecd39019a9e38c4564
ARG JOBS=3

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

# NEON is always there on this CPU: the assembler is GCC's (intrinsics).
RUN . /opt/devkitpro/switch2vars.sh \
 && aarch64-none-elf-cmake -G Ninja -S jpeg -B jpeg/build \
      -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$PORTLIBS_PREFIX" -DCMAKE_INSTALL_LIBDIR=lib \
      -DCMAKE_SYSTEM_PROCESSOR=aarch64 \
      -DCMAKE_C_FLAGS="$CFLAGS $CPPFLAGS -fstack-protector-strong" \
      -DENABLE_SHARED=0 -DENABLE_STATIC=1 -DWITH_TURBOJPEG=0 -DWITH_SIMD=1 -DREQUIRE_SIMD=1 \
      -DNEON_INTRINSICS=1 -DWITH_TOOLS=0 -DWITH_TESTS=0 -DWITH_ARITH_ENC=0 \
 && cmake --build jpeg/build -j "$JOBS" --target jpeg-static \
 && cp jpeg/build/libjpeg.a "$PORTLIBS_PREFIX/lib/" \
 && cp jpeg/build/jconfig.h jpeg/src/jpeglib.h jpeg/src/jmorecfg.h jpeg/src/jerror.h "$PORTLIBS_PREFIX/include/"

RUN . /opt/devkitpro/switch2vars.sh \
 && cd png && ./configure --host=aarch64-none-elf --prefix="$PORTLIBS_PREFIX" --disable-shared --enable-static \
      --enable-arm-neon=yes CFLAGS="$CFLAGS -fstack-protector-strong" CPPFLAGS="$CPPFLAGS" LDFLAGS="$LDFLAGS" \
 && make -j"$JOBS" libpng16.la && make install-libLTLIBRARIES install-data \
 && ln -sf libpng16.a "$PORTLIBS_PREFIX/lib/libpng.a"

RUN . /opt/devkitpro/switch2vars.sh \
 && cd webp && ./configure --host=aarch64-none-elf --prefix="$PORTLIBS_PREFIX" --disable-shared --enable-static \
      --disable-libwebpmux --disable-libwebpdemux --disable-libwebpextras --disable-png --disable-jpeg --disable-tiff \
      --disable-gif --disable-gl --disable-sdl --disable-wic --disable-threading \
      CFLAGS="$CFLAGS -fstack-protector-strong" CPPFLAGS="$CPPFLAGS" LDFLAGS="$LDFLAGS" \
 && make -j"$JOBS" -C sharpyuv && make -j"$JOBS" -C src \
 && make -C sharpyuv install && make -C src install \
 && mkdir -p "$PORTLIBS_PREFIX/share/licenses/kaiphotos" \
 && cp /tmp/images/webp/COPYING "$PORTLIBS_PREFIX/share/licenses/kaiphotos/libwebp-COPYING" \
 && cp /tmp/images/png/LICENSE "$PORTLIBS_PREFIX/share/licenses/kaiphotos/libpng-LICENSE" \
 && cp /tmp/images/jpeg/LICENSE.md "$PORTLIBS_PREFIX/share/licenses/kaiphotos/libjpeg-turbo-LICENSE.md" \
 && cp /tmp/images/jpeg/README.ijg "$PORTLIBS_PREFIX/share/licenses/kaiphotos/libjpeg-README.ijg" \
 && rm -rf /tmp/images
WORKDIR /src
