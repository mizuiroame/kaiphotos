// Share on the local network's thumbnails (shareserver.h's ShareFiles.thumb):
// the one kept in the cache (thumbstore.h), or one made from the photo and
// kept, as the grids' are; then turned upright, since a browser can't turn it.
#pragma once

#include <stddef.h>
#include <stdint.h>

// Photo path's thumbnail, upright, as a JPEG to free; NULL if it can't be read.
uint8_t *shareThumbJpeg(const char *path, uint64_t key, int orientation, size_t *size);

// The w x h pixels turned upright for an EXIF orientation, into out (as many
// pixels; its sides swap for 5 to 8). Pure, for the tests.
void shareTurnPixels(const uint32_t *in, int w, int h, int orientation, uint32_t *out);
