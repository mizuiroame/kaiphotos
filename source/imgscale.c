#include "imgscale.h"

#include <stdlib.h>
#include <string.h>

#define OPAQUE 0xFF000000u

bool imgScalerInit(ImgScaler *s, int src_w, int src_h, uint32_t *out, int out_w, int out_h)
{
    memset(s, 0, sizeof(*s));
    if (out_w <= 0 || out_h <= 0 || out_w > src_w || out_h > src_h)
        return false;
    s->src_w = src_w, s->src_h = src_h, s->out_w = out_w, s->out_h = out_h;
    s->out = out;
    if (out_w == src_w && out_h == src_h)
        return true;  // Copied.
    s->sums = calloc((size_t)(out_w + 1) * 3, sizeof(float));
    s->row = calloc((size_t)(out_w + 1) * 3, sizeof(float));
    s->first = malloc((size_t)src_w * sizeof(int));
    s->share = malloc((size_t)src_w * sizeof(float));
    if (!s->sums || !s->row || !s->first || !s->share) {
        imgScalerFree(s);
        return false;
    }
    double step = (double)out_w / src_w;
    for (int x = 0; x < src_w; x++) {
        double from = x * step, to = (x + 1) * step;
        int column = (int)from;
        if (column > out_w - 1)
            column = out_w - 1;
        s->first[x] = column;
        s->share[x] = to <= column + 1 || column == out_w - 1 ? 1.0f : (float)((column + 1 - from) / step);
    }
    return true;
}

static void shrinkRow(ImgScaler *s, const uint8_t *p)
{
    memset(s->row, 0, (size_t)(s->out_w + 1) * 3 * sizeof(float));
    for (int x = 0; x < s->src_w; x++, p += 4) {
        float a = s->share[x], b = 1.0f - a;
        float *q = s->row + (size_t)s->first[x] * 3;
        q[0] += p[0] * a, q[1] += p[1] * a, q[2] += p[2] * a;
        q[3] += p[0] * b, q[4] += p[1] * b, q[5] += p[2] * b;
    }
}

static void addRow(ImgScaler *s, float share)
{
    size_t n = (size_t)s->out_w * 3;
    for (size_t i = 0; i < n; i++)
        s->sums[i] += s->row[i] * share;
}

static uint32_t toByte(float v)
{
    return v <= 0.0f ? 0u : v >= 254.5f ? 255u : (uint32_t)(v + 0.5f);
}

// The output row is done: its sums over the source pixels each covers.
static void finishRow(ImgScaler *s)
{
    float scale = (float)((double)s->out_w / s->src_w * s->out_h / s->src_h);
    uint32_t *out = s->out + (size_t)s->out_y * s->out_w;
    for (int x = 0; x < s->out_w; x++) {
        const float *q = s->sums + (size_t)x * 3;
        out[x] = OPAQUE | toByte(q[2] * scale) << 16 | toByte(q[1] * scale) << 8 | toByte(q[0] * scale);
    }
    memset(s->sums, 0, (size_t)(s->out_w + 1) * 3 * sizeof(float));
    s->out_y++;
}

static void copyRow(ImgScaler *s, const uint8_t *p)
{
    uint32_t *out = s->out + (size_t)s->y * s->out_w;
    for (int x = 0; x < s->out_w; x++, p += 4)
        out[x] = OPAQUE | (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0];
}

void imgScalerRow(ImgScaler *s, const uint8_t *rgbx)
{
    if (s->y >= s->src_h)
        return;
    if (!s->sums) {
        copyRow(s, rgbx);
        s->y++;
        return;
    }
    // Integers, so no rounding loses or repeats a row: this row covers output
    // rows from y * out_h / src_h to (y + 1) * out_h / src_h.
    shrinkRow(s, rgbx);
    int64_t bottom = (int64_t)(s->y + 1) * s->out_h, edge = (int64_t)(s->out_y + 1) * s->src_h;
    if (bottom < edge) {
        addRow(s, 1.0f);
    } else {
        float rest = (float)(bottom - edge) / (float)s->out_h;  // What goes to the next output row.
        addRow(s, 1.0f - rest);
        finishRow(s);
        if (rest > 0.0f && s->out_y < s->out_h)
            addRow(s, rest);
    }
    s->y++;
}

void imgScalerFree(ImgScaler *s)
{
    free(s->sums);
    free(s->row);
    free(s->first);
    free(s->share);
    s->sums = s->row = s->share = NULL;
    s->first = NULL;
}
