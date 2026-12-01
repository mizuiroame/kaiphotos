// Decoded photos on the GPU: cut in tiles, a few sent each frame, so a big one
// doesn't hold the screen up. Only the thread that draws uses this.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "img.h"
#include "viewer.h"

#define TILE_SIDE 512            // A tile's texture, with a pixel of its neighbours around.
#define TILES_PER_FRAME 2        // Sent each frame, among all pictures.

typedef struct TilePic TilePic;

// Takes the pixels (px is left empty); they are freed once all is on the GPU. NULL when out of memory.
TilePic *tilePicMake(ImgPixels *px);
void tilePicFree(TilePic *pic);
// All on the GPU.
bool tilePicReady(const TilePic *pic);
// Decoded pixels per photo pixel.
float tilePicDensity(const TilePic *pic);
// The part of the stored photo it shows.
void tilePicPart(const TilePic *pic, int *x, int *y, int *w, int *h);

// A new frame: TILES_PER_FRAME can be sent again.
void tilesFrame(void);
// Sends what this frame still allows of it.
void tilePicSend(TilePic *pic);
// Draws what's on the GPU of a stored_w x stored_h photo, turned by orientation,
// where the view has it, moved across by dx framebuffer pixels.
void tilePicDraw(const TilePic *pic, const View *view, int stored_w, int stored_h, int orientation, float dx,
                 unsigned alpha);
// Bytes of textures held, for the statistics and the tests.
uint64_t tilesBytes(void);
// The corners of a box of the upright picture, as the part of a stored w x h texture area: uv for
// gfxDrawTexture. Also for the thumbnails (a square: w = h = 1).
void tileCorners(int orientation, float w, float h, float ux0, float uy0, float ux1, float uy1, float out[8]);
