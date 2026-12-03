// Renders KaiPhotos' screens on the host, with made-up photos, and checks every
// touch target: it must be reachable (not covered by another one), on the
// screen, and a tap on it must do something. Then the flows, by button and by
// touch: each action has both. Problems make the program fail.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "app.h"
#include "buttons.h"
#include "civil.h"
#include "font.h"
#include "gfx.h"
#include "lang.h"
#include "settings.h"
#include "preview.h"
#include "stubs.h"
#include "ui.h"
#include "ui_hit.h"

#define CONFIG "/tmp/kaiphotos_preview"
#define FRAME 16666667ull

static int g_problems;
uint64_t g_now = 5000000000ull;
static uint32_t g_pixels[GFX_FB_WIDTH * GFX_FB_HEIGHT];
PhotoIndex *g_stub_index;

static bool writePpm(const char *path, const uint32_t *pixels)
{
    FILE *f = fopen(path, "wb");
    if (!f)
        return false;
    fprintf(f, "P6\n%d %d\n255\n", GFX_FB_WIDTH, GFX_FB_HEIGHT);
    static unsigned char rgb[GFX_FB_WIDTH * 3];
    for (int y = 0; y < GFX_FB_HEIGHT; y++) {
        for (int x = 0; x < GFX_FB_WIDTH; x++) {
            uint32_t p = pixels[y * GFX_FB_WIDTH + x];
            rgb[x * 3] = p & 0xFF, rgb[x * 3 + 1] = (p >> 8) & 0xFF, rgb[x * 3 + 2] = (p >> 16) & 0xFF;
        }
        fwrite(rgb, 1, sizeof(rgb), f);
    }
    return fclose(f) == 0;
}

// --- The photos ---

static void addPhoto(PhotoIndex *index, const char *folder, int i, int64_t taken, int w, int h, int orientation)
{
    char path[256];
    snprintf(path, sizeof(path), "sdmc:/photos/%s/IMG_%04d.jpg", folder, 1000 + i);
    Photo p = {.path = path, .size = 3400000 + i * 1771, .mtime = taken, .taken = taken, .w = w, .h = h,
               .orientation = (uint8_t)orientation, .type = IMG_JPEG, .date_source = DATE_EXIF};
    photoIndexAdd(index, &p);
}

void makeIndex(PhotoIndex *index)
{
    static const char *const FOLDERS[] = {"Beach 2026", "Mountain trip", "Family", "City at night", "Garden/Spring"};
    Civil c = {2026, 11, 28, 17, 20, 11};
    int64_t day = civilSeconds(&c);
    memset(index, 0, sizeof(*index));
    snprintf(index->root, sizeof(index->root), "sdmc:/photos");
    for (int i = 0; i < 180; i++) {
        bool tall = i % 5 == 3;
        addPhoto(index, FOLDERS[i / 4 % 5], i, day - (int64_t)i * 86400 * (i < 40 ? 1 : 9) - i * 311, 4032, 3024, tall ? 6 : 1);
    }
    Photo odd[] = {
        {.path = "sdmc:/photos/Scans/letter.png", .size = 900000, .taken = PHOTO_NO_DATE, .w = 2480, .h = 3508, .orientation = 1, .type = IMG_PNG, .date_source = DATE_NONE},
        {.path = "sdmc:/photos/Scans/phone.heic", .size = 1200000, .taken = day - 400, .w = 0, .h = 0, .orientation = 1, .type = IMG_HEIC, .date_source = DATE_FILE, .error = IMG_ERR_FORMAT},
        {.path = "sdmc:/photos/Scans/poster.jpg", .size = 88000000, .taken = day - 500, .w = 30000, .h = 20000, .orientation = 1, .type = IMG_JPEG, .date_source = DATE_FILE, .error = IMG_ERR_TOO_BIG},
        {.path = "sdmc:/photos/Scans/a photo with a very long name that does not fit in its place on the screen at all.jpg", .size = 88000, .taken = day - 600, .w = 900, .h = 300, .orientation = 1, .type = IMG_JPEG, .date_source = DATE_NAME},
    };
    for (size_t i = 0; i < 4 && !getenv("KAI_SHOTS"); i++)
        photoIndexAdd(index, &odd[i]);
    photoIndexSort(index);
}

// --- Frames ---

