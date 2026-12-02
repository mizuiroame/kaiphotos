// The grids: thumbnails under their dates, albums and folders with their names,
// and what there is to say when there are no photos.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "capture.h"
#include "datetext.h"
#include "lang.h"
#include "orient.h"
#include "thumbs.h"
#include "ui.h"
#include "ui_buttons.h"
#include "ui_common.h"
#include "ui_hit.h"

#define FADE_NS 160000000ull
#define CAPTION_H 54
#define CELL_RADIUS 8
#define DATES_X 1232
#define DATES_W 48
#define COLOR_EMPTY GFX_RGB(0x24, 0x24, 0x2A)

// The middle of the thumbnail that has the box's shape, turned upright.
static void thumbCorners(const Thumb *t, int orientation, float w, float h, float uv[8])
{
    float tw = (float)t->w, th = (float)t->h;
    if (orientSwaps(orientation)) {
        tw = (float)t->h;
        th = (float)t->w;
    }
    float share_x = 1.0f, share_y = 1.0f, box = w / h, shape = tw / th;
    if (shape > box)
        share_x = box / shape;
    else
        share_y = shape / box;
    tileCorners(orientation, 1.0f, 1.0f, 0.5f - share_x / 2, 0.5f - share_y / 2, 0.5f + share_x / 2,
                0.5f + share_y / 2, uv);
}

static void drawThumb(const App *app, uint32_t photo, int x, int y, int w, int h, int priority, uint64_t now_ns)
{
    const Photo *p = &app->index.items[photo];
    Thumb t = thumbsGet(p, priority);
    gfxFillRoundRect(x, y, w, h, CELL_RADIUS, COLOR_EMPTY);
    if (t.state == THUMB_FAILED) {
        uiDrawPictureIcon((float)x + (float)w / 2, (float)y + (float)h / 2, (float)w * 0.3f, COLOR_FAINT);
        const char *kind = imgTypeName((ImgType)p->type);
        if (p->error == IMG_ERR_FORMAT && p->type != IMG_UNKNOWN)
            fontDrawCentered(FONT_BOLD, 14, (float)x + (float)w / 2, (float)(y + h) - 16.0f, kind, COLOR_FAINT);
        return;
    }
    if (t.state != THUMB_READY)
        return;
    float uv[8];
    thumbCorners(&t, p->orientation, (float)w, (float)h, uv);
    uint64_t age = now_ns > t.ready_ns ? now_ns - t.ready_ns : 0;
    unsigned alpha = age >= FADE_NS ? 255 : (unsigned)(age * 255 / FADE_NS);
    gfxDrawTexture(t.texture, (float)x * GFX_SCALE, (float)y * GFX_SCALE, (float)(x + w) * GFX_SCALE,
                   (float)(y + h) * GFX_SCALE, uv, CELL_RADIUS * GFX_SCALE, alpha);
}

static void drawPhotoCell(const App *app, const GridView *g, size_t cell, int x, int y, int w, int h, uint64_t now_ns)
{
    uint32_t photo = g->list.photos[cell - g->albums.count];
    if (cell == g->cursor)
        gfxFillRoundRect(x - 4, y - 4, w + 8, h + 8, CELL_RADIUS + 4, COLOR_ACCENT);
    long away = (long)cell - (long)g->cursor;
    drawThumb(app, photo, x, y, w, h, away < 0 ? (int)away : -(int)away, now_ns);
    if (appIsFavorite(app, photo)) {
        gfxFillCircle(x + w - 18, y + 18, 12, GFX_RGB(0x16, 0x16, 0x1A));
        uiDrawStar((float)(x + w - 18), (float)(y + 18), 8.0f, true, COLOR_STAR);
    }
}

static void drawAlbumCell(const App *app, const GridView *g, size_t cell, int x, int y, int w, int h, uint64_t now_ns)
{
    const Album *a = &g->albums.items[cell];
    int cover_h = h - CAPTION_H;
    bool picked = cell == g->cursor;
    if (picked)
        gfxFillRoundRect(x - 4, y - 4, w + 8, cover_h + 8, CELL_RADIUS + 4, COLOR_ACCENT);
    drawThumb(app, a->cover, x, y, w, cover_h, 0, now_ns);
    if (app->view == VIEW_FOLDERS) {
        gfxFillRoundRect(x + 8, y + cover_h - 36, 40, 28, 8, GFX_RGB(0x16, 0x16, 0x1A));
        uiDrawFolderIcon(x + 17, y + cover_h - 30, 22, 17, COLOR_ACCENT);
    }
    char text[64];
    snprintf(text, sizeof(text), a->count == 1 ? T("%d photo") : T("%d photos"), (int)a->count);
    const char *name = captureIsRoot(a->path)       ? T("Captures")
                       : strcmp(a->path, "dav:") == 0 ? T("Network folder")  // Its top (dav.h).
                                                      : a->name;
    fontDrawClipped(picked ? FONT_BOLD : FONT_REGULAR, 18, x + 2, y + cover_h + 6, w - 4, name, COLOR_TEXT);
    fontDrawClipped(FONT_REGULAR, 15, x + 2, y + cover_h + 30, w - 4, text, COLOR_DIM);
}

