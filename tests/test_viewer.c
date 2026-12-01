// The photo on the screen, the slideshow, and the pictures in tiles.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "gfx.h"
#include "gfx_tiles.h"
#include "orient.h"
#include "slideshow.h"
#include "viewer.h"

static bool near(float a, float b, float slack)
{
    return fabsf(a - b) <= slack;
}

static bool held(const View *v)  // No empty edge on a side that's bigger than the screen.
{
    float x0, y0, x1, y1;
    viewToScreen(v, 0, 0, &x0, &y0);
    viewToScreen(v, v->w, v->h, &x1, &y1);
    bool across = v->w * v->scale <= VIEW_SCREEN_W + 1 ? near(x0 + x1, VIEW_SCREEN_W, 1.5f)
                                                       : x0 <= 1.0f && x1 >= VIEW_SCREEN_W - 1.0f;
    bool down = v->h * v->scale <= VIEW_SCREEN_H + 1 ? near(y0 + y1, VIEW_SCREEN_H, 1.5f)
                                                     : y0 <= 1.0f && y1 >= VIEW_SCREEN_H - 1.0f;
    return across && down;
}

static void testZoom(void)
{
    View v;
    viewStart(&v, 4000, 3000, 1.0f);
    CHECK(near(v.scale, 0.36f, 0.001f) && !viewZoomed(&v) && viewPercent(&v) == 36 && held(&v));
    viewToggle(&v, 960, 540);
    CHECK(viewZoomed(&v));
    for (int i = 0; i < 200 && viewStep(&v, 0.016f); i++)
        CHECK(held(&v));
    CHECK(v.scale == 1.0f && viewPercent(&v) == 100);
    viewToggle(&v, 100, 100);
    for (int i = 0; i < 200 && viewStep(&v, 0.016f); i++) {
    }
    CHECK(near(v.scale, viewFit(&v), 0.0001f) && !viewStep(&v, 0.016f));

    // A pinch: the photo's point under the fingers stays there.
    float x0, y0, x1, y1;
    viewToPhoto(&v, 1200, 400, &x0, &y0);
    viewZoom(&v, 3.0f, 1200, 400, true);
    viewToPhoto(&v, 1200, 400, &x1, &y1);
    CHECK(near(x0, x1, 2.0f) && near(y0, y1, 2.0f));
    viewZoom(&v, 1000.0f, 960, 540, true);
    CHECK(near(v.scale, VIEW_ZOOM_MAX, 0.01f) && held(&v));
    CHECK(viewPan(&v, 1e6f, 1e6f) && held(&v) && !viewPan(&v, 100, 100));
    viewZoom(&v, 0.00001f, 10, 10, true);
    CHECK(!viewZoomed(&v) && held(&v));
    CHECK(!viewPan(&v, 500, 500));

    viewStart(&v, 100, 80, 1.0f);  // A little one isn't blown up to the whole screen, and can be zoomed.
    CHECK(near(v.scale, VIEW_GROW_MAX, 0.001f));
    viewToggle(&v, 960, 540);
    CHECK(viewZoomed(&v));
    viewStart(&v, 12000, 400, 2.0f);  // A panorama on a 4K screen.
    CHECK(near(v.scale, 0.16f, 0.001f) && near(viewFull(&v), 0.5f, 0.001f) && held(&v));
    viewStart(&v, 0, 0, 0);
    CHECK(v.w == 1 && v.h == 1 && v.detail == 1);
    for (int i = 0; i < 500; i++) {  // Anything goes: it always holds.
        viewZoom(&v, i % 7 ? 1.1f : 0.5f, (float)(i * 37 % 1920), (float)(i * 53 % 1080), i % 3 == 0);
        viewStep(&v, 0.01f);
        viewPan(&v, (float)(i % 50 - 25), (float)(i % 31 - 15));
        CHECK(held(&v) && v.scale > 0);
    }
}

static void testDetail(void)
{
    View v;
    viewStart(&v, 8000, 6000, 1.0f);  // 48 MP, decoded at fit: 0.18 of its pixels.
    CHECK(viewDenominator(&v, 0.18f) == 0);
    viewZoom(&v, 2.0f, 960, 540, true);
    CHECK(viewDenominator(&v, 0.18f) == 2);  // 0.36 wanted.
    viewZoom(&v, 10.0f, 960, 540, true);
    CHECK(viewDenominator(&v, 0.18f) == 1);
    CHECK(viewDenominator(&v, 1.0f) == 0);  // Decoded whole already.
    float x, y, w, h;
    viewVisible(&v, 0, &x, &y, &w, &h);
    CHECK(near(w, VIEW_SCREEN_W / v.scale, 1) && near(h, VIEW_SCREEN_H / v.scale, 1));
    viewVisible(&v, 0.25f, &x, &y, &w, &h);
    CHECK(x >= 0 && y >= 0 && x + w <= 8000 && y + h <= 6000 && w > VIEW_SCREEN_W / v.scale);
    viewReset(&v);
    viewVisible(&v, 0.25f, &x, &y, &w, &h);
    CHECK(x == 0 && y == 0 && w == 8000 && h == 6000);
}

static bool even(size_t position, const void *arg)
{
    (void)arg;
    return position % 2 == 0;
}

static bool never(size_t position, const void *arg)
{
    (void)position, (void)arg;
    return false;
}

