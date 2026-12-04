// What preview.c shares with the scenes in preview_scenes.c.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "app.h"
#include "ui_hit.h"

extern uint64_t g_now;

// What a tap or a button could change, to tell whether it did anything, and what.
typedef struct {
    int view, overlay, menu_page, menu_cursor, settings_page, settings_cursor, welcome, picker_cursor, scroll, cursor;
    int turn, show, info, bars, tap_waiting, quit, calls, folders, album, scanning, send, stopping, copies;
    size_t at, favorites;
    uint64_t notices;
    Config config;
    char picker[PHOTO_PATH_MAX], folder[PHOTO_PATH_MAX];
    bool open;
} Snapshot;

// preview_paths.c
Snapshot snapshot(App *app);
// The target r (tapped at x, y) has a button path that does the same, and its badge shows. The problems found.
int checkButtonPath(const char *scene, App *app, const HitRegion *r, int x, int y);

void frames(App *app, int count);
void press(App *app, uint64_t buttons);
void settle(App *app);
void render(const char *name, App *app);
bool tap(App *app, HitKind kind, int arg);
void expect(bool ok, const char *what);
void makeIndex(PhotoIndex *index);
// The menu page's row of item (-1: none), and the cursor put on it.
int menuRow(App *app, MenuItem item);
void menuTo(App *app, MenuItem item);

// preview_menus.c
// The + menu's groups: Favorites and Sources, by buttons and taps, and the
// pictures of every menu page and Settings page for docs/menus.md.
void menuGroupScenes(App *app);

// preview_scenes.c
// Settings > About's update row in each state, and its buttons. Settings is
// open on About's page, and stays so.
void updateScenes(App *app);
// The console's captures: their album, and Settings > Library's choice.
void captureScenes(App *app);
// Those in the console's memory: Settings > Library's row, their album and details, and a failed read.
void memoryScenes(App *app);

// preview_network.c
// The network folder: Settings > Network folder's rows, its photos' album and details, a scan that failed.
void networkScenes(App *app);

// preview_send.c
// + > Copy and share: its page by buttons and taps, the viewer's button, the
// transfer panel and what an end says, and Settings > Library's copies' folder.
void sendScenes(App *app);