static void drawHeads(const App *app, const GridView *g, int top, int height)
{
    for (size_t i = 0; i < g->grid.section_count; i++) {
        const GridSection *s = &g->grid.sections[i];
        int y = top + s->y - g->scroll;
        if (s->cells_y == s->y || y >= top + height || y + 40 <= top)
            continue;
        size_t section = i - (g->albums.count ? 1 : 0);
        if (section >= g->list.section_count)
            continue;
        char text[96], count[48];
        int64_t date = g->list.sections[section].date;
        if (app->config.group == GROUP_DAY)
            dateDay(text, sizeof(text), date);
        else
            dateMonth(text, sizeof(text), date);
        int w = fontDraw(FONT_BOLD, 21, GRID_X, y + 6, text, COLOR_TEXT);
        snprintf(count, sizeof(count), "%d", (int)s->count);
        fontDraw(FONT_REGULAR, 17, GRID_X + w + 14, y + 10, count, COLOR_FAINT);
    }
}

static void drawCells(const App *app, const GridView *g, int top, int height, uint64_t now_ns)
{
    size_t first, last;
    gridVisible(&g->grid, g->scroll, height, &first, &last);
    for (size_t cell = first; cell <= last && cell < g->grid.count; cell++) {
        int x, y, w, h;
        gridCell(&g->grid, cell, &x, &y, &w, &h);
        x += GRID_X;
        y += top - g->scroll;
        if (cell < g->albums.count)
            drawAlbumCell(app, g, cell, x, y, w, h, now_ns);
        else
            drawPhotoCell(app, g, cell, x, y, w, h, now_ns);
        uiHitAdd(x, y, w, h, HIT_CELL, (int)cell);
    }
}

static void drawScrollbar(const GridView *g, int top, int height)
{
    int max = gridMaxScroll(&g->grid, height);
    if (max <= 0)
        return;
    int thumb = height * height / g->grid.height;
    thumb = thumb < 28 ? 28 : thumb;
    int at = (int)((long)(height - thumb) * (g->scroll < max ? g->scroll : max) / max);
    gfxFillRoundRect(GFX_WIDTH - 12, top, 4, height, 2, COLOR_SURFACE);
    gfxFillRoundRect(GFX_WIDTH - 12, top + at, 4, thumb, 2, COLOR_FAINT);
}

// The years down the side, where their photos are, and where the grid is among them.
static void drawDates(const App *app, const GridView *g, int top, int height)
{
    int max = gridMaxScroll(&g->grid, height), last_y = -100, last_year = -1;
    for (size_t i = 0; i < g->grid.section_count && i < g->list.section_count; i++) {
        int month = photoMonth(g->list.sections[i].date), year = month / 12;
        int s = g->grid.sections[i].y < max ? g->grid.sections[i].y : max;
        int y = top + 10 + (int)((long)(height - 20) * s / max);
        if (month == INT32_MIN || year == last_year || y - last_y < 24)
            continue;
        char text[16];
        snprintf(text, sizeof(text), "%d", year);
        fontDrawCentered(FONT_REGULAR, 14, DATES_X + 16.0f, (float)y, text, COLOR_DIM);
        last_y = y;
        last_year = year;
    }
    uiHitAdd(DATES_X - 8, top, DATES_W + 8, height, HIT_DATES, 0);
    if (app->date_drag && app->touch.down && g->list.count) {  // A bubble beside the finger.
        char text[64];
        dateShort(text, sizeof(text), app->index.items[g->list.photos[g->cursor]].taken);
        int w = fontTextWidth(FONT_BOLD, 20, text) + 36, y = app->touch.last_y - 22;
        y = y < top ? top : y > top + height - 44 ? top + height - 44 : y;
        gfxFillRoundRect(DATES_X - 24 - w, y, w, 44, 22, COLOR_ACCENT);
        fontDrawMiddle(FONT_BOLD, 20, DATES_X - 24 - w + 18, (float)y + 22.0f, text, COLOR_BG);
    }
}

// "Back  Holidays · 24 photos", over an album's photos, or a folder's.
static void drawBar(App *app, const GridView *g)
{
    char text[PHOTO_PATH_MAX + 64], count[48];
    int x = MARGIN, y = GRID_TOP + 2;
    bool folders = app->view == VIEW_FOLDERS;
    const char *path = folders ? app->folder : app->album_path;
    bool back = !folders || (strlen(app->folder) > strlen(app->config.library));
    if (back) {
        int w = uiDrawBackPill(x, y);
        uiHitAdd(x - 8, y - 4, w + 16, 40, HIT_BACK, 0);
        x += w + 16;
    }
    snprintf(count, sizeof(count), g->list.count == 1 ? T("%d photo") : T("%d photos"), (int)g->list.count);
    const char *name = folders ? path : captureIsRoot(path) ? T("Captures") : photoName(path);
    snprintf(text, sizeof(text), "%s  \xC2\xB7  %s", name, count);
    fontDrawClipped(FONT_BOLD, 18, x, y + 4, GFX_WIDTH - 190 - x, text, COLOR_ACCENT);
}

