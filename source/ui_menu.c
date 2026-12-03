// The + menu and its pages, the first run's welcome, and the folder picker.
#include <stdio.h>
#include <string.h>

#include "lang.h"
#include "ui.h"
#include "ui_brand.h"
#include "ui_buttons.h"
#include "ui_common.h"
#include "ui_hit.h"

#define MENU_W 640  // As KaiVideo's and KaiPlayer's.
#define PANEL_W 760
#define ROW_H 48
#define PAD 32
#define HELP_PX 16
#define HELP_LINE_H 24
#define HELP_LINES 4

void uiDrawBackdrop(int x, int y, int w, int h, bool out)
{
    gfxBlendRect(0, 0, GFX_WIDTH, GFX_HEIGHT, GFX_RGB(0, 0, 0), 170);
    uiHitReset();  // The view under it takes no taps.
    if (out) {
        uiHitAdd(0, 0, GFX_WIDTH, y, HIT_OVERLAY_OUT, 0);
        uiHitAdd(0, y + h, GFX_WIDTH, GFX_HEIGHT - y - h, HIT_OVERLAY_OUT, 0);
        uiHitAdd(0, y, x, h, HIT_OVERLAY_OUT, 0);
        uiHitAdd(x + w, y, GFX_WIDTH - x - w, h, HIT_OVERLAY_OUT, 0);
    }
    gfxFillRoundRect(x, y, w, h, 16, COLOR_SURFACE);
    gfxFillRect(0, FOOTER_Y, GFX_WIDTH, GFX_HEIGHT - FOOTER_Y, COLOR_BG);  // Its help line reads on anything.
}

void uiDrawRowHighlight(int x, int y, int w, int h)
{
    gfxFillRoundRect(x, y, w, h, 10, COLOR_SURFACE_HI);
    gfxFillRect(x, y + 10, 3, h - 20, COLOR_ACCENT);
}

static const char *menuTitle(const App *app)
{
    switch (app->menu_page) {
    case MENU_PAGE_SHOW: return T("Slideshow");
    case MENU_PAGE_VIEW: return T("View");
    case MENU_PAGE_SEND: return T("Copy and share");
    default: return T("Exit KaiPhotos?");
    }
}

static void drawMenuRow(const App *app, MenuItem item, bool picked, int x, int y)
{
    int w = MENU_W - 32, h = ROW_H - 6, right = x + MENU_W - PAD;
    char value[64];
    if (picked)
        uiDrawRowHighlight(x + 16, y, w, h);
    appMenuValue(app, item, value, sizeof(value));
    int value_w = value[0] ? fontTextWidth(FONT_BOLD, 20, value) : 0;
    fontDrawClipped(picked ? FONT_BOLD : FONT_REGULAR, 21, x + PAD, y + 8, MENU_W - 2 * PAD - value_w - 70,
                    appMenuLabel(item), COLOR_TEXT);
    if (appMenuOpens(item))
        gfxFillTriangleRight(right - 12, y + 13, 10, 16, picked ? COLOR_TEXT : COLOR_DIM);
    if (value[0]) {
        gfxFillTriangleLeft(right - value_w - 46, y + 13, 10, 16, COLOR_DIM);
        fontDraw(FONT_BOLD, 20, right - value_w - 24, y + 9, value, COLOR_ACCENT);
        gfxFillTriangleRight(right - 12, y + 13, 10, 16, COLOR_DIM);
    }
    uiHitAdd(x + 16, y, w, h, HIT_MENU_ITEM, item);
}

// Copy and share: what the row picked does, and where, under the rows.
static void drawSendHelp(const App *app, MenuItem item, int x, int y)
{
    char text[NOTICE_TEXT_MAX];
    appSendHelp(app, item, text, sizeof(text));
    uiDrawWrapped(FONT_REGULAR, HELP_PX, x + PAD, y, MENU_W - 2 * PAD, HELP_LINE_H, HELP_LINES, text, COLOR_DIM);
}

void uiDrawMenu(const App *app)
{
    MenuItem rows[MENU_MAX_ROWS];
    bool send = app->menu_page == MENU_PAGE_SEND;
    int count = appMenuRows(app, rows), h = 76 + count * ROW_H + 20 + (send ? HELP_LINES * HELP_LINE_H + 8 : 0);
    int x = (GFX_WIDTH - MENU_W) / 2, y = (GFX_HEIGHT - h) / 2 - 20;
    uiDrawBackdrop(x, y, MENU_W, h, true);
    if (app->menu_page == MENU_PAGE_MAIN) {
        int title_w = fontDraw(FONT_BOLD, 22, x + PAD, y + 24, "KaiPhotos", COLOR_ACCENT);
        fontDraw(FONT_REGULAR, 15, x + PAD + title_w + 12, y + 31, KAIPHOTOS_VERSION, COLOR_FAINT);
    } else {
        int title_x = x + PAD;
        if (app->menu_page != MENU_PAGE_EXIT) {
            int w = uiDrawBackPill(x + PAD - 4, y + 22);
            uiHitAdd(x + PAD - 12, y + 12, w + 16, 50, HIT_MENU_BACK, 0);
            title_x += w + 12;
        }
        fontDraw(FONT_BOLD, 22, title_x, y + 24, menuTitle(app), COLOR_TEXT);
    }
    for (int i = 0; i < count; i++)
        drawMenuRow(app, rows[i], app->menu_cursor == i, x, y + 76 + i * ROW_H);
    if (send && app->menu_cursor < count)
        drawSendHelp(app, rows[app->menu_cursor], x, y + 76 + count * ROW_H + 8);
}