// Frames go by, with nothing pressed.
void frames(App *app, int count)
{
    for (int i = 0; i < count; i++) {
        g_now += FRAME;
        appUpdate(app, g_now);
        gfxSetTarget(g_pixels, GFX_FB_WIDTH);
        if (i >= count - 1)
            uiDraw(app, g_now);
        else
            gfxSetTarget(NULL, 0), uiDraw(app, g_now);
        gfxSetTarget(NULL, 0);
    }
}

void press(App *app, uint64_t buttons)
{
    g_now += FRAME;
    appHandleButtons(app, buttons, g_now);
    frames(app, 2);
}

// Until nothing moves and all that was asked for came.
void settle(App *app)
{
    frames(app, 60);
}

// What a tap could change, to tell whether it did anything.
typedef struct {
    int view, overlay, menu_page, menu_cursor, settings_page, settings_cursor, welcome, picker_cursor, scroll, cursor;
    int turn, show, info, bars, tap_waiting, quit, calls, folders, album, scanning, send, stopping, copies;
    size_t at, favorites;
    uint64_t notices;
    Config config;
    char picker[PHOTO_PATH_MAX], folder[PHOTO_PATH_MAX];
    bool open;
} Snapshot;

static Snapshot snapshot(App *app)
{
    static Snapshot s;
    memset(&s, 0, sizeof(s));
    s.view = app->view, s.overlay = app->overlay, s.menu_page = app->menu_page, s.menu_cursor = app->menu_cursor;
    s.settings_page = app->settings_page, s.settings_cursor = app->settings_cursor, s.welcome = app->welcome_cursor;
    s.picker_cursor = app->picker_cursor, s.quit = app->quit, s.calls = g_stub_calls, s.album = app->album_open;
    s.scroll = app->grids[app->view].scroll, s.cursor = (int)app->grids[app->view].cursor;
    s.turn = app->viewer.turn, s.show = app->viewer.show.running, s.info = app->viewer.info, s.bars = app->viewer.bars;
    s.tap_waiting = app->viewer.tap_waiting, s.at = app->viewer.at, s.open = app->viewer.open;
    s.favorites = app->favorites.count, s.scanning = app->scan_asked;
    s.send = app->send_what, s.stopping = g_stub_transfer.stopping, s.copies = app->picker_copies;
    s.config = app->config;
    for (int i = 0; i < app->notices.count; i++)
        s.notices += app->notices.items[i].length_ns + app->notices.items[i].id * 7;
    snprintf(s.picker, sizeof(s.picker), "%s", app->picker_path);
    snprintf(s.folder, sizeof(s.folder), "%s", app->folder);
    return s;
}

// A point of the region that a tap reaches (no later region over it), or false.
static bool reachablePoint(int index, int *px, int *py)
{
    const HitRegion *r = uiHitAt(index);
    for (int gy = 1; gy < 8; gy++)
        for (int gx = 1; gx < 8; gx++) {
            int x = r->x + r->w * gx / 8, y = r->y + r->h * gy / 8;
            if (x >= 0 && y >= 0 && x < GFX_WIDTH && y < GFX_HEIGHT && uiHitFind(x, y) == r) {
                *px = x;
                *py = y;
                return true;
            }
        }
    return false;
}

static void problem(const char *scene, const char *what, const HitRegion *r)
{
    printf("TOUCH: %s: target kind %d (%d) at %d,%d %dx%d %s\n", scene, r->kind, r->arg, r->x, r->y, r->w, r->h, what);
    g_problems++;
}

// Taps each target in a child process (so the app state stays as it is) and
// checks that the tap changed something.
static void checkTouch(const char *name, App *app)
{
    if (uiHitCount() >= HIT_MAX_REGIONS)
        printf("TOUCH: %s: too many targets\n", name), g_problems++;
    for (int i = 0; i < uiHitCount(); i++) {
        const HitRegion *r = uiHitAt(i);
        if (r->kind == HIT_GRID || r->kind == HIT_BLOCK)
            continue;  // For drags only, or against taps.
        if (r->kind == HIT_TAB && r->arg == (int)app->view && !app->viewer.open)
            continue;  // The tab shown: a tap keeps it.
        int x, y;
        if (r->h < 12 && r->kind == HIT_CELL)
            continue;  // A cell's last pixels, at the grid's edge.
        if (!reachablePoint(i, &x, &y)) {
            problem(name, "is covered by others, or off the screen", r);
            continue;
        }
        fflush(stdout);
        pid_t pid = fork();
        if (pid == 0) {
            Snapshot before = snapshot(app);
            bool hit = appTap(app, x, y, g_now);
            Snapshot after = snapshot(app);
            _exit(hit && memcmp(&before, &after, sizeof(before)) != 0 ? 0 : 1);
        }
        int status = 0;
        waitpid(pid, &status, 0);
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
            problem(name, "does nothing when tapped", r);
    }
}

