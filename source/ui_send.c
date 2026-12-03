// Copying to the microSD or sending to the network folder (app_send.c): how
// far it is, where to, and its Stop. Sharing on the local network
// (app_share.c): the address, its QR code, and its Stop.
#include <stdio.h>
#include <string.h>

#include "lang.h"
#include "transfer.h"
#include "ui.h"
#include "ui_common.h"
#include "ui_hit.h"

#define PANEL_W 760
#define PANEL_H 330
#define PAD 32
#define BAR_H 12

static void drawStop(int right, int y, const char *label, HitKind kind)
{
    int w = uiPillWidth(label);
    uiDrawPill(right - w, y, label, COLOR_ACCENT, COLOR_BG);
    uiHitAdd(right - w - 8, y - 8, w + 16, 46, kind, 0);
}

static void drawBar(int x, int y, int w, size_t at, size_t total)
{
    gfxFillRoundRect(x, y, w, BAR_H, BAR_H / 2, COLOR_SURFACE_HI);
    int done = total ? (int)((double)w * (double)at / (double)total) : 0;
    if (done > BAR_H)
        gfxFillRoundRect(x, y, done, BAR_H, BAR_H / 2, COLOR_ACCENT);
}

void uiDrawTransfer(const App *app)
{
    (void)app;
    TransferStatus s;
    transferStatus(&s);
    bool card = s.target == TRANSFER_TO_CARD;
    int x = (GFX_WIDTH - PANEL_W) / 2, top = (GFX_HEIGHT - PANEL_H) / 2 - 20, y = top + 24, w = PANEL_W - 2 * PAD;
    uiDrawBackdrop(x, top, PANEL_W, PANEL_H, false);
    uiHitAdd(x, top, PANEL_W, PANEL_H, HIT_BLOCK, 0);
    x += PAD;
    fontDraw(FONT_BOLD, 26, x, y, card ? T("Copying to the microSD") : T("Sending to the network folder"), COLOR_TEXT);
    y += 46;
    fontDrawClipped(FONT_BOLD, 18, x, y, w, s.folder, COLOR_ACCENT);
    y += 40;
    drawBar(x, y, w, s.at, s.total);
    y += BAR_H + 16;
    char count[64];
    snprintf(count, sizeof(count), T("%d of %d"), (int)s.at, (int)s.total);
    int count_w = fontDraw(FONT_BOLD, 18, x, y, count, COLOR_TEXT);
    fontDrawClipped(FONT_REGULAR, 18, x + count_w + 16, y, w - count_w - 16, s.name, COLOR_DIM);
    y += 40;
    uiDrawWrapped(FONT_REGULAR, 16, x, y, w, 24, 3,
                  card ? T("Each copy is a new file there. Nothing on the microSD is changed or removed.")
                       : T("Each photo is written as a new file in the folder KaiPhotos at the network folder's top. "
                           "Nothing there is changed or removed."),
                  COLOR_DIM);
    int foot = top + PANEL_H - 56;
    if (s.stopping)
        fontDraw(FONT_REGULAR, 18, x, foot + 8, T("Stopping after this photo..."), COLOR_DIM);
    else
        drawStop(x + w, foot, T("Stop"), HIT_TRANSFER_STOP);
}

#ifdef KAI_SHARE
#include "shareserver.h"

#define QR_SIDE 240

void uiDrawShare(const App *app)
{
    (void)app;
    ShareStatus s;
    shareStatus(&s);
    int w = PANEL_W + 120, h = PANEL_H + 120, x = (GFX_WIDTH - w) / 2, top = (GFX_HEIGHT - h) / 2 - 20;
    uiDrawBackdrop(x, top, w, h, false);
    uiHitAdd(x, top, w, h, HIT_BLOCK, 0);
    int left = x + PAD, y = top + 24, text_w = w - 3 * PAD - QR_SIDE;
    fontDraw(FONT_BOLD, 26, left, y, T("Sharing on the local network"), COLOR_TEXT);
    y += 50;
    uiDrawWrapped(FONT_REGULAR, 18, left, y, text_w, 26, 2,
                  T("On a phone or computer on the same Wi-Fi, scan the code or open this address:"), COLOR_DIM);
    y += 64;
    fontDrawClipped(FONT_BOLD, 24, left, y, text_w, s.address, COLOR_ACCENT);
    y += 50;
    char line[160];
    snprintf(line, sizeof(line), T("Photos shared: %d. Sent so far: %d."), (int)s.count, (int)s.served);
    fontDraw(FONT_REGULAR, 18, left, y, line, COLOR_TEXT);
    y += 40;
    snprintf(line, sizeof(line), T("Port %d is open only while this page is. They can look and download; nothing "
                                   "can be sent to the console."), s.port);
    uiDrawWrapped(FONT_REGULAR, 16, left, y, text_w, 24, 3, line, COLOR_DIM);
    uiDrawQr(s.address, x + w - PAD - QR_SIDE, top + 80, QR_SIDE);
    drawStop(x + w - PAD, top + h - 56, T("Stop sharing"), HIT_SHARE_STOP);
}
#else
void uiDrawShare(const App *app)
{
    (void)app;
}
#endif
