// Drawing the screen from the app state. Every control adds its touch target
// (ui_hit.h) as it is drawn.
#pragma once

#include <stdint.h>

#include "app.h"

void uiDraw(App *app, uint64_t now_ns);

// ui_grid.c: the grid that shows, or what there is to say without photos.
void uiDrawGrid(App *app, uint64_t now_ns);
// ui_photo.c: the viewer.
void uiDrawPhoto(App *app, uint64_t now_ns);
// ui_info.c: the photo's details, at the right.
void uiDrawInfo(const App *app, const Photo *photo, const Shot *shot);
// ui_menu.c: the + menu, the welcome and the folder picker.
void uiDrawMenu(const App *app);
void uiDrawWelcome(const App *app);
void uiDrawPicker(const App *app);
// ui_settings.c: Settings and About.
void uiDrawSettings(const App *app);
void uiDrawAbout(void);
// ui_nextcloud.c
void uiDrawNextcloud(void);
// A QR code of text, side pixels wide with its white border, at (x, y). False if it can't be made.
bool uiDrawQr(const char *text, int x, int y, int side);
// ui_send.c: copying or sending (app_send.c), and sharing on the local network (app_share.c).
void uiDrawTransfer(const App *app);
void uiDrawShare(const App *app);
// A panel over the view, which takes no taps; one beside the panel closes it, if out.
void uiDrawBackdrop(int x, int y, int w, int h, bool out);
// The picked row of a panel.
void uiDrawRowHighlight(int x, int y, int w, int h);
// The clock and the battery, from the right edge.
void uiDrawStatus(const App *app);
// Why a photo doesn't show.
const char *uiPhotoErrorText(ImgError error, ImgType type);