static const char *g_dir;

void render(const char *name, App *app)
{
    char path[512];
    settle(app);
    checkTouch(name, app);
    snprintf(path, sizeof(path), "%s/%s.ppm", g_dir, name);
    if (!writePpm(path, g_pixels))
        fprintf(stderr, "cannot write %s\n", path);
}

// Taps the last frame's target of this kind and arg. False if there is none or it's covered.
bool tap(App *app, HitKind kind, int arg)
{
    for (int i = uiHitCount() - 1; i >= 0; i--) {
        const HitRegion *r = uiHitAt(i);
        int x, y;
        if (r->kind == kind && r->arg == arg && reachablePoint(i, &x, &y)) {
            g_now += FRAME;
            bool ok = appTap(app, x, y, g_now);
            frames(app, 2);
            return ok;
        }
    }
    return false;
}

// A step of a flow (buttons or taps) that didn't do what it should.
void expect(bool ok, const char *what)
{
    if (!ok) {
        printf("FLOW: %s\n", what);
        g_problems++;
    }
}

// A finger from one place to another, over some frames.
static void drag(App *app, float x0, float y0, float x1, float y1, int steps)
{
    float x[2] = {x0, 0}, y[2] = {y0, 0};
    for (int i = 0; i <= steps; i++) {
        x[0] = x0 + (x1 - x0) * (float)i / (float)steps;
        y[0] = y0 + (y1 - y0) * (float)i / (float)steps;
        g_now += FRAME;
        appHandleTouch(app, 1, x, y, g_now);
        frames(app, 1);
    }
    appHandleTouch(app, 0, x, y, g_now += FRAME);
    frames(app, 1);
}

static void pinch(App *app, float cx, float cy, float from, float to)
{
    float x[2], y[2] = {cy, cy};
    for (int i = 0; i <= 10; i++) {
        float d = from + (to - from) * (float)i / 10.0f;
        x[0] = cx - d / 2, x[1] = cx + d / 2;
        appHandleTouch(app, 2, x, y, g_now += FRAME);
        frames(app, 1);
    }
    appHandleTouch(app, 1, x, y, g_now += FRAME);  // One finger lifts first: nothing moves or opens.
    appHandleTouch(app, 0, x, y, g_now += FRAME);
    frames(app, 1);
}

// --- The scenes ---

static void welcomeScenes(App *app)
{
    expect(app->overlay == OVERLAY_WELCOME, "the first run shows the welcome");
    render("welcome", app);
    press(app, HidNpadButton_Plus);
    expect(app->overlay == OVERLAY_EXIT, "+ in the welcome asks to exit");
    render("welcome_exit", app);
    press(app, HidNpadButton_B);
    expect(app->overlay == OVERLAY_WELCOME, "B in that question comes back to the welcome");
    press(app, HidNpadButton_Down);
    press(app, HidNpadButton_A);
    expect(app->overlay == OVERLAY_PICKER, "the welcome's second choice opens the picker");
    snprintf(app->picker_path, sizeof(app->picker_path), "sdmc:/");
    static const char *const NAMES[] = {"brewstore", "config", "DCIM", "music", "photos", "Pictures from the old phone", "switch", "videos", "z"};
    app->picker_names = app->picker_names ? app->picker_names : calloc(PICKER_MAX, sizeof(*app->picker_names));
    for (int i = 0; i < 9; i++)
        snprintf(app->picker_names[i], sizeof(app->picker_names[i]), "%s", NAMES[i]);
    app->picker_count = 9;
    app->picker_cursor = 4;
    render("picker", app);
    expect(tap(app, HIT_PICKER_ROW, 4) && strcmp(app->picker_path, "sdmc:/photos") == 0, "a tap opens a folder");
    render("picker_folder", app);
    press(app, HidNpadButton_B);
    expect(strcmp(app->picker_path, "sdmc:/") == 0, "B goes a folder up");
    press(app, HidNpadButton_B);
    expect(app->overlay == OVERLAY_WELCOME, "B at the card's top leaves the picker");
    app->welcome_cursor = 1;
    press(app, HidNpadButton_A);
    snprintf(app->picker_path, sizeof(app->picker_path), "sdmc:/photos");
    press(app, HidNpadButton_Y);
    expect(app->overlay == OVERLAY_NONE && strcmp(app->config.library, "sdmc:/photos") == 0, "Y uses the picker's folder");
    render("looking", app);
    expect(app->scanning, "choosing a folder looks for photos");
    g_stub_scan_ready = true;
    g_stub_scan_ok = false;
    frames(app, 2);
    render("folder_missing", app);
    press(app, HidNpadButton_A);
    expect(app->scanning, "A on an empty grid looks again");
    g_stub_scan_ready = g_stub_scan_ok = true;
    snprintf(g_stub_scan.root, sizeof(g_stub_scan.root), "sdmc:/photos");
    frames(app, 2);
    render("empty", app);
    press(app, HidNpadButton_X);
    expect(app->overlay == OVERLAY_PICKER, "X on an empty grid chooses a folder");
    press(app, HidNpadButton_Minus);
    expect(app->overlay == OVERLAY_NONE, "minus cancels the picker");
}

