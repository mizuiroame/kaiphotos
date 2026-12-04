// The application: its data, looking for photos, and where buttons and touches go.
#include "app.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "buttons.h"
#include "capture.h"
#include "davnet.h"
#include "gfx.h"
#include "lang.h"
#include "photoscan.h"
#include "settings.h"
#include "thumbs.h"
#include "thumbstore.h"
#include "ui_hit.h"

#define HOLD_NS 600000000ull
#define FRAME_MAX_S 0.1f
#define MB (1024ull * 1024ull)
#define GRID_PINCH_IN 0.75f
#define GRID_PINCH_OUT 1.33f

static bool filePath(const App *app, char *out, size_t size, const char *name)
{
    int n = snprintf(out, size, "%s/%s", app->config_folder, name);
    return n > 0 && (size_t)n < size;
}

void appNotify(App *app, NoticeKind kind, const char *message, uint64_t now_ns)
{
    noticePush(&app->notices, kind, message, now_ns);
}

void appToast(App *app, const char *message, uint64_t now_ns)
{
    appNotify(app, NOTICE_INFO, message, now_ns);
}

void appSaveConfig(App *app, uint64_t now_ns)
{
    if (!configSave(&app->config, app->config_folder))
        appNotify(app, NOTICE_ERROR, T("The settings couldn't be saved on the card."), now_ns);
}

void appInit(App *app, const char *config_folder)
{
    char path[CONFIG_FOLDER_MAX + 32];
    memset(app, 0, sizeof(*app));
    snprintf(app->config_folder, sizeof(app->config_folder), "%s", config_folder);
    configLoad(&app->config, config_folder);
    if (filePath(app, path, sizeof(path), "favorites.txt"))
        favoritesLoad(&app->favorites, path);
    if (filePath(app, path, sizeof(path), "index-sd.bin") && photoIndexLoad(&app->index, path) &&
        strcmp(app->index.root, app->config.library) != 0)
        photoIndexFree(&app->index);  // Another folder's.
    if (filePath(app, path, sizeof(path), "thumbs"))
        thumbStoreOpen(path, (uint64_t)app->config.cache_mb * MB);
    snprintf(app->folder, sizeof(app->folder), "%s", app->config.library);
    app->settings_cursor = SETTING_OPEN_LIBRARY;
    if (!app->config.library[0])
        app->overlay = OVERLAY_WELCOME;
}

static void freeGridView(GridView *g)
{
    photoListFree(&g->list);
    albumListFree(&g->albums);
    gridFree(&g->grid);
    memset(g, 0, sizeof(*g));
}

void appFree(App *app)
{
    appSendExit();
    appShareExit(app);
    photoScanStop();
    showStop(&app->viewer.show);
    appViewerDrop(app);
    thumbsClear();
    for (int i = 0; i < VIEW_COUNT; i++)
        freeGridView(&app->grids[i]);
    freeGridView(&app->album);
    photoIndexFree(&app->index);
    favoritesFree(&app->favorites);
    free(app->picker_names);
    app->picker_names = NULL;
    thumbStoreClose();
}

// --- Favorites ---

bool appIsFavorite(const App *app, uint32_t photo)
{
    return photo < app->index.count && favoritesHas(&app->favorites, app->index.items[photo].path);
}

void appToggleFavorite(App *app, uint32_t photo, uint64_t now_ns)
{
    if (photo >= app->index.count)
        return;
    char path[CONFIG_FOLDER_MAX + 32];
    bool on = !appIsFavorite(app, photo);
    bool ok = favoritesSet(&app->favorites, app->index.items[photo].path, on) &&
              filePath(app, path, sizeof(path), "favorites.txt") && favoritesSave(&app->favorites, path);
    if (!ok) {
        appNotify(app, NOTICE_ERROR, T("The favorites couldn't be saved on the card."), now_ns);
        return;
    }
    appNotify(app, NOTICE_DONE, on ? T("Added to favorites.") : T("Removed from favorites."), now_ns);
    // The viewer may be going through them: made again when it closes.
    if (!app->viewer.open || app->viewer.from != &app->grids[VIEW_FAVORITES])
        app->grids[VIEW_FAVORITES].built = false;
}

// --- Looking for photos ---

