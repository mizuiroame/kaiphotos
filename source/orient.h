// EXIF orientations, 1 to 8: how a stored picture turns and flips to stand
// upright. Photos are drawn turned; their pixels are never moved.
#pragma once

#include <stdbool.h>

// 1 for anything out of 1 to 8.
int orientClean(int orientation);
// True if it changes sides (its width is the stored height).
bool orientSwaps(int orientation);
// A point of the stored w x h picture where it is on the upright one, and back.
void orientToUpright(int orientation, float w, float h, float x, float y, float *ux, float *uy);
void orientToStored(int orientation, float w, float h, float ux, float uy, float *x, float *y);
// The orientation, then the picture turned a quarter clockwise.
int orientTurned(int orientation);