static void giveScan(App *app)
{
    appScan(app, true, g_now);
    makeIndex(&g_stub_scan);
    g_stub_scan_ready = g_stub_scan_ok = true;
    frames(app, 2);
}

static void gridScenes(App *app)
{
    giveScan(app);
    expect(app->index.count == 184, "the photos found are used");
    render("photos", app);
    frames(app, 700);  // The notice goes.
    for (int size = 0; size < 3; size++) {
        press(app, HidNpadButton_Minus);
        char name[32];
        snprintf(name, sizeof(name), "photos_size%d", app->config.grid_size);
        render(name, app);
    }
    expect(app->config.grid_size == 1, "minus goes around the three sizes");
    expect(tap(app, HIT_GRID_SIZE, 0) && app->config.grid_size == 2, "its button does too");
    pinch(app, 600, 400, 300, 180);
    expect(app->config.grid_size == 1 && !app->viewer.open, "a pinch makes the grid smaller, and opens nothing");

    GridView *g = appGrid(app);
    size_t at = g->cursor;
    press(app, HidNpadButton_R);
    expect(g->cursor > at && photoMonth(app->index.items[g->list.photos[g->cursor]].taken) ==
                                 photoMonth(app->index.items[g->list.photos[0]].taken) - 1, "R goes to the next month");
    press(app, HidNpadButton_L);
    expect(g->cursor == 0, "L goes back");
    press(app, HidNpadButton_Right);
    press(app, HidNpadButton_Down);
    expect(g->cursor == 7, "the d-pad moves the cursor");
    press(app, HidNpadButton_StickRRight);
    expect(g->cursor == 8, "the right stick's right moves it too");
    press(app, HidNpadButton_StickRLeft);
    expect(g->cursor == 7, "and its left");
    press(app, HidNpadButton_Y);
    expect(app->favorites.count == 1, "Y makes a favorite");
    render("photos_favorite", app);
    frames(app, 700);
    int scroll = g->scroll;
    drag(app, 500, 500, 500, 200, 8);
    expect(g->scroll > scroll, "a drag scrolls");
    settle(app), settle(app), settle(app);
    render("photos_scrolled", app);
    drag(app, 1250, 100, 1250, 600, 20);
    expect(g->scroll > gridMaxScroll(&g->grid, appGridHeight(app)) * 8 / 10, "the dates at the side go far");
    app->date_drag = true;
    app->touch = (TouchTracker){.down = true, .last_y = 420};
    render("photos_dates", app);
    app->date_drag = false;
    touchReset(&app->touch);

    // A finger that stays: the star, and no opening.
    size_t favorites = app->favorites.count;
    float x[2] = {0}, y[2] = {0};
    for (int i = 0; i < uiHitCount(); i++)
        if (uiHitAt(i)->kind == HIT_CELL && uiHitAt(i)->h > 60)
            x[0] = (float)(uiHitAt(i)->x + 30), y[0] = (float)(uiHitAt(i)->y + 30);
    for (int i = 0; i < 60; i++) {
        appHandleTouch(app, 1, x, y, g_now += FRAME);
        frames(app, 1);
    }
    appHandleTouch(app, 0, x, y, g_now += FRAME);
    expect(app->favorites.count == favorites + 1 && !app->viewer.open, "holding a finger on a photo makes it a favorite");
    frames(app, 700);

    press(app, HidNpadButton_ZR);
    expect(app->view == VIEW_ALBUMS, "ZR changes tab");
    render("albums", app);
    press(app, HidNpadButton_A);
    expect(app->album_open, "A opens an album");
    render("album", app);
    press(app, HidNpadButton_B);
    expect(!app->album_open, "B closes it");
    expect(tap(app, HIT_CELL, 1) && app->album_open, "a tap opens an album");
    expect(tap(app, HIT_BACK, 0) && !app->album_open, "Back closes it");
    press(app, HidNpadButton_R);
    expect(app->view == VIEW_FAVORITES, "L and R change tab outside Photos");
    render("favorites", app);
    press(app, HidNpadButton_ZR);
    render("folders", app);
    press(app, HidNpadButton_A);
    expect(strcmp(app->folder, "sdmc:/photos") != 0, "A opens a folder");
    render("folder", app);
    press(app, HidNpadButton_B);
    expect(strcmp(app->folder, "sdmc:/photos") == 0, "B goes up");
    press(app, HidNpadButton_ZR);
    expect(app->view == VIEW_PHOTOS, "the tabs go around");
    app->config.group = GROUP_DAY;
    appRebuildGrids(app);
    render("photos_days", app);
    app->config.group = GROUP_NONE;
    app->config.order = ORDER_NAME;
    appRebuildGrids(app);
    render("photos_names", app);
    app->config.order = app->config.group = 0;
    appRebuildGrids(app);
    appScan(app, false, g_now);
    render("photos_looking", app);
    makeIndex(&g_stub_scan);
    g_stub_scan_ready = true;
    frames(app, 2);
}

