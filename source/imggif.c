// The first picture of a GIF, with stb_image (which says it gives no security
// promises: its limits are small, and the fuzzer tries it).
#include <limits.h>

#include "image_config.h"
#include "img_internal.h"
#include "stb_image.h"

ImgError imgGifDecode(const uint8_t *data, size_t size, ImgWork *work)
{
    int w = 0, h = 0, channels = 0;
    if (size > INT_MAX || !stbi_info_from_memory(data, (int)size, &w, &h, &channels) || w != work->info->w ||
        h != work->info->h)
        return IMG_ERR_DAMAGED;
    stbi_uc *rgba = stbi_load_from_memory(data, (int)size, &w, &h, &channels, 4);
    if (!rgba)
        return IMG_ERR_DAMAGED;
    const ImgPlan *plan = &work->plan;
    ImgScaler scaler;
    ImgError error = IMG_ERR_DAMAGED;
    if (w == work->info->w && h == work->info->h) {
        error = imgScalerInit(&scaler, plan->w, plan->h, work->px, plan->out_w, plan->out_h) ? IMG_OK : IMG_ERR_MEMORY;
        for (int y = plan->y; error == IMG_OK && y < plan->y + plan->h; y++) {
            uint8_t *row = rgba + ((size_t)y * (size_t)w + (size_t)plan->x) * 4;
            imgFlatten(row, (size_t)plan->w);
            imgScalerRow(&scaler, row);
        }
        if (error == IMG_OK)
            imgScalerFree(&scaler);
    }
    stbi_image_free(rgba);
    return error;
}
