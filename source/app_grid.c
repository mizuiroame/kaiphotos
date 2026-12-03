// The grids: what each tab shows, moving and scrolling in it, and opening.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "capsmem.h"
#include "capture.h"

#define SCROLL_EASE_PER_S 16.0f
#define CAPTION_H 54
#define HEAD_H 40
#define DATE_BAR_MIN 24   // Fewer photos than this have no date bar.

static const int PHOTO_COLUMNS[3] = {8, 6, 4};
static const int ALBUM_COLUMNS[3] = {6, 5, 4};

int appGridTop(const App *app)
{
    return app->view == VIEW_FOLDERS || (app->view == VIEW_ALBUMS && app->album_open) ? GRID_TOP_BAR : GRID_TOP;
}

int appGridHeight(const App *app)
{
    return GRID_BOTTOM - appGridTop(app);
}

// Those in the console's memory only while Settings asks for them (the index can still have them).
static bool memoryShown(const Photo *p, const App *a)
{
    return a->config.captures_memory || !capsMemIsPath(p->path);
}

bool appFavoriteShown(const App *a, const Photo *p)
{
    return favoritesHas(&a->favorites, p->path) && (a->config.captures != CAPTURES_OFF || !captureIsPath(p->path)) &&
           memoryShown(p, a);
}

static bool isFavorite(const Photo *p, const void *app)
{
    return appFavoriteShown(app, p);
}

// Photos: the console's captures too, if Settings says so.
static bool inPhotos(const Photo *p, const void *app)
{
    const App *a = app;
    return (a->config.captures == CAPTURES_EVERYWHERE || !captureIsPath(p->path)) && memoryShown(p, a);
}

// The photos' sections as the grid takes them, after specs[*n].
static void photoSpecs(const App *app, const PhotoList *list, GridSpec *specs, size_t *n)
{
    int size = app->config.grid_size;
    bool named = list == &app->grids[VIEW_PHOTOS].list && app->config.order != ORDER_NAME &&
                 app->config.group != GROUP_NONE;  // Only Photos is grouped.
    for (size_t i = 0; i < list->section_count; i++)
        specs[(*n)++] = (GridSpec){list->sections[i].count, PHOTO_COLUMNS[size], named ? HEAD_H : 0, 0, 1, 1};
}

static void layOut(App *app, GridView *g)
{
    GridSpec *specs = malloc((g->list.section_count + 1) * sizeof(*specs));
    size_t n = 0;
    if (specs && g->albums.count)
        specs[n++] = (GridSpec){g->albums.count, ALBUM_COLUMNS[app->config.grid_size], 0, CAPTION_H, 4, 3};
    if (specs)
        photoSpecs(app, &g->list, specs, &n);
    gridFree(&g->grid);
    if (specs)
        gridBuild(&g->grid, GRID_W, GRID_GAP, specs, n);
    free(specs);
    if (g->cursor >= g->grid.count)
        g->cursor = g->grid.count ? g->grid.count - 1 : 0;
}

static void freeGrid(GridView *g)
{
    photoListFree(&g->list);
    albumListFree(&g->albums);
    gridFree(&g->grid);
    g->built = false;
}

static void build(App *app, GridView *g)
{
    PhotoOrder order = (PhotoOrder)app->config.order;
    PhotoGroup group = (PhotoGroup)app->config.group;
    freeGrid(g);
    if (g == &app->album) {
        photoListBuild(&g->list, &app->index, order, GROUP_NONE, albumHas, app->album_path);
    } else if (g == &app->grids[VIEW_PHOTOS]) {
        photoListBuild(&g->list, &app->index, order, group, inPhotos, app);
    } else if (g == &app->grids[VIEW_FAVORITES]) {
        photoListBuild(&g->list, &app->index, order, GROUP_NONE, isFavorite, app);
    } else if (g == &app->grids[VIEW_ALBUMS]) {
        albumListBuild(&g->albums, &app->index, app->config.captures != CAPTURES_OFF);
    } else {
        albumListInside(&g->albums, &app->index, app->folder);
        photoListBuild(&g->list, &app->index, order, GROUP_NONE, albumHas, app->folder);
    }
    layOut(app, g);
    g->built = true;
    int height = appGridHeight(app);
    g->scroll = g->scroll_target = gridScrollTo(&g->grid, g->cursor, g->scroll, height);
}

GridView *appGrid(App *app)
{
    GridView *g = app->view == VIEW_ALBUMS && app->album_open ? &app->album : &app->grids[app->view];
    if (!g->built)
        build(app, g);
    return g;
}

long appCellPhoto(const GridView *g, size_t cell)
{
    if (cell < g->albums.count || cell - g->albums.count >= g->list.count)
        return -1;
    return (long)g->list.photos[cell - g->albums.count];
}

void appRebuildGrids(App *app)
{
    GridView *all[VIEW_COUNT + 1];
    for (int i = 0; i < VIEW_COUNT; i++)
        all[i] = &app->grids[i];
    all[VIEW_COUNT] = &app->album;
    for (int i = 0; i <= VIEW_COUNT; i++) {
        GridView *g = all[i];
        if (g->built)
            build(app, g);
    }
}

static void follow(App *app, GridView *g)
{
    g->free = false;
    g->scroll_target = gridScrollTo(&g->grid, g->cursor, g->scroll_target, appGridHeight(app));
    kineticStop(&app->kinetic);
}