static void favoritesEmpty(App *app)
{
    Favorites kept = app->favorites;
    memset(&app->favorites, 0, sizeof(app->favorites));
    appRebuildGrids(app);
    appSetView(app, VIEW_FAVORITES);
    render("favorites_empty", app);
    app->favorites = kept;
    appRebuildGrids(app);
    appSetView(app, VIEW_PHOTOS);
}

static void menuScenes(App *app)
{
    press(app, HidNpadButton_Plus);
    expect(app->overlay == OVERLAY_MENU, "+ opens the menu");
    render("menu", app);
    app->menu_cursor = 1;
    press(app, HidNpadButton_A);
    expect(app->menu_page == MENU_PAGE_SHOW, "Slideshow opens its page");
    render("menu_slideshow", app);
    expect(tap(app, HIT_MENU_BACK, 0) && app->menu_page == MENU_PAGE_MAIN && app->menu_cursor == 1,
           "its Back goes to the menu, on its row");
    press(app, HidNpadButton_Down);
    press(app, HidNpadButton_Right);
    expect(app->menu_page == MENU_PAGE_VIEW, "right opens View");
    render("menu_view", app);
    press(app, HidNpadButton_Right);
    expect(app->config.order == ORDER_OLDEST, "right changes the order");
    press(app, HidNpadButton_Left);
    expect(app->config.order == ORDER_NEWEST, "left changes it back");
    press(app, HidNpadButton_B);
    press(app, HidNpadButton_Plus);
    expect(app->overlay == OVERLAY_EXIT, "+ in the menu asks to exit");
    render("exit", app);
    press(app, HidNpadButton_Plus);
    expect(app->quit, "+ again exits");
    app->quit = false;
    press(app, HidNpadButton_B);
    expect(app->overlay == OVERLAY_NONE, "B closes the question");
    press(app, HidNpadButton_Plus);
    app->menu_cursor = 4;
    press(app, HidNpadButton_A);
    expect(app->overlay == OVERLAY_SETTINGS, "the menu opens Settings");
    render("settings", app);
    for (int page = SETTINGS_PAGE_LIBRARY; page < SETTINGS_PAGE_COUNT; page++) {
        SettingRow rows[SETTINGS_PAGE_MAX_ROWS];
        app->settings_cursor = settingPageOpener((SettingsPage)page);
        press(app, HidNpadButton_A);
        expect(app->settings_page == page, "a row opens its page");
        int count = settingsPageRows((SettingsPage)page, rows);
        for (int i = 0; i < count; i++) {  // Each row's help must fit: seen in the pictures.
            char name[48];
            app->settings_cursor = rows[i];
            snprintf(name, sizeof(name), "settings_%d_%d", page, i);
            render(name, app);
        }
        press(app, HidNpadButton_B);
        expect(app->settings_page == SETTINGS_PAGE_MAIN, "B goes back to the main page");
    }
    app->settings_cursor = SETTING_ABOUT;
    press(app, HidNpadButton_A);
    expect(app->settings_page == SETTINGS_PAGE_ABOUT, "About opens its page");
    app->settings_cursor = SETTING_CREDITS;
    press(app, HidNpadButton_A);
    expect(app->overlay == OVERLAY_ABOUT, "Credits and licenses opens");
    render("about", app);
    press(app, HidNpadButton_B);
    expect(app->overlay == OVERLAY_SETTINGS && app->settings_page == SETTINGS_PAGE_ABOUT, "B goes back to About's page");
    updateScenes(app);
    press(app, HidNpadButton_B);
    press(app, HidNpadButton_B);
    expect(app->overlay == OVERLAY_NONE, "B closes Settings");
}

