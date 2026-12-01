// JPEG with libjpeg-turbo: scaled in its DCT, only the part wanted, and the
// rest of the way by averaging.
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <jpeglib.h>
#include <jerror.h>

#include "img_internal.h"

typedef struct {
    struct jpeg_error_mgr base;
    jmp_buf jump;
    ImgError error;
} Errors;

typedef struct {
    struct jpeg_progress_mgr base;
    const ImgWork *work;
} Progress;

// Everything a decode holds, freed in one place whatever way it ends.
typedef struct {
    struct jpeg_decompress_struct c;
    Errors errors;
    Progress progress;
    ImgScaler scaler;
    uint8_t *row;    // A row as libjpeg gives it, RGBX or CMYK.
    int skip;        // Pixels of it before the part wanted.
    int top, rows;   // The part wanted, in scaled rows,
    int part_w;      // and its width in scaled pixels.
    ImgPlan plan;    // What's decoded: the plan's output never exceeds the scaled part.
} Job;

static void onError(j_common_ptr c)
{
    Errors *e = (Errors *)c->err;
    if (e->error == IMG_OK)
        e->error = c->err->msg_code == JERR_OUT_OF_MEMORY ? IMG_ERR_MEMORY : IMG_ERR_DAMAGED;
    longjmp(e->jump, 1);
}

static void onMessage(j_common_ptr c)
{
    (void)c;  // Never to a console that isn't there.
}

static void stopWith(j_common_ptr c, ImgError error)
{
    ((Errors *)c->err)->error = error;
    longjmp(((Errors *)c->err)->jump, 1);
}

// Between passes: too many of them (a few bytes can ask for hundreds), or nobody waits any more.
static void onProgress(j_common_ptr c)
{
    Progress *p = (Progress *)c->progress;
    j_decompress_ptr d = (j_decompress_ptr)c;
    uint64_t pixels = (uint64_t)d->image_width * d->image_height;
    if (d->input_scan_number > IMG_SCANS_MAX || (uint64_t)d->input_scan_number * pixels > IMG_SCAN_PIXELS_MAX)
        stopWith(c, IMG_ERR_DAMAGED);
    if (imgWorkStop(p->work))
        stopWith(c, IMG_ERR_CANCELLED);
}

static int scaled(int v, int denom)
{
    return (v + denom - 1) / denom;
}

// The smallest DCT scale that still has enough pixels for the output.
static int pickDenominator(const ImgPlan *plan)
{
    for (int denom = 8; denom > 1; denom /= 2)
        if (plan->w / denom >= plan->out_w && plan->h / denom >= plan->out_h)
            return denom;
    return 1;
}

static void setUp(Job *job, const uint8_t *data, size_t size, ImgWork *work)
{
    struct jpeg_decompress_struct *c = &job->c;
    jpeg_mem_src(c, data, (unsigned long)size);
    jpeg_read_header(c, TRUE);
    if ((int)c->image_width != work->info->w || (int)c->image_height != work->info->h)
        stopWith((j_common_ptr)c, IMG_ERR_DAMAGED);  // Not the size that was checked.
    if (c->num_components == 4) {
        c->out_color_space = JCS_CMYK;
    } else {
        c->out_color_space = JCS_EXT_RGBX;
    }
    int denom = pickDenominator(&work->plan);
    c->scale_num = 1;
    c->scale_denom = (unsigned)denom;
    c->dct_method = JDCT_ISLOW;
    jpeg_start_decompress(c);

    const ImgPlan *plan = &work->plan;
    int left = plan->x / denom;
    job->top = plan->y / denom;
    job->part_w = scaled(plan->x + plan->w, denom) - left;
    job->rows = scaled(plan->y + plan->h, denom) - job->top;
    if (left + job->part_w > (int)c->output_width)
        job->part_w = (int)c->output_width - left;
    if (job->top + job->rows > (int)c->output_height)
        job->rows = (int)c->output_height - job->top;
    if (job->part_w < plan->out_w || job->rows < plan->out_h)
        stopWith((j_common_ptr)c, IMG_ERR_DAMAGED);
    job->skip = left;
    if (job->part_w < (int)c->output_width) {
        JDIMENSION x = (JDIMENSION)left, w = (JDIMENSION)job->part_w;
        jpeg_crop_scanline(c, &x, &w);
        job->skip = left - (int)x;
    }
    if (job->skip < 0 || job->skip + job->part_w > (int)c->output_width)
        stopWith((j_common_ptr)c, IMG_ERR_DAMAGED);
    job->row = malloc((size_t)c->output_width * 4);
    if (!job->row || !imgScalerInit(&job->scaler, job->part_w, job->rows, work->px, plan->out_w, plan->out_h))
        stopWith((j_common_ptr)c, IMG_ERR_MEMORY);
}