void uiDrawWelcome(const App *app)
{
    static const char *const CHOICES[2] = {N_("Use sdmc:/photos"), N_("Choose another folder")};
    static const char *const HELP[2] = {
        N_("The folder photos on the microSD: KaiPhotos makes it if it isn't there."),
        N_("A folder of the microSD that has your photos already."),
    };
    int h = 420, x = (GFX_WIDTH - PANEL_W) / 2, y = (GFX_HEIGHT - h) / 2 - 20;
    uiDrawBackdrop(x, y, PANEL_W, h, false);
    uiDrawAppIcon(x + PAD, y + 28);
    fontDraw(FONT_BOLD, 30, x + PAD + 108, y + 36, T("Welcome to KaiPhotos"), COLOR_TEXT);
    fontDraw(FONT_REGULAR, 18, x + PAD + 108, y + 78, T("Your photos, on this console. None of them is sent anywhere."),
             COLOR_DIM);
    uiDrawWrapped(FONT_REGULAR, 18, x + PAD, y + 138, PANEL_W - 2 * PAD, 27, 2,
                  T("Where are your photos? KaiPhotos only reads them: it never changes, moves or deletes one."),
                  COLOR_TEXT);
    for (int i = 0; i < 2; i++) {
        int row_y = y + 210 + i * 90;
        bool picked = app->welcome_cursor == i;
        if (picked)
            uiDrawRowHighlight(x + 16, row_y, PANEL_W - 32, 80);
        fontDraw(FONT_BOLD, 21, x + PAD, row_y + 12, T(CHOICES[i]), picked ? COLOR_ACCENT : COLOR_TEXT);
        fontDrawClipped(FONT_REGULAR, 16, x + PAD, row_y + 44, PANEL_W - 2 * PAD, T(HELP[i]), COLOR_DIM);
        uiHitAdd(x + 16, row_y, PANEL_W - 32, 80, HIT_WELCOME, i);
    }
}

// --- The folder picker ---

static void drawPickerRow(const App *app, int row, int x, int y)
{
    bool picked = app->picker_cursor == row;
    if (picked)
        uiDrawRowHighlight(x + 16, y, PANEL_W - 32, ROW_H - 6);
    if (row < 0) {
        float cx = (float)(x + PAD + 13), cy = (float)y + 21.0f;
        gfxTriangle(cx, cy - 9, cx - 9, cy + 4, cx + 9, cy + 4, COLOR_DIM);
        fontDraw(picked ? FONT_BOLD : FONT_REGULAR, 20, x + PAD + 42, y + 9, T("The folder above"), COLOR_TEXT);
    } else {
        uiDrawFolderIcon(x + PAD, y + 11, 26, 20, COLOR_ACCENT);
        fontDrawClipped(picked ? FONT_BOLD : FONT_REGULAR, 20, x + PAD + 42, y + 9, PANEL_W - 2 * PAD - 50,
                        app->picker_names[row], COLOR_TEXT);
    }
    uiHitAdd(x + 16, y, PANEL_W - 32, ROW_H - 6, HIT_PICKER_ROW, row);
}

static void drawPickerButtons(int x, int y)
{
    const char *use = T("Use this folder"), *cancel = T("Cancel");
    int w = uiPillWidth(use), right = x + PANEL_W - PAD;
    uiDrawPill(right - w, y, use, COLOR_ACCENT, COLOR_BG);
    uiHitAdd(right - w - 8, y - 8, w + 16, 46, HIT_PICKER_USE, 0);
    int cancel_w = uiPillWidth(cancel);
    right -= w + 24 + cancel_w;
    uiDrawPill(right, y, cancel, COLOR_SURFACE_HI, COLOR_TEXT);
    uiHitAdd(right - 8, y - 8, cancel_w + 16, 46, HIT_PICKER_CANCEL, 0);
}

void uiDrawPicker(const App *app)
{
    bool up = strcmp(app->picker_path, "sdmc:/") != 0;
    int start = up ? -1 : 0, total = app->picker_count - start;
    int h = 110 + PICKER_ROWS * ROW_H + 60, x = (GFX_WIDTH - PANEL_W) / 2, y = (GFX_HEIGHT - h) / 2 - 24;
    uiDrawBackdrop(x, y, PANEL_W, h, true);
    fontDraw(FONT_BOLD, 24, x + PAD, y + 18, app->picker_copies ? T("Folder for copies") : T("Photos folder"),
             COLOR_TEXT);
    fontDrawClipped(FONT_BOLD, 18, x + PAD, y + 58, PANEL_W - 2 * PAD, app->picker_path, COLOR_ACCENT);
    int at = app->picker_cursor - start, first = at - PICKER_ROWS / 2;
    if (first > total - PICKER_ROWS)
        first = total - PICKER_ROWS;
    if (first < 0)
        first = 0;
    for (int i = 0; i < PICKER_ROWS && first + i < total; i++)
        drawPickerRow(app, start + first + i, x, y + 96 + i * ROW_H);
    if (!app->picker_count)
        fontDraw(FONT_REGULAR, 18, x + PAD, y + 96 + (up ? ROW_H : 0) + 10, T("No folders in this one."), COLOR_DIM);
    drawPickerButtons(x, y + h - 46);
}
