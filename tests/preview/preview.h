// What preview.c shares with the scenes in preview_scenes.c.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "app.h"
#include "ui_hit.h"

extern uint64_t g_now;

void frames(App *app, int count);
void press(App *app, uint64_t buttons);
void settle(App *app);
void render(const char *name, App *app);
bool tap(App *app, HitKind kind, int arg);
void expect(bool ok, const char *what);
void makeIndex(PhotoIndex *index);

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