// The size's button, where the bar's are: − does the same.
static void drawSizeButton(int y)
{
    int x = GFX_WIDTH - 130;
    gfxFillRoundRect(x, y, 70, 30, 15, COLOR_SURFACE_HI);
    uiDrawButton(x + 8, (float)y + 15.0f, "-", COLOR_SURFACE, COLOR_DIM);
    for (int i = 0; i < 4; i++)
        gfxFillRoundRect(x + 40 + i % 2 * 11, y + 6 + i / 2 * 10, 9, 8, 2, COLOR_TEXT);
    uiHitAdd(x - 6, y - 5, 82, 40, HIT_GRID_SIZE, 0);
}

static void drawEmptyButtons(int y)
{
    const char *retry = T("Look again"), *choose = T("Choose a folder");
    int w1 = uiPillWidth(retry), w2 = uiPillWidth(choose), x = (GFX_WIDTH - w1 - w2 - 24) / 2;
    uiDrawPill(x, y, retry, COLOR_ACCENT, COLOR_BG);
    uiHitAdd(x - 8, y - 10, w1 + 16, 50, HIT_RETRY, 0);
    x += w1 + 24;
    uiDrawPill(x, y, choose, COLOR_SURFACE_HI, COLOR_TEXT);
    uiHitAdd(x - 8, y - 10, w2 + 16, 50, HIT_CHOOSE_FOLDER, 0);
}

static void drawEmpty(const App *app)
{
    char line[PHOTO_PATH_MAX + 96];
    const char *title, *help = "";
    bool buttons = false;
    if (app->view == VIEW_FAVORITES && app->index.count) {
        title = T("No favorites yet");
        help = T("Press Y on a photo, or hold a finger on it, to add it. The photo itself isn't changed.");
    } else if (app->scanning) {
        title = T("Looking for photos\xE2\x80\xA6");
        snprintf(line, sizeof(line), app->scan_found == 1 ? T("%d photo found so far") : T("%d photos found so far"),
                 (int)app->scan_found);
        help = line;
    } else if (app->library_missing) {
        title = T("The photos folder can't be opened");
        snprintf(line, sizeof(line), T("Is %s on the card? Copy your photos there, or choose another folder."),
                 app->config.library);
        help = line;
        buttons = true;
    } else {
        title = T("No photos here yet");
        snprintf(line, sizeof(line),
                 T("Copy your photos to %s on the microSD. The console hides files with accents, ñ or Japanese in "
                   "their names: KaiDrop copies them under plain names."),
                 app->config.library[0] ? app->config.library : CONFIG_DEFAULT_LIBRARY);
        help = line;
        buttons = true;
    }
    uiDrawPictureIcon(GFX_WIDTH / 2.0f, 220.0f, 110.0f, COLOR_FAINT);
    fontDrawCentered(FONT_BOLD, 26, GFX_WIDTH / 2.0f, 310.0f, title, COLOR_TEXT);
    int lines = uiDrawWrappedCentered(FONT_REGULAR, 19, GFX_WIDTH / 2, 342, 820, 28, 4, help, COLOR_DIM);
    if (buttons && app->view != VIEW_FAVORITES)
        drawEmptyButtons(342 + lines * 28 + 24);
}

// How many are found, while looking, in the corner.
static void drawScanning(const App *app, bool bar)
{
    char text[96];
    snprintf(text, sizeof(text), T("Looking for photos: %d"), (int)app->scan_found);
    int w = uiPillWidth(text);
    uiDrawPill(GFX_WIDTH - (bar ? 150 : 60) - w, bar ? GRID_TOP + 2 : GRID_BOTTOM - 40, text, COLOR_SURFACE_HI, COLOR_DIM);
}

void uiDrawGrid(App *app, uint64_t now_ns)
{
    GridView *g = appGrid(app);
    int top = appGridTop(app), height = appGridHeight(app);
    bool bar = top == GRID_TOP_BAR;
    if (!g->grid.count) {
        if (bar && app->view == VIEW_FOLDERS && app->index.count)
            drawBar(app, g);
        drawEmpty(app);
        return;
    }
    uiHitAdd(0, top, GFX_WIDTH, height, HIT_GRID, 0);
    gfxSetClip(0, top - 6, GFX_WIDTH, height + 6);
    uiHitClip(top, top + height);
    drawHeads(app, g, top, height);
    drawCells(app, g, top, height, now_ns);
    uiHitClip(-100000, 100000);
    gfxResetClip();
    if (bar)
        drawBar(app, g);
    if (bar)
        drawSizeButton(GRID_TOP + 2);
    else
        drawSizeButton(FOOTER_Y + 13);
    if (appHasDateBar(app))
        drawDates(app, g, top, height);
    drawScrollbar(g, top, height);
    if (app->scanning)
        drawScanning(app, bar);
}