static void zoomFlows(App *app)
{
    Viewer *v = &app->viewer;
    press(app, HidNpadButton_Up);
    settle(app);
    expect(viewZoomed(&v->view), "up zooms in");
    size_t at = v->at;
    float cx = v->view.cx;
    press(app, HidNpadButton_Right);
    expect(v->at == at && v->view.cx > cx, "zoomed in, right moves the photo, not to the next");
    press(app, HidNpadButton_R);
    expect(v->at == at + 1 && !viewZoomed(&v->view), "R changes photo even zoomed in, and the next is whole");
    press(app, HidNpadButton_L);
    press(app, HidNpadButton_A);
    settle(app);
    expect(viewPercent(&v->view) == 100, "A goes to 100 %");
    render("photo_zoomed", app);
    expect(v->detail && v->detail_denom == 1, "zoomed in, the photo's detail is read");
    cx = v->view.cx;
    drag(app, 700, 300, 600, 300, 6);
    expect(v->view.cx > cx, "a drag moves the zoomed photo");
    appViewerSticks(app, -1.0f, 0, 0, 0.1f);
    expect(v->view.cx < cx + 400, "the left stick moves it");
    press(app, HidNpadButton_A);
    settle(app);
    expect(!viewZoomed(&v->view), "A again shows it whole");
    for (int i = 0; i < 20; i++)
        appViewerSticks(app, 0, 0, -1.0f, 0.05f);
    expect(viewZoomed(&v->view), "the right stick up zooms in");
    for (int i = 0; i < 60; i++)
        appViewerSticks(app, 0, 0, 1.0f, 0.05f);
    expect(!viewZoomed(&v->view), "and down, out");
    pinch(app, 640, 360, 150, 450);
    expect(viewZoomed(&v->view), "a pinch zooms in");
    pinch(app, 640, 360, 500, 60);
    expect(!viewZoomed(&v->view), "and out");
    settle(app);
    tap(app, HIT_PHOTO, 0);
    tap(app, HIT_PHOTO, 0);
    settle(app);
    expect(viewZoomed(&v->view) && v->bars, "a double tap zooms in, and leaves the bars");
    press(app, HidNpadButton_A);
    settle(app);
}

static void viewerScenes(App *app)
{
    Viewer *v = &app->viewer;
    appGridCursorTo(app, 7);
    settle(app);
    g_stub_hold = true;
    press(app, HidNpadButton_A);
    expect(v->open && v->at == 7, "A opens the photo under the cursor");
    render("photo_loading", app);
    g_stub_hold = false;
    render("photo", app);
    press(app, HidNpadButton_Right);
    expect(v->at == 8, "right shows the next photo");
    frames(app, 4);
    expect(v->slide != 0.0f, "it slides in");
    settle(app);
    render("photo_tall", app);
    press(app, HidNpadButton_Left);
    press(app, HidNpadButton_StickRRight);
    expect(v->at == 8, "the right stick's right shows the next photo too");
    press(app, HidNpadButton_StickRLeft);
    expect(v->at == 7, "and its left, the one before");
    settle(app);
    expect(tap(app, HIT_PHOTO_NEXT, 0) && v->at == 8, "a tap at the right side shows the next");
    expect(tap(app, HIT_PHOTO_PREV, 0) && v->at == 7, "and at the left, the one before");
    settle(app);
    drag(app, 900, 360, 400, 360, 6);
    expect(v->at == 8, "a swipe left shows the next");
    settle(app);
    drag(app, 400, 360, 900, 360, 6);
    expect(v->at == 7, "and right, the one before");
    settle(app);
    zoomFlows(app);
    press(app, HidNpadButton_StickR);
    expect(v->turn == 1, "the right stick's press turns it");
    render("photo_turned", app);
    expect(tap(app, HIT_PHOTO_TURN, 0) && v->turn == 2, "its button too");
    press(app, HidNpadButton_R);
    press(app, HidNpadButton_L);
    expect(v->turn == 0, "another photo isn't turned");
    g_stub_exif = true;
    appViewerDrop(app);
    press(app, HidNpadButton_X);
    render("photo_info", app);
    app->config.show_gps = true;
    render("photo_info_place", app);
    app->config.show_gps = false;
    expect(tap(app, HIT_PHOTO_INFO, 0) && !v->info, "its cross closes the details");
    expect(tap(app, HIT_PHOTO_INFO, 0) && v->info, "the i opens them");
    press(app, HidNpadButton_B);
    expect(!v->info && v->open, "B closes the details first");
    size_t favorites = app->favorites.count;
    press(app, HidNpadButton_Y);
    expect(app->favorites.count != favorites, "Y changes the star");
    expect(tap(app, HIT_PHOTO_STAR, 0) && app->favorites.count == favorites, "the star too");
    frames(app, 900);
    press(app, HidNpadButton_Minus);
    expect(!v->bars, "minus hides the bars");
    render("photo_bare", app);
    expect(tap(app, HIT_PHOTO, 0), "a tap on the photo");
    frames(app, 30);
    expect(v->bars, "brings them back");
    press(app, HidNpadButton_Plus);
    render("photo_menu", app);
    press(app, HidNpadButton_B);
    // Another order while a photo is open: it stays on it.
    long photo = appViewerPhoto(app);
    press(app, HidNpadButton_Plus);
    app->menu_cursor = 2;
    press(app, HidNpadButton_A);
    press(app, HidNpadButton_A);
    expect(app->config.order == ORDER_OLDEST && appViewerPhoto(app) == photo, "another order keeps the photo open");
    press(app, HidNpadButton_Left);
    press(app, HidNpadButton_B);
    press(app, HidNpadButton_B);
    expect(app->config.order == ORDER_NEWEST && v->open, "and back");
    expect(tap(app, HIT_PHOTO_BACK, 0) && !v->open, "its arrow closes the viewer");
    expect(appGrid(app)->cursor == 7, "the grid is on the photo it showed");
}

