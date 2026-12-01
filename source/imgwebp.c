// WebP with libwebp, which crops and scales as it decodes. Of an animation,
// its first picture.
#include <string.h>

#include <webp/decode.h>

#include "img_internal.h"

#define STEP (256u << 10)  // Bytes given at a time, so a cancelled picture stops.

static ImgError fromStatus(VP8StatusCode status)
{
    switch (status) {
    case VP8_STATUS_OK: return IMG_OK;
    case VP8_STATUS_OUT_OF_MEMORY: return IMG_ERR_MEMORY;
    case VP8_STATUS_UNSUPPORTED_FEATURE: return IMG_ERR_FORMAT;
    default: return IMG_ERR_DAMAGED;
    }
}

static void configure(WebPDecoderConfig *config, ImgWork *work)
{
    const ImgPlan *plan = &work->plan;
    WebPDecoderOptions *o = &config->options;
    if (plan->w != work->info->w || plan->h != work->info->h) {
        o->use_cropping = 1;
        o->crop_left = plan->x;
        o->crop_top = plan->y;
        o->crop_width = plan->w;
        o->crop_height = plan->h;
    }
    if (plan->out_w != plan->w || plan->out_h != plan->h) {
        o->use_scaling = 1;
        o->scaled_width = plan->out_w;
        o->scaled_height = plan->out_h;
    }
    config->output.colorspace = MODE_RGBA;
    config->output.is_external_memory = 1;
    config->output.u.RGBA.rgba = (uint8_t *)work->px;
    config->output.u.RGBA.stride = plan->out_w * 4;
    config->output.u.RGBA.size = (size_t)plan->out_w * (size_t)plan->out_h * 4;
}

ImgError imgWebpDecode(const uint8_t *data, size_t size, ImgWork *work)
{
    WebPDecoderConfig config;
    if (!WebPInitDecoderConfig(&config))
        return IMG_ERR_MEMORY;
    if (work->info->frame_size) {
        data += work->info->frame_offset;
        size -= work->info->frame_offset;
        if (size > work->info->frame_size)
            size = work->info->frame_size;
    }
    ImgError error = fromStatus(WebPGetFeatures(data, size, &config.input));
    if (error != IMG_OK)
        return error;
    if (config.input.width != work->info->w || config.input.height != work->info->h || config.input.has_animation)
        return IMG_ERR_DAMAGED;  // Not the picture that was checked.
    configure(&config, work);
    WebPIDecoder *decoder = WebPIDecode(NULL, 0, &config);
    if (!decoder)
        return IMG_ERR_MEMORY;
    VP8StatusCode status = VP8_STATUS_SUSPENDED;
    for (size_t have = 0; status == VP8_STATUS_SUSPENDED && have < size;) {
        if (imgWorkStop(work)) {
            WebPIDelete(decoder);
            return IMG_ERR_CANCELLED;
        }
        have = size - have > STEP ? have + STEP : size;
        status = WebPIUpdate(decoder, data, have);
    }
    WebPIDelete(decoder);
    WebPFreeDecBuffer(&config.output);
    if (status != VP8_STATUS_OK)
        return fromStatus(status);
    imgFlatten((uint8_t *)work->px, (size_t)work->plan.out_w * (size_t)work->plan.out_h);
    return IMG_OK;
}