void appScan(App *app, bool asked, uint64_t now_ns)
{
    if (!app->config.library[0])
        return;
    if (app->scanning) {
        if (asked)
            appToast(app, T("KaiPhotos is already looking for photos."), now_ns);
        app->scan_asked = app->scan_asked || asked;
        return;
    }
    bool wanted = app->config.captures != CAPTURES_OFF;
    bool captures = wanted && captureScanBeside(app->config.library);
    app->scanning = photoScanStart(app->config.library, captures ? CAPTURE_ROOT : NULL,
                                   wanted && app->config.captures_memory, davConfigured(), &app->index);
    app->scan_asked = asked;
    app->scan_found = 0;
}

void appUseLibrary(App *app, const char *folder, uint64_t now_ns)
{
    if (strcmp(app->config.library, folder) != 0) {
        appViewerClose(app);
        snprintf(app->config.library, sizeof(app->config.library), "%s", folder);
        photoIndexFree(&app->index);
        app->album_open = false;
        app->library_missing = false;
        snprintf(app->folder, sizeof(app->folder), "%s", folder);
        appRebuildGrids(app);
        appSaveConfig(app, now_ns);
    }
    app->scan_again = app->scanning;  // What it's finding is another folder's: this one is next.
    if (!app->scanning)
        appScan(app, true, now_ns);
}

static bool sameIndex(const PhotoIndex *a, const PhotoIndex *b)
{
    if (a->count != b->count || strcmp(a->root, b->root) != 0)
        return false;
    for (size_t i = 0; i < a->count; i++) {
        const Photo *p = &a->items[i], *q = &b->items[i];
        if (strcmp(p->path, q->path) != 0 || p->size != q->size || p->mtime != q->mtime || p->taken != q->taken ||
            p->error != q->error)
            return false;
    }
    return true;
}

// The viewer stays on its photo in the new index, or closes if it's gone.
static void useIndex(App *app, PhotoIndex *fresh)
{
    Viewer *v = &app->viewer;
    char path[PHOTO_PATH_MAX] = "", file[CONFIG_FOLDER_MAX + 32];
    long photo = appViewerPhoto(app);
    if (photo >= 0)
        snprintf(path, sizeof(path), "%s", app->index.items[photo].path);
    if (v->show.running)
        appShowToggle(app, app->frame_ns);
    photoIndexFree(&app->index);
    app->index = *fresh;
    appRebuildGrids(app);
    if (v->open) {
        long at = photoIndexFind(&app->index, path);
        at = at >= 0 ? photoListFind(&v->from->list, (uint32_t)at) : -1;
        appViewerDrop(app);
        v->view_key = 0;
        v->fade_ns = 0;
        if (at >= 0)
            v->at = (size_t)at;
        else
            v->open = false;
    }
    if (filePath(app, file, sizeof(file), "index-sd.bin"))
        photoIndexSave(&app->index, file);  // If it can't be kept, it's made again next time.
}

static void scanMessage(App *app, bool ok, uint64_t now_ns)
{
    char text[NOTICE_TEXT_MAX];
    if (!ok) {
        snprintf(text, sizeof(text), T("The folder %s can't be opened."), app->config.library);
        appNotify(app, NOTICE_ERROR, text, now_ns);
    } else if (app->scan_asked) {
        size_t n = app->index.count;
        snprintf(text, sizeof(text), n == 1 ? T("%d photo found.") : T("%d photos found."), (int)n);
        appNotify(app, NOTICE_DONE, text, now_ns);
    }
}

// The service didn't give the console's memory's captures: why, and that the rest is there.
static void memoryMessage(App *app, uint64_t now_ns)
{
    ScanMemory report;
    photoScanMemory(&report);
    if (report.status == CAPS_MEM_OK)
        return;
    char code[16], text[NOTICE_TEXT_MAX];
    if (report.result)
        capsMemResultText(report.result, code, sizeof(code));
    else
        snprintf(code, sizeof(code), "%s", T("no memory"));
    snprintf(text, sizeof(text), T("The captures in the console's memory couldn't be read (%s). The microSD's are shown."),
             code);
    appNotify(app, NOTICE_ERROR, text, now_ns);
}

