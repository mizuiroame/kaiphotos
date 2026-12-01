#include "gfx_tiles.h"

#include <stdlib.h>
#include <string.h>

#include "gfx.h"
#include "orient.h"

#define INNER (TILE_SIDE - 2)  // Of its own; the rest are its neighbours' edges.

struct TilePic {
    ImgPixels px;       // px.px is NULL once sent.
    float density_x, density_y;
    int columns, rows, sent;
    uint64_t bytes;
    unsigned ids[];
};

static int g_left;          // Tiles this frame may still send.
static uint64_t g_bytes;
static uint32_t *g_buffer;  // A tile being put together.

TilePic *tilePicMake(ImgPixels *px)
{
    int columns = (px->w + INNER - 1) / INNER, rows = (px->h + INNER - 1) / INNER;
    if (!px->px || columns < 1 || rows < 1)
        return NULL;
    TilePic *pic = calloc(1, sizeof(*pic) + (size_t)columns * (size_t)rows * sizeof(unsigned));
    if (!pic)
        return NULL;
    pic->px = *px;
    pic->columns = columns;
    pic->rows = rows;
    pic->density_x = (float)px->w / (float)px->src_w;
    pic->density_y = (float)px->h / (float)px->src_h;
    memset(px, 0, sizeof(*px));
    return pic;
}

void tilePicFree(TilePic *pic)
{
    if (!pic)
        return;
    for (int i = 0; i < pic->sent; i++)
        gfxTextureFree(pic->ids[i]);
    g_bytes -= pic->bytes;
    free(pic->px.px);
    free(pic);
}

bool tilePicReady(const TilePic *pic)
{
    return pic->sent == pic->columns * pic->rows;
}

float tilePicDensity(const TilePic *pic)
{
    return pic->density_x;
}

void tilePicPart(const TilePic *pic, int *x, int *y, int *w, int *h)
{
    *x = pic->px.src_x, *y = pic->px.src_y, *w = pic->px.src_w, *h = pic->px.src_h;
}

// The pixels a tile's texture holds: its own and a line around, inside the picture.
static void tileSpan(int index, int size, int *from, int *to)
{
    *from = index * INNER > 0 ? index * INNER - 1 : 0;
    *to = (index + 1) * INNER + 1 < size ? (index + 1) * INNER + 1 : size;
}

void tilesFrame(void)
{
    g_left = TILES_PER_FRAME;
}

static bool sendTile(TilePic *pic)
{
    int x0, x1, y0, y1;
    tileSpan(pic->sent % pic->columns, pic->px.w, &x0, &x1);
    tileSpan(pic->sent / pic->columns, pic->px.h, &y0, &y1);
    if (!g_buffer)
        g_buffer = malloc((size_t)TILE_SIDE * TILE_SIDE * sizeof(uint32_t));
    if (!g_buffer)
        return false;
    size_t w = (size_t)(x1 - x0), h = (size_t)(y1 - y0);
    for (size_t y = 0; y < h; y++)
        memcpy(g_buffer + y * w, pic->px.px + ((size_t)y0 + y) * (size_t)pic->px.w + x0, w * sizeof(uint32_t));
    unsigned id = gfxTextureMake((int)w, (int)h, g_buffer);
    if (!id)
        return false;
    pic->ids[pic->sent++] = id;
    pic->bytes += w * h * sizeof(uint32_t);
    g_bytes += w * h * sizeof(uint32_t);
    return true;
}

void tilePicSend(TilePic *pic)
{
    while (pic && g_left > 0 && !tilePicReady(pic)) {
        g_left--;
        if (!sendTile(pic))
            return;
    }
    if (pic && tilePicReady(pic) && pic->px.px) {
        free(pic->px.px);
        pic->px.px = NULL;
    }
}

void tileCorners(int orientation, float w, float h, float ux0, float uy0, float ux1, float uy1, float out[8])
{
    const float corners[4][2] = {{ux0, uy0}, {ux1, uy0}, {ux1, uy1}, {ux0, uy1}};
    for (int i = 0; i < 4; i++)
        orientToStored(orientation, w, h, corners[i][0], corners[i][1], &out[i * 2], &out[i * 2 + 1]);
}

static void drawTile(const TilePic *pic, const View *view, float stored_w, float stored_h, int orientation, float dx,
                     unsigned alpha, int index)
{
    int column = index % pic->columns, row = index / pic->columns, fx, tx, fy, ty;
    tileSpan(column, pic->px.w, &fx, &tx);
    tileSpan(row, pic->px.h, &fy, &ty);
    float x0 = (float)(column * INNER), y0 = (float)(row * INNER);
    float x1 = x0 + INNER < (float)pic->px.w ? x0 + INNER : (float)pic->px.w;
    float y1 = y0 + INNER < (float)pic->px.h ? y0 + INNER : (float)pic->px.h;
    // From decoded pixels to the stored photo, upright, and on the screen.
    float ax, ay, bx, by, sx0, sy0, sx1, sy1;
    orientToUpright(orientation, stored_w, stored_h, (float)pic->px.src_x + x0 / pic->density_x,
                    (float)pic->px.src_y + y0 / pic->density_y, &ax, &ay);
    orientToUpright(orientation, stored_w, stored_h, (float)pic->px.src_x + x1 / pic->density_x,
                    (float)pic->px.src_y + y1 / pic->density_y, &bx, &by);
    float ux0 = ax < bx ? ax : bx, ux1 = ax < bx ? bx : ax, uy0 = ay < by ? ay : by, uy1 = ay < by ? by : ay;
    viewToScreen(view, ux0, uy0, &sx0, &sy0);
    viewToScreen(view, ux1, uy1, &sx1, &sy1);
    if (sx1 + dx <= 0 || sy1 <= 0 || sx0 + dx >= VIEW_SCREEN_W || sy0 >= VIEW_SCREEN_H)
        return;
    float uv[8];
    tileCorners(orientation, stored_w, stored_h, ux0, uy0, ux1, uy1, uv);
    for (int i = 0; i < 4; i++) {  // Back to decoded pixels, and to the texture's share.
        uv[i * 2] = ((uv[i * 2] - (float)pic->px.src_x) * pic->density_x - (float)fx) / (float)(tx - fx);
        uv[i * 2 + 1] = ((uv[i * 2 + 1] - (float)pic->px.src_y) * pic->density_y - (float)fy) / (float)(ty - fy);
    }
    gfxDrawTexture(pic->ids[index], sx0 + dx, sy0, sx1 + dx, sy1, uv, 0.0f, alpha);
}

void tilePicDraw(const TilePic *pic, const View *view, int stored_w, int stored_h, int orientation, float dx,
                 unsigned alpha)
{
    for (int i = 0; pic && i < pic->sent; i++)
        drawTile(pic, view, (float)stored_w, (float)stored_h, orientation, dx, alpha, i);
}

uint64_t tilesBytes(void)
{
    return g_bytes;
}
