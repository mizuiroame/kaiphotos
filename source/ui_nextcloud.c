// The Nextcloud sign-in panel (app_nextcloud.c): the page to open on the
// phone, as a QR code (Project Nayuki's QR Code generator, MIT) and as text.
#include <stdio.h>
#include <string.h>

#include "lang.h"
#include "nclogin.h"
#include "qrcodegen.h"
#include "ui.h"
#include "ui_common.h"
#include "ui_hit.h"

#define PANEL_X 150
#define PANEL_W (GFX_WIDTH - 2 * PANEL_X)
#define PANEL_H 480
#define PAD 32
#define QR_SIZE 300   // The code's side on the screen, its white border included.
#define LINE_H 30
#define QR_BORDER 4   // Modules of white around it, as the standard asks.

static uint8_t g_qr[qrcodegen_BUFFER_LEN_MAX];
static char g_qr_text[NC_URL_MAX];
static bool g_qr_ok;

// Made once for each page.
static bool encode(const char *text)
{
    if (strcmp(text, g_qr_text) != 0) {
        static uint8_t temp[qrcodegen_BUFFER_LEN_MAX];
        snprintf(g_qr_text, sizeof(g_qr_text), "%s", text);
        g_qr_ok = qrcodegen_encodeText(text, temp, g_qr, qrcodegen_Ecc_LOW, qrcodegen_VERSION_MIN,
                                       qrcodegen_VERSION_MAX, qrcodegen_Mask_AUTO, true);
    }
    return g_qr_ok;
}

bool uiDrawQr(const char *text, int x, int y, int size)
{
    if (!encode(text))
        return false;
    int modules = qrcodegen_getSize(g_qr), cells = modules + 2 * QR_BORDER;
    int cell = size / cells, side = cell * cells;
    gfxFillRect(x, y, size, size, GFX_RGB(0xFF, 0xFF, 0xFF));
    int origin_x = x + (size - side) / 2 + QR_BORDER * cell, origin_y = y + (size - side) / 2 + QR_BORDER * cell;
    for (int my = 0; my < modules; my++)
        for (int mx = 0; mx < modules; mx++)
            if (qrcodegen_getModule(g_qr, mx, my))
                gfxFillRect(origin_x + mx * cell, origin_y + my * cell, cell, cell, GFX_RGB(0, 0, 0));
    return true;
}

void uiDrawNextcloud(void)
{
    char login[NC_URL_MAX];
    NcPhase phase = appNextcloudView(login, sizeof(login));
    int top = (GFX_HEIGHT - PANEL_H) / 2 - 30, x = PANEL_X + PAD, y = top + 24;
    uiDrawBackdrop(PANEL_X, top, PANEL_W, PANEL_H, true);
    uiHitAdd(PANEL_X, top, PANEL_W, PANEL_H, HIT_BLOCK, 0);
    fontDraw(FONT_BOLD, 28, x, y, T("Sign in to Nextcloud"), COLOR_TEXT);
    y += 64;
    if (phase != NC_PHASE_WAITING || !uiDrawQr(login, x, y, QR_SIZE)) {
        fontDraw(FONT_REGULAR, 20, x, y, T("Asking the server..."), COLOR_DIM);
        return;
    }
    int text_x = x + QR_SIZE + PAD, text_w = PANEL_X + PANEL_W - PAD - text_x;
    static const char *const STEPS[] = {
        N_("1. Scan the code with your phone, or open the address below in a browser."),
        N_("2. Sign in to Nextcloud and allow KaiPhotos."),
        N_("KaiPhotos waits here, and then reads your files as the network folder. B stops."),
    };
    int ty = y + 8;
    for (size_t i = 0; i < sizeof(STEPS) / sizeof(STEPS[0]); i++)
        ty += uiDrawWrapped(FONT_REGULAR, 20, text_x, ty, text_w, LINE_H, 4, T(STEPS[i]), i < 2 ? COLOR_TEXT : COLOR_DIM) *
                  LINE_H + 18;
    fontDrawClipped(FONT_REGULAR, 15, x, y + QR_SIZE + 24, PANEL_W - 2 * PAD, login, COLOR_DIM);
}
