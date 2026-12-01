// Options for stb_image. image_impl.c and whoever includes it must agree.
#pragma once

// Photos come through img.h. stb reads GIFs for it (imggif.c), and the app's
// own pictures (PNG, inside it): fewer parsers means less attack surface.
#define STBI_ONLY_PNG
#define STBI_ONLY_GIF
// Images come from memory.
#define STBI_NO_STDIO
#define STBI_MAX_DIMENSIONS 16384
