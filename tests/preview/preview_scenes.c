// More of the preview's scenes: the update check and the console's captures.
#include <stdio.h>
#include <string.h>

#include "buttons.h"
#include "capsmem.h"
#include "capture.h"
#include "photoscan.h"
#include "civil.h"
#include "preview.h"
#include "settings.h"
#include "stubs.h"

// --- Settings > About: the update check ---

static void setUpdate(const App *app, UpdateState state, UpdatePlace place)
{
    g_stub_update = (UpdateStatus){.state = state, .place = place, .tag = "v0.3.0", .progress = 0.42f,
                                   .serial = app->update_seen};  // Nothing to say: only shown.
}

void updateScenes(App *app)
{
    static const struct {
        UpdateState state;
        UpdatePlace place;
        const char *name;
    } STATES[] = {
        {UPDATE_IDLE, UPDATE_PLACE_LOOSE, "update_idle"},
        {UPDATE_CHECKING, UPDATE_PLACE_LOOSE, "update_checking"},
        {UPDATE_CURRENT, UPDATE_PLACE_LOOSE, "update_current"},
        {UPDATE_FOUND, UPDATE_PLACE_LOOSE, "update_found"},
        {UPDATE_FOUND, UPDATE_PLACE_BREWSTORE, "update_found_brewstore"},
        {UPDATE_FOUND, UPDATE_PLACE_UNKNOWN, "update_found_elsewhere"},
        {UPDATE_DOWNLOADING, UPDATE_PLACE_LOOSE, "update_downloading"},
        {UPDATE_INSTALLED, UPDATE_PLACE_LOOSE, "update_installed"},
        {UPDATE_CHECK_FAILED, UPDATE_PLACE_LOOSE, "update_check_failed"},
        {UPDATE_INSTALL_FAILED, UPDATE_PLACE_LOOSE, "update_install_failed"},
    };
    app->settings_cursor = SETTING_UPDATE_NOW;
    for (size_t i = 0; i < sizeof(STATES) / sizeof(STATES[0]); i++) {
        setUpdate(app, STATES[i].state, STATES[i].place);
        render(STATES[i].name, app);
    }

    setUpdate(app, UPDATE_IDLE, UPDATE_PLACE_LOOSE);
    press(app, HidNpadButton_A);
    expect(g_stub_update.state == UPDATE_CHECKING, "A on Look for an update looks");
    setUpdate(app, UPDATE_IDLE, UPDATE_PLACE_LOOSE);
    expect(tap(app, HIT_SETTING, SETTING_UPDATE_NOW) && g_stub_update.state == UPDATE_CHECKING,
           "a tap on Look for an update looks");

    // What a look finds is said, and kept.
    setUpdate(app, UPDATE_FOUND, UPDATE_PLACE_LOOSE);
    g_stub_update.serial++;
    frames(app, 2);
    expect(strcmp(app->config.update_tag, "v0.3.0") == 0 && app->config.update_checked > 0,
           "a new version found is kept");
    render("update_said", app);
    press(app, HidNpadButton_A);
    expect(g_stub_update.state == UPDATE_DOWNLOADING, "A installs what was found");

    app->settings_cursor = SETTING_UPDATE_AUTO;
    press(app, HidNpadButton_Right);
    expect(!app->config.update_check, "right turns the daily check off");
    press(app, HidNpadButton_Left);
    expect(app->config.update_check, "left turns it on again");
    expect(tap(app, HIT_SETTING, SETTING_UPDATE_AUTO) && !app->config.update_check, "a tap turns it off");
    press(app, HidNpadButton_A);
    expect(app->config.update_check, "A turns it on again");

    setUpdate(app, UPDATE_IDLE, UPDATE_PLACE_LOOSE);
    app->config.update_tag[0] = '\0';
    app->config.update_checked = 0;
    app->update_manual = false;
}

// --- The console's captures ---

#define CAPTURES 9

static void addCaptures(PhotoIndex *index)
{
    for (int i = 0; i < CAPTURES; i++) {
        int day = 27 - i / 3, minute = i * 6;
        char path[160];
        snprintf(path, sizeof(path),
                 "sdmc:/Nintendo/Album/2026/11/%02d/202611%02d21%02d0700-4CE9651EE88A979D41F24CE8D6EA1C23.jpg", day, day,
                 minute);
        Civil c = {2026, 11, day, 21, minute, 7};
        Photo p = {.path = path, .size = 410000 + i * 977, .mtime = civilSeconds(&c), .taken = civilSeconds(&c),
                   .w = 1920, .h = 1080, .orientation = 1, .type = IMG_JPEG, .date_source = DATE_NAME};
        photoIndexAdd(index, &p);
    }
    photoIndexSort(index);
}

// The scan finds what's made here (with the captures, or without).
static void scanAgain(App *app, bool captures)
{
    makeIndex(&g_stub_scan);
    if (captures)
        addCaptures(&g_stub_scan);
    g_stub_scan_ready = g_stub_scan_ok = true;
    appScan(app, false, g_now);
    settle(app);
}

// Settings > Library > Console captures, moved by one, and Settings closed.
static void nextCaptures(App *app)
{
    appOpenSettings(app);
    app->settings_cursor = SETTING_OPEN_LIBRARY;
    press(app, HidNpadButton_A);
    app->settings_cursor = SETTING_CAPTURES;
    press(app, HidNpadButton_Right);
    press(app, HidNpadButton_Plus);
}

