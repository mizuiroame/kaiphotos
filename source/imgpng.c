// PNG with libpng: row by row, averaged down as they come; an interlaced one
// is held whole. Only what draws the picture is read: no color profiles, text
// or other extras.
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>

#include <png.h>

#include "img_internal.h"

#define CHUNK_MEMORY_MAX (8u << 20)

typedef struct {
    const uint8_t *data;
    size_t size, at;
    const ImgWork *work;
    ImgError error;
    png_structp png;
    png_infop info;
    ImgScaler scaler;
    uint8_t *row;       // One row, or
    uint8_t *whole;     // the whole interlaced picture,
    png_bytep *rows;    // and where its rows start.
} Job;

static void onError(png_structp png, png_const_charp text)
{
    (void)text;
    Job *job = png_get_error_ptr(png);
    if (job->error == IMG_OK)
        job->error = IMG_ERR_DAMAGED;
    longjmp(png_jmpbuf(png), 1);
}

static void onWarning(png_structp png, png_const_charp text)
{
    (void)png, (void)text;
}

static void stopWith(Job *job, ImgError error)
{
    job->error = error;
    longjmp(png_jmpbuf(job->png), 1);
}

static void readData(png_structp png, png_bytep out, size_t n)
{
    Job *job = png_get_io_ptr(png);
    if (n > job->size - job->at)
        png_error(png, "end");
    memcpy(out, job->data + job->at, n);
    job->at += n;
}

static void setUp(Job *job)
{
    static const png_byte SKIPPED[] = "iCCP\0iTXt\0tEXt\0zTXt\0sPLT\0hIST\0eXIf\0sCAL\0pCAL\0tIME\0bKGD\0cHRM\0"
                                      "gAMA\0sRGB\0pHYs\0oFFs\0sTER";
    png_structp png = job->png;
    png_set_read_fn(png, job, readData);
    png_set_user_limits(png, IMG_SIDE_MAX, IMG_SIDE_MAX);
    png_set_chunk_malloc_max(png, CHUNK_MEMORY_MAX);
    png_set_keep_unknown_chunks(png, PNG_HANDLE_CHUNK_NEVER, NULL, 0);
    png_set_keep_unknown_chunks(png, PNG_HANDLE_CHUNK_NEVER, SKIPPED, (int)(sizeof(SKIPPED) / 5));
    png_read_info(png, job->info);
    if ((int)png_get_image_width(png, job->info) != job->work->info->w ||
        (int)png_get_image_height(png, job->info) != job->work->info->h)
        stopWith(job, IMG_ERR_DAMAGED);  // Not the size that was checked.
    png_set_expand(png);
    png_set_scale_16(png);
    png_set_gray_to_rgb(png);
    png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
    png_set_interlace_handling(png);
    png_read_update_info(png, job->info);
    if (png_get_rowbytes(png, job->info) != (size_t)job->work->info->w * 4)
        stopWith(job, IMG_ERR_DAMAGED);
}

static void feed(Job *job, uint8_t *row)
{
    const ImgPlan *plan = &job->work->plan;
    uint8_t *part = row + (size_t)plan->x * 4;
    if (job->work->info->alpha)
        imgFlatten(part, (size_t)plan->w);
    imgScalerRow(&job->scaler, part);
}

static void readStraight(Job *job)
{
    const ImgPlan *plan = &job->work->plan;
    job->row = malloc((size_t)job->work->info->w * 4);
    if (!job->row)
        stopWith(job, IMG_ERR_MEMORY);
    for (int y = 0; y < plan->y + plan->h; y++) {
        if ((y & 15) == 0 && imgWorkStop(job->work))
            stopWith(job, IMG_ERR_CANCELLED);
        png_read_row(job->png, job->row, NULL);
        if (y >= plan->y)
            feed(job, job->row);
    }
}

static void readInterlaced(Job *job)
{
    const ImgPlan *plan = &job->work->plan;
    size_t w = (size_t)job->work->info->w, h = (size_t)job->work->info->h;
    job->whole = calloc(w * h, 4);
    job->rows = malloc(h * sizeof(*job->rows));
    if (!job->whole || !job->rows)
        stopWith(job, IMG_ERR_MEMORY);
    for (size_t y = 0; y < h; y++)
        job->rows[y] = job->whole + y * w * 4;
    for (int pass = 0; pass < 7; pass++) {
        for (size_t y = 0; y < h; y++) {
            if ((y & 63) == 0 && imgWorkStop(job->work))
                stopWith(job, IMG_ERR_CANCELLED);
            png_read_row(job->png, job->rows[y], NULL);
        }
    }
    for (int y = plan->y; y < plan->y + plan->h; y++)
        feed(job, job->rows[y]);
}

ImgError imgPngDecode(const uint8_t *data, size_t size, ImgWork *work)
{
    Job *job = calloc(1, sizeof(*job));
    if (!job)
        return IMG_ERR_MEMORY;
    job->data = data;
    job->size = size;
    job->work = work;
    job->png = png_create_read_struct(PNG_LIBPNG_VER_STRING, job, onError, onWarning);
    job->info = job->png ? png_create_info_struct(job->png) : NULL;
    if (!job->info || !imgScalerInit(&job->scaler, work->plan.w, work->plan.h, work->px, work->plan.out_w,
                                     work->plan.out_h)) {
        job->error = IMG_ERR_MEMORY;
    } else if (setjmp(png_jmpbuf(job->png)) == 0) {
        setUp(job);
        if (work->info->interlaced)
            readInterlaced(job);
        else
            readStraight(job);
    }
    ImgError error = job->error;
    if (job->png)
        png_destroy_read_struct(&job->png, job->info ? &job->info : NULL, NULL);
    imgScalerFree(&job->scaler);
    free(job->row);
    free(job->whole);
    free(job->rows);
    free(job);
    return error;
}
