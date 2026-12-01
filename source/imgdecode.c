// The way in to the decoders: the limits, what part comes out and how big, and
// which decoder does it.
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "img_internal.h"

#define ROWS_OVERHEAD (4u << 20)  // Row buffers and the decoders' own state.

uint64_t imgNowMs(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

bool imgWorkStop(const ImgWork *work)
{
    return (work->cancel && __atomic_load_n(work->cancel, __ATOMIC_RELAXED)) || imgNowMs() >= work->deadline_ms;
}

void imgFlatten(uint8_t *p, size_t count)
{
    for (size_t i = 0; i < count; i++, p += 4) {
        unsigned a = p[3];
        if (a == 255)
            continue;
        for (int c = 0; c < 3; c++)
            p[c] = (uint8_t)((p[c] * a + IMG_BEHIND_ALPHA * (255 - a) + 127) / 255);
        p[3] = 255;
    }
}

static int clampInt(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

// A part of the picture at 1/denom.
static bool planRegion(const ImgInfo *info, const ImgRequest *r, ImgPlan *out)
{
    if (r->rx >= info->w || r->ry >= info->h || r->rw > IMG_SIDE_MAX || r->rh > IMG_SIDE_MAX)
        return false;
    int denom = r->denom > 0 ? r->denom : 1;
    int x0 = clampInt(r->rx, 0, info->w - 1) / 8 * 8, y0 = clampInt(r->ry, 0, info->h - 1) / 8 * 8;
    int64_t x1 = (int64_t)r->rx + r->rw, y1 = (int64_t)r->ry + r->rh;
    x1 = x1 > info->w ? info->w : x1;
    y1 = y1 > info->h ? info->h : y1;
    if (x1 <= x0 || y1 <= y0)
        return false;
    *out = (ImgPlan){x0, y0, (int)x1 - x0, (int)y1 - y0, 0, 0};
    out->out_w = (out->w + denom - 1) / denom;
    out->out_h = (out->h + denom - 1) / denom;
    return out->out_w <= IMG_OUT_SIDE_MAX && out->out_h <= IMG_OUT_SIDE_MAX;
}

// The middle that has the box's shape, or the whole picture.
static void planWhole(const ImgInfo *info, const ImgRequest *r, int max_w, int max_h, ImgPlan *out)
{
    *out = (ImgPlan){0, 0, info->w, info->h, 0, 0};
    if (r->cover) {
        if ((int64_t)info->w * max_h > (int64_t)info->h * max_w)
            out->w = clampInt((int)((int64_t)info->h * max_w / max_h), 1, info->w);
        else
            out->h = clampInt((int)((int64_t)info->w * max_h / max_w), 1, info->h);
        out->x = (info->w - out->w) / 2 / 8 * 8;
        out->y = (info->h - out->h) / 2 / 8 * 8;
    }
    double sx = (double)max_w / out->w, sy = (double)max_h / out->h, s = sx < sy ? sx : sy;
    if (s > 1.0)
        s = 1.0;
    out->out_w = clampInt((int)(out->w * s + 0.5), 1, out->w < max_w ? out->w : max_w);
    out->out_h = clampInt((int)(out->h * s + 0.5), 1, out->h < max_h ? out->h : max_h);
}

bool imgPlan(const ImgInfo *info, const ImgRequest *r, ImgPlan *out)
{
    if (info->w <= 0 || info->h <= 0)
        return false;
    if (r->rw > 0 && r->rh > 0)
        return planRegion(info, r, out);
    if (r->max_w <= 0 || r->max_h <= 0)
        return false;
    planWhole(info, r, clampInt(r->max_w, 1, IMG_OUT_SIDE_MAX), clampInt(r->max_h, 1, IMG_OUT_SIDE_MAX), out);
    return true;
}

ImgError imgCheckLimits(const ImgInfo *info, const ImgRequest *request, uint64_t *peak)
{
    uint64_t pixels = (uint64_t)info->w * (uint64_t)info->h;
    *peak = 0;
    if (info->w <= 0 || info->h <= 0)
        return IMG_ERR_DAMAGED;
    if (info->w > IMG_SIDE_MAX || info->h > IMG_SIDE_MAX || pixels > IMG_PIXELS_MAX)
        return IMG_ERR_TOO_BIG;
    bool whole = (info->type == IMG_PNG && info->interlaced) || (info->type == IMG_WEBP && info->lossless);
    if (whole && pixels > IMG_WHOLE_PIXELS_MAX)
        return IMG_ERR_TOO_BIG;
    if (info->type == IMG_GIF && pixels > IMG_GIF_PIXELS_MAX)
        return IMG_ERR_TOO_BIG;
    if (info->progressive && info->coefficients > IMG_COEFFICIENTS_MAX)
        return IMG_ERR_TOO_BIG;
    ImgPlan plan;
    if (!imgPlan(info, request, &plan))
        return IMG_ERR_DAMAGED;
    *peak = (uint64_t)plan.out_w * (uint64_t)plan.out_h * 4 + (uint64_t)info->w * 64 + ROWS_OVERHEAD;
    if (info->progressive)
        *peak += info->coefficients;
    if (whole)
        *peak += pixels * 4;
    else if (info->type == IMG_WEBP)
        *peak += pixels * 2;  // Its alpha, and what it keeps of it.
    if (info->type == IMG_GIF)
        *peak += pixels * 9;  // Two pictures and a byte a pixel.
    return IMG_OK;
}

ImgError imgDecode(const uint8_t *data, size_t size, const ImgRequest *request, ImgPixels *out)
{
    memset(out, 0, sizeof(*out));
    ImgInfo info;
    if (size > IMG_FILE_MAX)
        return IMG_ERR_TOO_BIG;
    ImgError error = imgProbe(data, size, &info);
    uint64_t peak;
    if (error == IMG_OK)
        error = imgCheckLimits(&info, request, &peak);
    if (error != IMG_OK)
        return error;
    ImgWork work = {.info = &info, .cancel = request->cancel};
    work.deadline_ms = imgNowMs() + (request->time_limit_ms ? request->time_limit_ms : IMG_TIME_LIMIT_MS);
    if (!imgPlan(&info, request, &work.plan))
        return IMG_ERR_DAMAGED;
    work.px = calloc((size_t)work.plan.out_w * (size_t)work.plan.out_h, sizeof(uint32_t));
    if (!work.px)
        return IMG_ERR_MEMORY;
    switch (info.type) {
    case IMG_JPEG: error = imgJpegDecode(data, size, &work); break;
    case IMG_PNG: error = imgPngDecode(data, size, &work); break;
    case IMG_WEBP: error = imgWebpDecode(data, size, &work); break;
    case IMG_GIF: error = imgGifDecode(data, size, &work); break;
    default: error = IMG_ERR_FORMAT; break;
    }
    if (error != IMG_OK) {
        free(work.px);
        return error;
    }
    *out = (ImgPixels){work.px, work.plan.out_w, work.plan.out_h, work.plan.x, work.plan.y, work.plan.w, work.plan.h};
    return IMG_OK;
}

void imgPixelsFree(ImgPixels *px)
{
    free(px->px);
    memset(px, 0, sizeof(*px));
}