// CMYK to RGB; Adobe's files have it inverted.
static void cmykRow(uint8_t *p, int count, bool inverted)
{
    for (int i = 0; i < count; i++, p += 4) {
        unsigned k = inverted ? p[3] : 255u - p[3];
        for (int n = 0; n < 3; n++) {
            unsigned ink = inverted ? p[n] : 255u - p[n];
            p[n] = (uint8_t)(ink * k / 255);
        }
        p[3] = 255;
    }
}

static void readRows(Job *job, ImgWork *work)
{
    struct jpeg_decompress_struct *c = &job->c;
    if (job->top > 0)
        jpeg_skip_scanlines(c, (JDIMENSION)job->top);
    for (int y = 0; y < job->rows; y++) {
        if ((y & 15) == 0 && imgWorkStop(work))
            stopWith((j_common_ptr)c, IMG_ERR_CANCELLED);
        JSAMPROW rows[1] = {job->row};
        if (jpeg_read_scanlines(c, rows, 1) != 1)
            stopWith((j_common_ptr)c, IMG_ERR_DAMAGED);
        uint8_t *part = job->row + (size_t)job->skip * 4;
        if (c->out_color_space == JCS_CMYK)
            cmykRow(part, job->part_w, c->saw_Adobe_marker);
        imgScalerRow(&job->scaler, part);
    }
}

ImgError imgJpegDecode(const uint8_t *data, size_t size, ImgWork *work)
{
    Job *job = calloc(1, sizeof(*job));
    if (!job)
        return IMG_ERR_MEMORY;
    job->c.err = jpeg_std_error(&job->errors.base);
    job->errors.base.error_exit = onError;
    job->errors.base.output_message = onMessage;
    if (setjmp(job->errors.jump) == 0) {
        jpeg_create_decompress(&job->c);
        job->progress.base.progress_monitor = onProgress;
        job->progress.work = work;
        job->c.progress = &job->progress.base;
        setUp(job, data, size, work);
        readRows(job, work);
    }
    ImgError error = job->errors.error;
    jpeg_destroy_decompress(&job->c);  // No finish: rows under the part wanted aren't read.
    imgScalerFree(&job->scaler);
    free(job->row);
    free(job);
    return error;
}

// --- Writing (the thumbnails' cache) ---

typedef struct {
    struct jpeg_compress_struct c;
    Errors errors;
    unsigned char *out;
    unsigned long size;
    uint8_t *row;
} Encode;

static void encodeRows(Encode *e, const uint32_t *px, int w, int h, int quality)
{
    struct jpeg_compress_struct *c = &e->c;
    jpeg_mem_dest(c, &e->out, &e->size);
    c->image_width = (JDIMENSION)w;
    c->image_height = (JDIMENSION)h;
    c->input_components = 3;
    c->in_color_space = JCS_RGB;
    jpeg_set_defaults(c);
    jpeg_set_quality(c, quality, TRUE);
    jpeg_start_compress(c, TRUE);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t p = px[(size_t)y * w + x];
            e->row[x * 3] = (uint8_t)p;
            e->row[x * 3 + 1] = (uint8_t)(p >> 8);
            e->row[x * 3 + 2] = (uint8_t)(p >> 16);
        }
        JSAMPROW rows[1] = {e->row};
        jpeg_write_scanlines(c, rows, 1);
    }
    jpeg_finish_compress(c);
}

bool imgEncodeJpeg(const uint32_t *px, int w, int h, int quality, uint8_t **out, size_t *size)
{
    *out = NULL;
    *size = 0;
    if (!px || w <= 0 || h <= 0 || w > IMG_OUT_SIDE_MAX || h > IMG_OUT_SIDE_MAX)
        return false;
    Encode *e = calloc(1, sizeof(*e));
    if (!e)
        return false;
    e->row = malloc((size_t)w * 3);
    e->c.err = jpeg_std_error(&e->errors.base);
    e->errors.base.error_exit = onError;
    e->errors.base.output_message = onMessage;
    bool ok = false;
    if (e->row && setjmp(e->errors.jump) == 0) {
        jpeg_create_compress(&e->c);
        encodeRows(e, px, w, h, quality);
        ok = true;
    }
    ok = ok && e->errors.error == IMG_OK;
    jpeg_destroy_compress(&e->c);
    free(e->row);
    if (ok) {
        *out = e->out;
        *size = e->size;
    } else {
        free(e->out);
    }
    free(e);
    return ok;
}