void testShow(void)
{
    Slideshow s = {0};
    CHECK(showStart(&s, 10, 4, SHOW_IN_ORDER, 1, NULL, NULL) && showPosition(&s) == 4 && showNextPosition(&s) == 5);
    CHECK(!showDue(&s, 1000000000000ull, 5));  // Not on the screen yet.
    showSeen(&s, 1000);
    showSeen(&s, 9000);
    CHECK(!showDue(&s, 5000000000ull, 5) && showDue(&s, 5000001000ull, 5));
    for (int i = 0; i < 6; i++)
        showAdvance(&s);
    CHECK(showPosition(&s) == 0 && !showDue(&s, 1ull << 60, 5));
    CHECK(showStart(&s, 101, 50, SHOW_SHUFFLED, 77, NULL, NULL) && showPosition(&s) == 50);
    bool seen[101] = {0}, moved = false;
    for (int i = 0; i < 101; i++, showAdvance(&s)) {
        CHECK(!seen[showPosition(&s)]);
        seen[showPosition(&s)] = true;
        moved = moved || showPosition(&s) != (size_t)(50 + i) % 101;
    }
    CHECK(moved && showPosition(&s) == 50);
    CHECK(showStart(&s, 10, 3, SHOW_IN_ORDER, 1, even, NULL) && s.count == 5 && showPosition(&s) == 4);
    CHECK(!showStart(&s, 10, 3, SHOW_IN_ORDER, 1, never, NULL) && !s.running && !s.order);
    CHECK(!showStart(&s, 0, 0, SHOW_IN_ORDER, 1, NULL, NULL) && showPosition(&s) == 0 && showNextPosition(&s) == 0);
    CHECK(showStart(&s, 1, 0, SHOW_SHUFFLED, 0, NULL, NULL) && showNextPosition(&s) == 0);
    showStop(&s);
}

void testViewer(void)
{
    testZoom();
    testDetail();
}

// A picture whose colors say where each pixel is.
static ImgPixels pattern(int w, int h)
{
    ImgPixels px = {malloc((size_t)w * (size_t)h * 4), w, h, 0, 0, w, h};
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            px.px[y * w + x] = GFX_RGB((unsigned)(x * 255 / w), (unsigned)(y * 255 / h), 77);
    return px;
}

static uint32_t g_screen[GFX_FB_WIDTH * GFX_FB_HEIGHT];

static void checkDrawn(int orientation, int w, int h, int part_x, int part_y)
{
    ImgPixels px = pattern(w, h);
    px.src_x = part_x, px.src_y = part_y;
    int stored_w = w + part_x * 2, stored_h = h + part_y * 2;
    TilePic *pic = tilePicMake(&px);
    CHECK(pic && !px.px && !tilePicReady(pic));
    for (int i = 0; i < 100 && !tilePicReady(pic); i++) {
        tilesFrame();
        tilePicSend(pic);
    }
    CHECK(tilePicReady(pic) && tilesBytes() >= (uint64_t)w * (uint64_t)h * 4);
    View v;
    bool swap = orientSwaps(orientation);
    viewStart(&v, (float)(swap ? stored_h : stored_w), (float)(swap ? stored_w : stored_h), 1.0f);
    memset(g_screen, 0, sizeof(g_screen));
    gfxSetTarget(g_screen, GFX_FB_WIDTH);
    tilePicDraw(pic, &v, stored_w, stored_h, orientation, 0, 255);
    gfxSetTarget(NULL, 0);
    int wrong = 0, holes = 0;
    for (int i = 0; i < 4000; i++) {  // Points of the picture, where they should be, tiles' edges too.
        float x = (float)(i * 7919 % (w - 4)) + 2, y = (float)(i * 104729 % (h - 4)) + 2, ux, uy, sx, sy;
        orientToUpright(orientation, (float)stored_w, (float)stored_h, x + (float)part_x, y + (float)part_y, &ux, &uy);
        viewToScreen(&v, ux, uy, &sx, &sy);
        uint32_t p = g_screen[(int)sy * GFX_FB_WIDTH + (int)sx];
        holes += p == 0;
        wrong += abs((int)(p & 255) - (int)(x * 255 / (float)w)) > 4 || abs((int)(p >> 8 & 255) - (int)(y * 255 / (float)h)) > 4;
    }
    CHECK(wrong == 0 && holes == 0);
    tilePicFree(pic);
    CHECK(tilesBytes() == 0);
}

void testTiles(void)
{
    for (int o = 1; o <= 8; o++) {
        checkDrawn(o, 1300, 900, 0, 0);
        checkDrawn(o, 700, 511, 200, 100);
    }
    checkDrawn(1, 512, 510, 0, 0);
    checkDrawn(6, 64, 48, 0, 0);
    ImgPixels none = {0};
    CHECK(!tilePicMake(&none));
    tilePicFree(NULL);
    // No more than a few tiles a frame.
    ImgPixels big = pattern(3000, 2000);
    TilePic *pic = tilePicMake(&big);
    tilesFrame();
    tilePicSend(pic);
    tilePicSend(pic);
    CHECK(tilesBytes() <= (uint64_t)TILES_PER_FRAME * TILE_SIDE * TILE_SIDE * 4);
    CHECK(near(tilePicDensity(pic), 1.0f, 0.001f));
    tilePicFree(pic);
    CHECK(gfxTextureMake(0, 5, NULL) == 0);
    gfxTextureFree(0);
    gfxTextureFree(99999);
}
