// KaiPhotos: a photo viewer for Switch 2 homebrew (kaiHEN + libounce). It only
// reads: no photo is ever changed, moved or deleted.
#include <stdio.h>
#include <string.h>

#include <switch.h>

#include "app.h"
#include "approot.h"
#include "background.h"
#include "capsmem.h"
#include "buttons.h"
#include "font.h"
#include "gfx.h"
#include "imgload.h"
#include "input.h"
#include "lang.h"
#include "sysinfo.h"
#include "transfernet.h"
#include "ui.h"

#define SCREEN_W 1280
#define SCREEN_H 720
#define PANEL_W 1920  // In case the touch panel reports its own resolution.
#define STICK_MAX 32767.0f

// KaiPhotos' own files, next to its NRO (approot.h).
static char g_folder[APPROOT_PATH_MAX];

static uint64_t nowNs(void)
{
    return armTicksToNs(armGetSystemTick());
}

static void readTouch(App *app, uint64_t now)
{
    static bool full_hd;  // Seen coordinates beyond 1280x720: scale them down.
    HidTouchScreenState state = {0};
    bool touching = hidGetTouchScreenStates(&state, 1) > 0 && state.count > 0;
    int count = touching ? (int)state.count : 0;
    float x[2] = {0}, y[2] = {0};
    for (int i = 0; i < count && i < 2; i++) {
        x[i] = (float)state.touches[i].x;
        y[i] = (float)state.touches[i].y;
        if (x[i] >= SCREEN_W || y[i] >= SCREEN_H)
            full_hd = true;
    }
    for (int i = 0; i < 2 && full_hd; i++) {
        x[i] = x[i] * SCREEN_W / PANEL_W;
        y[i] = y[i] * SCREEN_W / PANEL_W;
    }
    appHandleTouch(app, count, x, y, now);
}

static void readSticks(App *app, const PadState *pad, uint64_t now, uint64_t before)
{
    HidAnalogStickState left = padGetStickPos(pad, 0), right = padGetStickPos(pad, 1);
    float seconds = before && now > before ? (float)(now - before) / 1e9f : 0.0f;
    if (seconds > 0.1f)
        seconds = 0.1f;
    // The sticks' up is positive; the screen's down is.
    appViewerSticks(app, (float)left.x / STICK_MAX, -(float)left.y / STICK_MAX, -(float)right.y / STICK_MAX, seconds);
}

static void runLoop(App *app)
{
    PadState pad;
    padInitializeDefault(&pad);
    hidInitializeTouchScreen();
    InputRepeat repeat;
    inputRepeatInit(&repeat, BUTTONS_REPEATING);
    bool awake = false;
    uint64_t before = 0;
    while (!app->quit && appletMainLoop()) {
        padUpdate(&pad);
        uint64_t now = nowNs();
        uint64_t pressed = inputRepeatUpdate(&repeat, padGetButtonsDown(&pad), padGetButtons(&pad), now);
        appHandleButtons(app, pressed, now);
        readTouch(app, now);
        readSticks(app, &pad, now, before);
        before = now;
        appUpdate(app, now);
        if (app->keep_awake != awake) {  // A slideshow keeps the screen on, only while it runs.
            awake = app->keep_awake;
            appletSetMediaPlaybackState(awake);
        }
        sysinfoGet(&app->sys, now);
        gfxBegin();
        uiDraw(app, now);
        gfxEnd();
    }
    if (awake)
        appletSetMediaPlaybackState(false);
}

// Shows why KaiPhotos can't start, on libnx's text console, until + is
// pressed, and writes it to error.txt in KaiPhotos' folder.
static void startupError(const char *message)
{
    char path[APPROOT_PATH_MAX + 16];
    snprintf(path, sizeof(path), "%s/error.txt", g_folder);
    FILE *f = fopen(path, "w");
    if (f) {
        fprintf(f, "%s\n", message);
        fclose(f);
    }
    consoleInit(NULL);
    printf("\n  %s\n\n  Press + to exit.\n", message);
    PadState pad;
    padInitializeDefault(&pad);
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus)
            break;
        consoleUpdate(NULL);
    }
    consoleExit(NULL);
}

int main(int argc, char **argv)
{
    appRootFolder(argc > 0 ? argv[0] : NULL, "kaiphotos", g_folder, sizeof(g_folder));
    appRootMakeFolder(g_folder);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    if (!gfxInit()) {
        startupError("KaiPhotos could not start drawing (the GPU or its window).");
        return 1;
    }
    if (!fontInit()) {
        gfxExit();
        startupError("KaiPhotos could not load its fonts.");
        return 1;
    }
    if (!loadInit()) {
        fontExit();
        gfxExit();
        startupError("KaiPhotos could not start its threads.");
        return 1;
    }
    sysinfoInit();
    static App app;
    appInit(&app, g_folder);
    appStartLanguages(&app);  // Before anything is said on screen.
    if (app.config.background[0] &&
        !backgroundLoad(g_folder, app.config.background, app.config.background_blur))
        appNotify(&app, NOTICE_ERROR, T("The background image couldn't be opened."), nowNs());
    appNetworkStart(&app);  // The network folder's account, before the first scan looks in it.
    transferNetUse();       // Photos are sent there only when asked (+ > Copy and share).
    appScan(&app, false, nowNs());
    appStartUpdates(&app, argc > 0 ? argv[0] : NULL);  // The network starts only if a check is due.

    runLoop(&app);

    appStopUpdates();  // Its download cancelled, its thread joined.
    appFree(&app);
    loadExit();
    appNextcloudExit();  // A sign-in under way stops.
    transferNetExit();   // After appFree, which stopped a transfer.
    appNetworkExit();  // After the loaders: none reads the folder any more.
    capsMemClose();  // The album service, if the captures in the console's memory were read.
    sysinfoExit();
    fontExit();
    gfxExit();
    return 0;
}