static void takeScan(App *app, uint64_t now_ns)
{
    PhotoIndex fresh;
    bool ok;
    photoScanBusy(&app->scan_found);
    if (!app->scanning || !photoScanTake(&fresh, &ok))
        return;
    app->scanning = false;
    if (app->scan_again || (ok && strcmp(fresh.root, app->config.library) != 0)) {
        app->scan_again = false;
        photoIndexFree(&fresh);
        appScan(app, true, now_ns);
        return;
    }
    app->scanned_once = true;
    app->library_missing = !ok;
    if (ok && !sameIndex(&app->index, &fresh))
        useIndex(app, &fresh);
    else
        photoIndexFree(&fresh);
    scanMessage(app, ok, now_ns);
    if (ok) {
        memoryMessage(app, now_ns);
        appNetworkScanMessage(app, now_ns);
    }
    app->scan_asked = false;
}

// --- Each frame ---

void appUpdate(App *app, uint64_t now_ns)
{
    float seconds = app->frame_ns && now_ns > app->frame_ns ? (float)(now_ns - app->frame_ns) / 1e9f : 0.0f;
    if (seconds > FRAME_MAX_S)
        seconds = FRAME_MAX_S;
    app->frame_ns = now_ns;
    takeScan(app, now_ns);
    appUpdatesTick(app, now_ns);
    appNetworkTick(app, now_ns);
    appNextcloudTick(app, now_ns);
    appSendTick(app, now_ns);
    appShareTick(app, now_ns);
    thumbsFrame(now_ns);
    appViewerUpdate(app, seconds, now_ns);
    if (!app->viewer.open)
        appGridStep(app, seconds);
    app->keep_awake = app->viewer.open && app->viewer.show.running;
    app->notice_count = noticeVisible(&app->notices, now_ns, app->notice_views);
}

void appSetView(App *app, ViewTab view)
{
    app->view = view;
    kineticStop(&app->kinetic);
    appGrid(app);
}

// --- Buttons ---

// The right stick as the d-pad, where it has nothing of its own to do.
static uint64_t rightStickAsDpad(uint64_t pressed)
{
    static const uint64_t MAP[4][2] = {{HidNpadButton_StickRUp, HidNpadButton_Up},
                                       {HidNpadButton_StickRDown, HidNpadButton_Down},
                                       {HidNpadButton_StickRLeft, HidNpadButton_Left},
                                       {HidNpadButton_StickRRight, HidNpadButton_Right}};
    for (int i = 0; i < 4; i++)
        if (pressed & MAP[i][0])
            pressed = (pressed & ~MAP[i][0]) | MAP[i][1];
    return pressed;
}

static void gridMoves(App *app, uint64_t pressed)
{
    if (pressed & BUTTONS_UP)
        appGridMove(app, 0, -1);
    if (pressed & BUTTONS_DOWN)
        appGridMove(app, 0, 1);
    if (pressed & (BUTTONS_LEFT | HidNpadButton_StickRLeft))
        appGridMove(app, -1, 0);
    if (pressed & (BUTTONS_RIGHT | HidNpadButton_StickRRight))
        appGridMove(app, 1, 0);
    if (pressed & HidNpadButton_StickRUp)
        appGridPage(app, -1);
    if (pressed & HidNpadButton_StickRDown)
        appGridPage(app, 1);
}

static void switchView(App *app, int delta)
{
    appSetView(app, (ViewTab)((app->view + VIEW_COUNT + delta) % VIEW_COUNT));
}

static void gridButtons(App *app, uint64_t pressed, uint64_t now_ns)
{
    int side = (pressed & HidNpadButton_R ? 1 : 0) - (pressed & HidNpadButton_L ? 1 : 0);
    if (pressed & HidNpadButton_ZL)
        switchView(app, -1);
    if (pressed & HidNpadButton_ZR)
        switchView(app, 1);
    if (side && app->view == VIEW_PHOTOS && app->config.order != ORDER_NAME)
        appGridMonth(app, side);
    else if (side)
        switchView(app, side);
    gridMoves(app, pressed);
    GridView *g = appGrid(app);
    long photo = appCellPhoto(g, g->cursor);
    if ((pressed & HidNpadButton_Y) && photo >= 0)
        appToggleFavorite(app, (uint32_t)photo, now_ns);
    if (pressed & HidNpadButton_Minus)
        appGridSize(app, 0, now_ns);
    if (pressed & HidNpadButton_B)
        appGridBack(app);
    if (pressed & HidNpadButton_A) {
        if (g->grid.count)
            appGridOpen(app, g->cursor, now_ns);
        else if (app->view != VIEW_FAVORITES && !app->scanning)
            appScan(app, true, now_ns);
    }
    if ((pressed & HidNpadButton_X) && !g->grid.count && app->view != VIEW_FAVORITES)
        appOpenPicker(app, OVERLAY_NONE);
}

