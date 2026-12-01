// Makes a picture smaller as its rows come, each output pixel the average of
// what it covers. Never bigger.
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int src_w, src_h, out_w, out_h;
    uint32_t *out;
    float *sums;    // The output row being added up, 3 per pixel,
    float *row;     // and a source row made out_w wide.
    int *first;     // For each source column: its output column, and
    float *share;   // how much of it goes there (the rest to the next).
    int y;          // Source rows taken.
    int out_y;      // The output row being added up.
} ImgScaler;

// out: out_w x out_h pixels, out_w <= src_w, out_h <= src_h. False when out of memory.
bool imgScalerInit(ImgScaler *s, int src_w, int src_h, uint32_t *out, int out_w, int out_h);
// The next row: src_w pixels of 4 bytes, R G B and one that's ignored.
void imgScalerRow(ImgScaler *s, const uint8_t *rgbx);
void imgScalerFree(ImgScaler *s);
