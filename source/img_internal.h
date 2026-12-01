// Shared by the decoders (img*.c), not for the rest of the app.
#pragma once

#include "img.h"
#include "imgscale.h"

// Seen through an alpha channel: a middle gray, where both black and white drawings show.
#define IMG_BEHIND_ALPHA 0x60

typedef struct {
    const ImgInfo *info;
    ImgPlan plan;
    const volatile bool *cancel;
    uint64_t deadline_ms;
    uint32_t *px;  // plan.out_w x plan.out_h, the decoders fill it.
} ImgWork;

// True when the work should stop (cancelled, or too long).
bool imgWorkStop(const ImgWork *work);
// Lays RGBA pixels over the gray, in place.
void imgFlatten(uint8_t *rgba, size_t count);

ImgError imgJpegDecode(const uint8_t *data, size_t size, ImgWork *work);
ImgError imgPngDecode(const uint8_t *data, size_t size, ImgWork *work);
ImgError imgWebpDecode(const uint8_t *data, size_t size, ImgWork *work);
ImgError imgGifDecode(const uint8_t *data, size_t size, ImgWork *work);