void appHandleButtons(App *app, uint64_t pressed, uint64_t now_ns)
{
    if (app->overlay != OVERLAY_NONE) {
        appHandleOverlay(app, rightStickAsDpad(pressed), now_ns);
        return;
    }
    if (app->viewer.open) {
        appViewerButtons(app, pressed, now_ns);
        return;
    }
    if (pressed & HidNpadButton_Plus) {
        appOpenMenu(app);
        return;
    }
    if (pressed)
        gridButtons(app, pressed, now_ns);
}

// --- Touch ---

static void tapSetting(App *app, int row, uint64_t now_ns)
{
    bool again = app->settings_cursor == row;
    app->settings_cursor = row;
    if (again || !settingsRowEditable((SettingRow)row))
        appActivateSetting(app, row, now_ns);
}

bool appTap(App *app, int x, int y, uint64_t now_ns)
{
    const HitRegion *hit = uiHitFind(x, y);
    if (!hit)
        return false;
    switch (hit->kind) {
    case HIT_NOTICE: noticeDismiss(&app->notices, (uint64_t)hit->arg, now_ns); break;
    case HIT_TAB: appSetView(app, (ViewTab)hit->arg); break;
    case HIT_CELL: appGridOpen(app, (size_t)hit->arg, now_ns); break;
    case HIT_DATES: appGridDate(app, (float)(y - hit->y) / (float)hit->h); break;
    case HIT_GRID_SIZE: appGridSize(app, 0, now_ns); break;
    case HIT_BACK: appGridBack(app); break;
    case HIT_RETRY: appScan(app, true, now_ns); break;
    case HIT_CHOOSE_FOLDER: appOpenPicker(app, OVERLAY_NONE); break;
    case HIT_MENU_BUTTON: appOpenMenu(app); break;
    case HIT_MENU_ITEM: appMenuTap(app, (MenuItem)hit->arg, now_ns); break;
    case HIT_MENU_BACK: appMenuBack(app); break;
    case HIT_SETTING: tapSetting(app, hit->arg, now_ns); break;
    case HIT_SETTING_STEP:
        app->settings_cursor = hit->arg / 2;
        appChangeSetting(app, hit->arg / 2, hit->arg % 2 ? 1 : -1, now_ns);
        break;
    case HIT_SETTINGS_BACK: appSettingsBack(app); break;
    case HIT_OVERLAY_OUT: appOverlayOut(app); break;
    case HIT_WELCOME: appWelcomeChoose(app, hit->arg, now_ns); break;
    case HIT_PICKER_ROW: appPickerOpen(app, hit->arg); break;
    case HIT_PICKER_USE: appPickerUse(app, now_ns); break;
    case HIT_PICKER_CANCEL: appPickerCancel(app); break;
    case HIT_TRANSFER_STOP: appSendStop(app); break;
    case HIT_SHARE_STOP: appShareClose(app); break;
    case HIT_GRID:
    case HIT_BLOCK: break;  // Only for drags, or against taps.
    default: return appViewerTap(app, hit->kind, hit->arg, x, y, now_ns);
    }
    // No library yet: closing a question comes back to the welcome, as by buttons.
    if (app->overlay == OVERLAY_NONE && !app->config.library[0])
        app->overlay = OVERLAY_WELCOME;
    return true;
}

