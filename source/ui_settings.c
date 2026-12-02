// Settings' pages and About.
#include <stdio.h>
#include <string.h>

#include "lang.h"
#include "settings.h"
#include "ui.h"
#include "ui_brand.h"
#include "ui_buttons.h"
#include "ui_common.h"
#include "ui_hit.h"

#define SETTINGS_W 760  // As KaiVideo's.
#define ROW_H 48
#define HEAD_H 76
#define FOOT_H 100  // The row's help, on up to three lines,
#define PROJECT_H 30  // and on the main page the project's line under it.
#define HELP_PX 16
#define HELP_LINE_H 24
#define VALUE_MAX_W 300
#define ABOUT_X 170
#define ABOUT_W (GFX_WIDTH - 2 * ABOUT_X)
#define ABOUT_H 520
#define PAD 32

static void drawRow(const App *app, SettingRow row, int x, int y)
{
    bool picked = app->settings_cursor == (int)row, choice = settingsRowEditable(row);
    SettingsPage page;
    bool opens = settingOpensPage(row, &page);
    int w = SETTINGS_W - 32, h = ROW_H - 6;
    if (picked)
        uiDrawRowHighlight(x + 16, y, w, h);
    uiHitAdd(x + 16, y, w, h, HIT_SETTING, row);
    char value[PHOTO_PATH_MAX];
    appSettingValue(app, row, value, sizeof(value));
    int value_w = fontTextWidth(FONT_BOLD, 20, value);
    if (value_w > VALUE_MAX_W)
        value_w = VALUE_MAX_W;
    int right = x + SETTINGS_W - PAD;
    int value_x = right - value_w - (choice || opens ? 24 : 0);
    fontDrawClipped(picked ? FONT_BOLD : FONT_REGULAR, 21, x + PAD, y + 8, value_x - x - PAD - 50,
                    settingsRowLabel(row), COLOR_TEXT);
    if (value[0])
        fontDrawClipped(FONT_BOLD, 20, value_x, y + 9, value_w, value, choice ? COLOR_ACCENT : COLOR_DIM);
    if (opens) {  // A page: an arrow into it.
        gfxFillTriangleRight(right - 12, y + 13, 10, 16, picked ? COLOR_TEXT : COLOR_DIM);
    } else if (choice) {  // Arrows to step it; a tap on either half of the value steps it that way.
        gfxFillTriangleLeft(value_x - 22, y + 13, 10, 16, COLOR_DIM);
        gfxFillTriangleRight(right - 12, y + 13, 10, 16, COLOR_DIM);
        uiHitAdd(value_x - 40, y, value_w / 2 + 40, h, HIT_SETTING_STEP, row * 2);
        uiHitAdd(value_x + value_w / 2, y, right - value_x - value_w / 2 + 16, h, HIT_SETTING_STEP, row * 2 + 1);
    } else if (picked) {  // A opens it, or does it.
        uiDrawButton(value_x - (value[0] ? 34 : 22), (float)y + 21.0f, "A", COLOR_SURFACE, COLOR_TEXT);
    }
}

void uiDrawSettings(const App *app)
{
    SettingsPage page = (SettingsPage)app->settings_page;
    SettingRow rows[SETTINGS_PAGE_MAX_ROWS];
    int count = settingsPageRows(page, rows);
    bool main_page = page == SETTINGS_PAGE_MAIN;
    int h = HEAD_H + count * ROW_H + FOOT_H + (main_page ? PROJECT_H : 0);
    int x = (GFX_WIDTH - SETTINGS_W) / 2, y = (GFX_HEIGHT - h) / 2 - 20;
    uiDrawBackdrop(x, y, SETTINGS_W, h, true);
    int title_x = x + PAD;
    if (!main_page) {  // A page: back to the main one.
        int w = uiDrawBackPill(x + PAD - 4, y + 18);
        uiHitAdd(x + PAD - 12, y + 8, w + 16, 50, HIT_SETTINGS_BACK, 0);
        title_x += w + 12;
    }
    fontDraw(FONT_BOLD, 24, title_x, y + 20, settingsPageTitle(page), COLOR_TEXT);
    for (int n = 0; n < count; n++)
        drawRow(app, rows[n], x, y + HEAD_H + n * ROW_H);
    int foot_y = y + HEAD_H + count * ROW_H;
    uiDrawWrapped(FONT_REGULAR, HELP_PX, x + PAD, foot_y + 10, SETTINGS_W - 2 * PAD, HELP_LINE_H, 3,
                  settingsRowHelp((SettingRow)app->settings_cursor), COLOR_DIM);
    if (main_page)  // As KaiVideo's and KaiPlayer's.
        fontDrawClipped(FONT_REGULAR, 16, x + PAD, foot_y + FOOT_H - 4, SETTINGS_W - 2 * PAD, T("Open source (MIT)"),
                        COLOR_FAINT);
}

void uiDrawAbout(void)
{
    static const char *const LINES[] = {
        N_("Your photos, on the Switch 2 (kaiHEN homebrew). It only reads them."),
        "",
        N_("Nothing goes out but the update check (GitHub, at most daily) and your network folder's requests."),
        N_("Pictures: libjpeg-turbo (IJG and BSD), libpng, libwebp (BSD), stb."),
        N_("This software is based in part on the work of the Independent JPEG Group."),
        N_("Fonts: Noto Sans (SIL OFL 1.1). Also zlib, curl, libsmb2 (LGPL 2.1), cJSON, NXGallery, libounce and Mesa."),
        "",
        N_("KaiPhotos is open source under the MIT License. Copyright (c) 2026 Mizuiro."),
        N_("Show only photos you have the right to show. No warranty."),
        "",
        N_("An independent project, not affiliated with Nintendo."),
    };
    int top = (GFX_HEIGHT - ABOUT_H) / 2 - 30;
    uiDrawBackdrop(ABOUT_X, top, ABOUT_W, ABOUT_H, true);
    int x = ABOUT_X + PAD, y = top + 20;
    uiDrawAppIcon(x, y);
    fontDraw(FONT_BOLD, 34, x + 108, y + 4, "KaiPhotos", COLOR_TEXT);
    fontDraw(FONT_REGULAR, 20, x + 108, y + 52, KAIPHOTOS_VERSION, COLOR_DIM);
    y += 108;
    for (size_t i = 0; i < sizeof(LINES) / sizeof(LINES[0]); i++) {
        if (LINES[i][0])
            fontDrawClipped(FONT_REGULAR, 18, x, y, ABOUT_W - 2 * PAD, T(LINES[i]), i == 0 ? COLOR_TEXT : COLOR_DIM);
        y += LINES[i][0] ? 34 : 16;
    }
    uiDrawBrandAt(ABOUT_X + ABOUT_W - PAD, top + ABOUT_H - 20);  // Mizuiro's mark, at the bottom right.
}