static void showScenes(App *app)
{
    Viewer *v = &app->viewer;
    app->config.show_seconds = 3;
    expect(tap(app, HIT_CELL, 8) && v->open, "a tap opens a photo");
    settle(app);
    press(app, HidNpadButton_ZR);
    expect(v->show.running && app->keep_awake, "ZR starts the slideshow, and the console stays awake");
    size_t at = v->at;
    frames(app, 100);
    expect(v->at == at, "a photo stays its time");
    for (int i = 0; i < 120 && v->at == at; i++)
        frames(app, 1);
    expect(v->at == at + 1, "then the next comes");
    frames(app, 10);
    expect(v->fade_ns != 0, "fading");
    gfxSetTarget(NULL, 0);
    render("slideshow", app);
    expect(tap(app, HIT_SHOW_PAUSE, 0) && !v->show.running && v->open, "a tap pauses it, on its photo");
    frames(app, 2);
    expect(!app->keep_awake, "and the console may sleep again");
    expect(tap(app, HIT_PHOTO_SHOW, 0) && v->show.running, "its button starts it");
    press(app, HidNpadButton_B);
    expect(!v->show.running && v->open, "B pauses it");
    press(app, HidNpadButton_B);
    expect(!v->open, "and B again closes the photo");
    app->config.show_landscape = true;
    press(app, HidNpadButton_Plus);
    app->menu_cursor = 1;
    press(app, HidNpadButton_A);
    app->menu_cursor = 1;
    press(app, HidNpadButton_A);
    expect(v->show.running && app->overlay == OVERLAY_NONE, "the menu plays shuffled");
    for (int i = 0; i < 8; i++) {
        frames(app, 220);
        int w, h;
        photoUprightSize(&app->index.items[appViewerPhoto(app)], &w, &h);
        expect(w >= h, "only wide photos");
    }
    press(app, HidNpadButton_Plus);
    expect(!v->show.running && app->overlay == OVERLAY_MENU, "+ pauses it and opens the menu");
    app->menu_cursor = 1;
    press(app, HidNpadButton_A);
    app->menu_cursor = 2;
    press(app, HidNpadButton_A);
    expect(app->view == VIEW_FAVORITES && v->show.running, "the menu plays the favorites");
    press(app, HidNpadButton_A);
    press(app, HidNpadButton_Y);  // The photo is no longer a favorite while it's shown among them.
    expect(v->open, "unmarking a favorite leaves its photo open");
    press(app, HidNpadButton_B);
    expect(!v->open && appGrid(app)->list.count == app->favorites.count, "and it's gone from the grid after");
    app->config.show_landscape = false;
    appSetView(app, VIEW_PHOTOS);
}