// A finger came down, let go, or nothing: the grid glides on, or stops.
static void glide(App *app, TouchEvent *e, uint64_t now_ns)
{
    if (e->type == TOUCH_PRESS) {  // A press stops a glide, and isn't a tap on what it stopped over.
        app->swallow_tap = kineticGliding(&app->kinetic);
        kineticStop(&app->kinetic);
    } else if (e->type == TOUCH_TAP && app->swallow_tap) {
        e->type = TOUCH_NONE;
    }
    if (e->type != TOUCH_PRESS && e->type != TOUCH_DRAG && !app->touch.down)
        app->swallow_tap = false;
    if (e->type == TOUCH_DRAG_END && app->kinetic.dragging)
        kineticRelease(&app->kinetic, now_ns);
    int px = kineticStep(&app->kinetic, now_ns);
    if (px && !appGridScroll(app, px))
        kineticStop(&app->kinetic);  // An end.
}

// A finger that stays on a photo changes its star, once.
static void hold(App *app, uint64_t now_ns)
{
    TouchTracker *t = &app->touch;
    if (!t->down || t->dragging || app->held || now_ns - t->start_ns < HOLD_NS || kineticGliding(&app->kinetic))
        return;
    const HitRegion *hit = uiHitFind(t->start_x, t->start_y);
    long photo = hit && hit->kind == HIT_CELL ? appCellPhoto(appGrid(app), (size_t)hit->arg) : -1;
    app->held = true;
    if (photo < 0)
        return;
    app->swallow_tap = true;
    appToggleFavorite(app, (uint32_t)photo, now_ns);
}

static void dragGrid(App *app, const TouchEvent *e, uint64_t now_ns)
{
    const HitRegion *start = uiHitFind(e->start_x, e->start_y);
    if (app->date_drag || (start && start->kind == HIT_DATES)) {
        app->date_drag = true;
        float top = (float)appGridTop(app), height = (float)appGridHeight(app);
        appGridDate(app, ((float)e->y - top) / height);
        return;
    }
    if (!app->kinetic.dragging && !(start && (start->kind == HIT_GRID || start->kind == HIT_CELL)))
        return;
    kineticDrag(&app->kinetic, app->kinetic.dragging ? -e->dy : 0, now_ns);
    appGridScroll(app, -e->dy);
}

// Two fingers: the photo zooms with them, the grid changes size. True while they own the touch.
static bool pinch(App *app, int count, const float *x, const float *y, uint64_t now_ns)
{
    if (count >= 2 && app->overlay == OVERLAY_NONE && !app->viewer.show.running) {
        float distance = hypotf(x[1] - x[0], y[1] - y[0]), mx = (x[0] + x[1]) / 2, my = (y[0] + y[1]) / 2;
        if (!app->pinching) {
            app->pinching = app->touch_held = true;
            app->pinch_distance = distance;
            kineticStop(&app->kinetic);
        } else if (app->viewer.open && app->pinch_distance > 1.0f) {
            appViewerPinch(app, distance / app->pinch_distance, mx, my, mx - app->pinch_x, my - app->pinch_y);
            app->pinch_distance = distance;
        } else if (app->pinch_distance > 1.0f && (distance / app->pinch_distance > GRID_PINCH_OUT ||
                                                  distance / app->pinch_distance < GRID_PINCH_IN)) {
            appGridSize(app, distance > app->pinch_distance ? 1 : -1, now_ns);
            app->pinch_distance = distance;
        }
        app->pinch_x = mx;
        app->pinch_y = my;
        touchReset(&app->touch);
        return true;
    }
    app->pinching = false;
    if (count == 0)
        app->touch_held = false;
    return app->touch_held;
}

void appHandleTouch(App *app, int count, const float *x, const float *y, uint64_t now_ns)
{
    if (pinch(app, count, x, y, now_ns))
        return;
    TouchEvent e = touchUpdate(&app->touch, count > 0, (int)x[0], (int)y[0], now_ns);
    if (e.type == TOUCH_PRESS)
        app->held = app->date_drag = false;
    if (app->overlay != OVERLAY_NONE) {
        kineticStop(&app->kinetic);
        if (e.type == TOUCH_TAP)
            appTap(app, e.x, e.y, now_ns);
        return;
    }
    if (app->viewer.open) {
        appViewerTouch(app, &e, now_ns);
        return;
    }
    glide(app, &e, now_ns);
    hold(app, now_ns);
    if (e.type == TOUCH_TAP)
        appTap(app, e.x, e.y, now_ns);
    else if (e.type == TOUCH_DRAG)
        dragGrid(app, &e, now_ns);
}
