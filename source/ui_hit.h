// Touch targets. The UI adds a region for each control as it draws it; a
// tap is matched against the regions of the last frame, topmost first, so
// touch areas always match what is on screen.
#pragma once

#include <stdbool.h>

#define HIT_MAX_REGIONS 256

typedef enum {
    HIT_TAB,            // arg: ViewTab.
    HIT_GRID,           // The grid's area, for drags.
    HIT_CELL,           // arg: a cell. A tap opens it; held, its photo's star changes.
    HIT_DATES,          // The dates at the side: a tap or a drag goes there.
    HIT_GRID_SIZE,      // The next size of the grid.
    HIT_BACK,           // Out of an album, or a folder up.
    HIT_RETRY,          // Looks for photos again.
    HIT_CHOOSE_FOLDER,  // Opens the folder picker, from an empty grid.
    HIT_MENU_BUTTON,    // The title: opens the + menu.
    HIT_MENU_ITEM,      // arg: MenuItem.
    HIT_MENU_BACK,      // Back to the menu's first page.
    HIT_SETTING,        // arg: SettingRow. A tap picks a choice, a tap on the picked one steps it; a page opens.
    HIT_SETTING_STEP,   // arg: SettingRow * 2, + 1 for the right half: steps it back or forward.
    HIT_SETTINGS_BACK,  // The Back button on a Settings page: back to the main one.
    HIT_OVERLAY_OUT,    // Outside a panel: closes it.
    HIT_NOTICE,         // A notice bubble: a tap sends it away.
    HIT_WELCOME,        // arg: a choice of the first run's.
    HIT_PICKER_ROW,     // arg: a folder; -1: the one above.
    HIT_PICKER_USE,     // This folder.
    HIT_PICKER_CANCEL,
    HIT_TRANSFER_STOP,  // Stops copying or sending.
    HIT_SHARE_STOP,     // Stops sharing on the local network.
    HIT_PHOTO_SEND,     // The viewer's Copy and share.
    HIT_PHOTO,          // The photo: bars on and off; twice: zoom.
    HIT_PHOTO_PREV,     // The screen's sides.
    HIT_PHOTO_NEXT,
    HIT_PHOTO_BACK,
    HIT_PHOTO_STAR,
    HIT_PHOTO_INFO,
    HIT_PHOTO_TURN,
    HIT_PHOTO_SHOW,
    HIT_SHOW_PAUSE,     // The whole screen, during a slideshow.
    HIT_BLOCK,          // A panel: what's under it takes no taps.
} HitKind;

typedef struct {
    int x, y, w, h;
    HitKind kind;
    int arg;
} HitRegion;

void uiHitReset(void);
void uiHitAdd(int x, int y, int w, int h, HitKind kind, int arg);
// Targets added from now on are cut to between top and bottom (a list's place).
void uiHitClip(int top, int bottom);
// The topmost region at (x, y), or NULL.
const HitRegion *uiHitFind(int x, int y);
// The regions of the last frame, bottom first: for checks.
int uiHitCount(void);
const HitRegion *uiHitAt(int index);
