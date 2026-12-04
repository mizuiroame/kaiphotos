// Share on the local network's thumbnails (sharethumb.h).
#include "sharethumb.h"

#include <stdlib.h>

#include "fileio.h"
#include "img.h"
#include "imgload.h"
#include "orient.h"
#include "thumbstore.h"

void shareTurnPixels(const uint32_t *in, int w, int h, int orientation, uint32_t *out)
{
    bool swaps = orientSwaps(orientation);
    int uw = swaps ? h : w, uh = swaps ? w : h;
    for (int uy = 0; uy < uh; uy++)
        for (int ux = 0; ux < uw; ux++) {
            float fx, fy;
            orientToStored(orientation, (float)w, (float)h, (float)ux + 0.5f, (float)uy + 0.5f, &fx, &fy);
            int x = (int)fx, y = (int)fy;
            x = x < 0 ? 0 : x >= w ? w - 1 : x;
            y = y < 0 ? 0 : y >= h ? h - 1 : y;
            out[(size_t)uy * (size_t)uw + (size_t)ux] = in[(size_t)y * (size_t)w + (size_t)x];
        }
}

// The cached thumbnail's JPEG, or one made from the photo (and kept, as the grid's).
static uint8_t *storedThumb(const char *path, uint64_t key, size_t *size)
{
    uint8_t *jpeg = thumbStoreLoad(key, size);
    if (jpeg)
        return jpeg;
    FileError error;
    size_t data_size;
    uint8_t *data = fileRead(path, IMG_FILE_MAX, &data_size, &error);
    if (!data)
        return NULL;
    ImgRequest request = {.max_w = THUMB_SIDE, .max_h = THUMB_SIDE, .cover = true};
    ImgPixels px = {0};
    bool ok = imgDecode(data, data_size, &request, &px) == IMG_OK;
    free(data);
    if (ok && imgEncodeJpeg(px.px, px.w, px.h, THUMB_QUALITY, &jpeg, size))
        thumbStoreSave(key, jpeg, *size);
    if (ok)
        imgPixelsFree(&px);
    return jpeg;
}

uint8_t *shareThumbJpeg(const char *path, uint64_t key, int orientation, size_t *size)
{
    uint8_t *jpeg = storedThumb(path, key, size);
    orientation = orientClean(orientation);
    if (!jpeg || orientation == 1)
        return jpeg;
    ImgRequest request = {.max_w = THUMB_SIDE, .max_h = THUMB_SIDE};
    ImgPixels px = {0};
    bool ok = imgDecode(jpeg, *size, &request, &px) == IMG_OK;
    free(jpeg);
    jpeg = NULL;
    uint32_t *turned = ok ? malloc((size_t)px.w * (size_t)px.h * sizeof(*turned)) : NULL;
    if (turned) {
        shareTurnPixels(px.px, px.w, px.h, orientation, turned);
        bool swaps = orientSwaps(orientation);
        if (!imgEncodeJpeg(turned, swaps ? px.h : px.w, swaps ? px.w : px.h, THUMB_QUALITY, &jpeg, size))
            jpeg = NULL;
        free(turned);
    }
    if (ok)
        imgPixelsFree(&px);
    return jpeg;
}