static void captureAlbum(App *app)
{
    appSetView(app, VIEW_ALBUMS);
    GridView *g = appGrid(app);
    expect(g->albums.count > 1 && captureIsRoot(g->albums.items[0].path) && g->albums.items[0].count == CAPTURES,
           "the captures are an album, first");
    g->cursor = 0;
    render("albums_captures", app);
    press(app, HidNpadButton_A);
    expect(app->album_open && appGrid(app)->list.count == CAPTURES, "A opens the captures' album");
    render("album_captures", app);
    expect(tap(app, HIT_BACK, 0) && !app->album_open, "its Back closes it");
}

void captureScenes(App *app)
{
    size_t before = app->index.count;
    appSetView(app, VIEW_PHOTOS);
    size_t photos = appGrid(app)->list.count;
    scanAgain(app, true);
    expect(app->index.count == before + CAPTURES, "the captures are found");
    expect(appGrid(app)->list.count == photos + CAPTURES, "Photos has the captures");
    captureAlbum(app);

    appOpenSettings(app);
    app->settings_cursor = SETTING_OPEN_LIBRARY;
    press(app, HidNpadButton_A);
    app->settings_cursor = SETTING_CAPTURES;
    render("settings_captures", app);
    press(app, HidNpadButton_Plus);

    nextCaptures(app);
    expect(app->config.captures == CAPTURES_ALBUM, "right: the album only");
    appSetView(app, VIEW_PHOTOS);
    expect(appGrid(app)->list.count == photos, "Photos is without them");
    appSetView(app, VIEW_ALBUMS);
    expect(captureIsRoot(appGrid(app)->albums.items[0].path), "the album stays");

    nextCaptures(app);
    expect(app->config.captures == CAPTURES_OFF, "right again: off");
    expect(!captureIsRoot(appGrid(app)->albums.items[0].path), "the album goes");

    int calls = g_stub_calls;
    nextCaptures(app);
    expect(app->config.captures == CAPTURES_EVERYWHERE && g_stub_calls > calls, "on again: looked for");
    scanAgain(app, false);
    expect(app->index.count == before, "the library as it was");
    appSetView(app, VIEW_PHOTOS);
}

// --- The captures in the console's memory ---

#define MEMORY 3

// Ids as the album service lists them: December 2026, in the console's memory.
static void addMemory(PhotoIndex *index)
{
    for (int i = 0; i < MEMORY; i++) {
        CapsMemEntry e = {.size = 520000 + i * 311};
        e.id[0] = 0x34, e.id[7] = 0x01;
        e.id[8] = 2026 & 0xFF, e.id[9] = 2026 >> 8, e.id[10] = 12, e.id[11] = 1, e.id[12] = 20, e.id[13] = 10 + i;
        char path[PHOTO_PATH_MAX];
        capsMemPath(&e, path, sizeof(path));
        Civil c = {2026, 12, 1, 20, 10 + i, 0};
        Photo p = {.path = path, .size = (int64_t)e.size, .taken = civilSeconds(&c), .w = 1920, .h = 1080,
                   .orientation = 1, .type = IMG_JPEG, .date_source = DATE_NAME};
        photoIndexAdd(index, &p);
    }
    photoIndexSort(index);
}

// Settings > Library, on the memory's row.
static void memoryRow(App *app)
{
    appOpenSettings(app);
    app->settings_cursor = SETTING_OPEN_LIBRARY;
    press(app, HidNpadButton_A);
    app->settings_cursor = SETTING_CAPTURES_MEMORY;
}

static void memoryViewer(App *app)
{
    appSetView(app, VIEW_ALBUMS);
    appGrid(app)->cursor = 0;
    press(app, HidNpadButton_A);
    expect(app->album_open && appGrid(app)->list.count == CAPTURES + MEMORY, "the memory's join the Captures album");
    appGrid(app)->cursor = 0;
    press(app, HidNpadButton_A);
    long photo = appViewerPhoto(app);
    expect(photo >= 0 && capsMemIsPath(app->index.items[photo].path), "the newest is one in the memory");
    press(app, HidNpadButton_X);
    render("photo_info_memory", app);
    press(app, HidNpadButton_B);
    press(app, HidNpadButton_B);
    expect(tap(app, HIT_BACK, 0) && !app->album_open, "back out of the album");
}

void memoryScenes(App *app)
{
    expect(!app->config.captures_memory, "off at first");
    memoryRow(app);
    render("settings_captures_memory", app);
    int calls = g_stub_calls;
    press(app, HidNpadButton_Right);
    expect(app->config.captures_memory && g_stub_calls > calls, "right turns it on, and looks");
    expect(tap(app, HIT_SETTING, SETTING_CAPTURES_MEMORY) && !app->config.captures_memory, "a tap turns it off");
    press(app, HidNpadButton_A);
    expect(app->config.captures_memory, "A turns it on again");
    press(app, HidNpadButton_Plus);

    makeIndex(&g_stub_scan);
    addCaptures(&g_stub_scan);
    addMemory(&g_stub_scan);
    g_stub_scan_ready = g_stub_scan_ok = true;
    appScan(app, false, g_now);
    settle(app);
    memoryViewer(app);

    g_stub_memory = (ScanMemory){.status = CAPS_MEM_OPEN_FAILED, .result = 0x2CE};
    scanAgain(app, true);
    render("notice_memory_failed", app);
    g_stub_memory = (ScanMemory){0};

    memoryRow(app);
    press(app, HidNpadButton_Left);
    expect(!app->config.captures_memory, "left turns it off");
    press(app, HidNpadButton_Plus);
    scanAgain(app, false);
    appSetView(app, VIEW_PHOTOS);
}