static void openNamed(App *app, const char *name)
{
    GridView *g = appGrid(app);
    for (size_t i = 0; i < g->list.count; i++)
        if (strstr(app->index.items[g->list.photos[i]].path, name))
            appViewerOpen(app, g, i, g_now);
}

static void errorScenes(App *app)
{
    static const char *const NAMES[] = {"phone.heic", "poster.jpg", "very long name", "letter.png"};
    for (int i = 0; i < 4; i++) {
        char name[32];
        openNamed(app, NAMES[i]);
        expect(app->viewer.open, "a photo that can't be shown opens");
        snprintf(name, sizeof(name), "photo_odd%d", i);
        render(name, app);
    }
    g_stub_cut = true;
    appViewerDrop(app);
    openNamed(app, "poster.jpg");
    render("photo_small_preview", app);
    g_stub_cut = false;
    // The photo goes while it's open.
    openNamed(app, "letter.png");
    appScan(app, true, g_now);
    makeIndex(&g_stub_scan);
    long at = photoIndexFind(&g_stub_scan, "sdmc:/photos/Scans/letter.png");
    free(g_stub_scan.items[at].path);
    memmove(&g_stub_scan.items[at], &g_stub_scan.items[at + 1], (g_stub_scan.count - (size_t)at - 1) * sizeof(Photo));
    g_stub_scan.count--;
    g_stub_scan_ready = g_stub_scan_ok = true;
    frames(app, 3);
    expect(!app->viewer.open && app->index.count == 183, "a photo that went while it was open closes");
    render("photos_after", app);
}

// docs/screenshots: the same screens, with finer pictures and no odd photos.
static void shots(App *app)
{
    appUseLibrary(app, "sdmc:/photos", g_now);
    app->overlay = OVERLAY_NONE;
    makeIndex(&g_stub_scan);
    g_stub_scan_ready = g_stub_scan_ok = true;
    frames(app, 700);
    appToggleFavorite(app, appGrid(app)->list.photos[9], g_now);
    frames(app, 700);
    render("photos", app);
    appSetView(app, VIEW_ALBUMS);
    render("albums", app);
    appSetView(app, VIEW_FOLDERS);
    render("folders", app);
    appSetView(app, VIEW_PHOTOS);
    g_stub_exif = true;
    appViewerOpen(app, appGrid(app), 14, g_now);
    render("photo", app);
    press(app, HidNpadButton_X);
    render("details", app);
    press(app, HidNpadButton_X);
    press(app, HidNpadButton_A);
    render("zoom", app);
    appViewerClose(app);
    appOpenSettings(app);
    app->settings_page = SETTINGS_PAGE_DISPLAY;
    app->settings_cursor = SETTING_ACCENT;
    render("settings", app);
}

// KAI_LANG_FILE names a language file: the screens are drawn in it (the
// Makefile draws every language in data/, to see what no longer fits).
static void useLanguageFile(void)
{
    const char *path = getenv("KAI_LANG_FILE");
    FILE *f = path ? fopen(path, "rb") : NULL;
    static char text[1 << 20];
    size_t size = f ? fread(text, 1, sizeof(text), f) : 0;
    if (f)
        fclose(f);
    if (path && (!size || !langLoadText(text, size)))
        fprintf(stderr, "cannot read the language in %s\n", path);
}

int main(int argc, char **argv)
{
    g_dir = argc > 1 ? argv[1] : ".";
    useLanguageFile();
    if (!fontInit()) {
        fprintf(stderr, "fonts failed\n");
        return 1;
    }
    if (system("rm -rf " CONFIG " && mkdir -p " CONFIG) != 0)
        return 1;
    static App app;
    appInit(&app, CONFIG);
    appStartLanguages(&app);
    g_stub_index = &app.index;
    app.sys = (SysInfo){true, 21, 47, true, 82, true};
    if (getenv("KAI_SHOTS")) {
        shots(&app);
        appFree(&app);
        return g_problems ? 1 : 0;
    }
    welcomeScenes(&app);
    gridScenes(&app);
    favoritesEmpty(&app);
    menuScenes(&app);
    captureScenes(&app);
    memoryScenes(&app);
    networkScenes(&app);
    sendScenes(&app);
    viewerScenes(&app);
    showScenes(&app);
    errorScenes(&app);
    appFree(&app);
    photoIndexFree(&g_stub_scan);
    printf("%s: %d problems\n", langName(), g_problems);
    langFreeAll();
    fontExit();
    return g_problems ? 1 : 0;
}