void appGridMove(App *app, int dx, int dy)
{
    GridView *g = appGrid(app);
    g->cursor = gridMove(&g->grid, g->cursor, dx, dy);
    follow(app, g);
}

void appGridPage(App *app, int delta)
{
    GridView *g = appGrid(app);
    for (int i = 0; i < 3; i++)
        g->cursor = gridMove(&g->grid, g->cursor, 0, delta);
    follow(app, g);
}

void appGridCursorTo(App *app, size_t cell)
{
    GridView *g = appGrid(app);
    if (cell < g->grid.count)
        g->cursor = cell;
    follow(app, g);
}

void appGridMonth(App *app, int delta)
{
    GridView *g = appGrid(app);
    if (!g->list.count)
        return;
    g->cursor = photoListMonth(&g->list, &app->index, g->cursor, delta);
    follow(app, g);
    // The month's photos from the top, not only its first row at the bottom.
    int x, y, w, h;
    gridCell(&g->grid, g->cursor, &x, &y, &w, &h);
    int max = gridMaxScroll(&g->grid, appGridHeight(app)), top = y - HEAD_H;
    g->scroll_target = top < 0 ? 0 : top > max ? max : top;
}

bool appHasDateBar(const App *app)
{
    const GridView *g = &app->grids[VIEW_PHOTOS];
    return app->view == VIEW_PHOTOS && g->list.count >= DATE_BAR_MIN && app->config.order != ORDER_NAME &&
           gridMaxScroll(&g->grid, appGridHeight(app)) > 0;
}

void appGridDate(App *app, float share)
{
    GridView *g = appGrid(app);
    int max = gridMaxScroll(&g->grid, appGridHeight(app));
    share = share < 0 ? 0 : share > 1 ? 1 : share;
    g->scroll = g->scroll_target = (int)(share * (float)max + 0.5f);
    g->free = true;
    size_t first, last;
    gridVisible(&g->grid, g->scroll, appGridHeight(app), &first, &last);
    if (first <= last && (g->cursor < first || g->cursor > last))
        g->cursor = first;
}

// The middle of the grid shows; its cursor comes to a cell in view.
bool appGridScroll(App *app, int px)
{
    GridView *g = appGrid(app);
    int max = gridMaxScroll(&g->grid, appGridHeight(app)), to = g->scroll + px;
    to = to < 0 ? 0 : to > max ? max : to;
    bool moved = to == g->scroll + px;
    g->scroll = g->scroll_target = to;
    g->free = true;
    int x, y, w, h;
    gridCell(&g->grid, g->cursor, &x, &y, &w, &h);
    if (y + h / 2 < to || y + h / 2 > to + appGridHeight(app)) {
        size_t first, last;
        gridVisible(&g->grid, to, appGridHeight(app), &first, &last);
        if (first <= last)
            g->cursor = y + h / 2 < to ? first : last;
    }
    return moved;
}

void appGridStep(App *app, float seconds)
{
    GridView *g = appGrid(app);
    int left = g->scroll_target - g->scroll;
    if (!left)
        return;
    int step = (int)lroundf((float)left * (1.0f - expf(-SCROLL_EASE_PER_S * seconds)));
    g->scroll += step ? step : left > 0 ? 1 : -1;
}

void appGridSize(App *app, int delta, uint64_t now_ns)
{
    int size = app->config.grid_size + delta;
    if (delta == 0)
        size = (app->config.grid_size + 1) % 3;
    if (size < 0 || size > 2)
        return;
    app->config.grid_size = size;
    appRebuildGrids(app);
    appSaveConfig(app, now_ns);
}

static void openFolder(App *app, const char *path)
{
    GridView *g = &app->grids[VIEW_FOLDERS];
    snprintf(app->folder, sizeof(app->folder), "%s", path);
    g->cursor = 0;
    g->scroll = g->scroll_target = 0;
    build(app, g);
}

void appGridOpen(App *app, size_t cell, uint64_t now_ns)
{
    GridView *g = appGrid(app);
    if (cell >= g->grid.count)
        return;
    g->cursor = cell;
    if (cell >= g->albums.count) {
        appViewerOpen(app, g, cell - g->albums.count, now_ns);
        return;
    }
    char path[PHOTO_PATH_MAX];
    snprintf(path, sizeof(path), "%s", g->albums.items[cell].path);
    if (app->view == VIEW_FOLDERS) {
        openFolder(app, path);
        return;
    }
    snprintf(app->album_path, sizeof(app->album_path), "%s", path);
    app->album_open = true;
    app->album.cursor = 0;
    app->album.scroll = app->album.scroll_target = 0;
    build(app, &app->album);
}

bool appGridBack(App *app)
{
    if (app->view == VIEW_ALBUMS && app->album_open) {
        app->album_open = false;
        freeGrid(&app->album);
        return true;
    }
    if (app->view != VIEW_FOLDERS)
        return false;
    char from[PHOTO_PATH_MAX], up[PHOTO_PATH_MAX];
    snprintf(from, sizeof(from), "%s", app->folder);
    snprintf(up, sizeof(up), "%s", app->folder);
    if (!folderUp(up, app->config.library))
        return false;
    openFolder(app, up);
    GridView *g = &app->grids[VIEW_FOLDERS];
    for (size_t i = 0; i < g->albums.count; i++)  // On the folder it was in.
        if (strcmp(g->albums.items[i].path, from) == 0)
            appGridCursorTo(app, i);
    return true;
}
