#include "ui.h"

#include <stdio.h>

#include "background.h"
#include "lang.h"
#include "theme.h"
#include "ui_buttons.h"
#include "ui_common.h"
#include "ui_hit.h"
#include "ui_notice.h"
#include "util.h"

#define TAB_GAP 28
#define TAB_TEXT_MIDDLE 28.0f
#define HINT_GAP 9
#define BATTERY_LOW 15
#define COLOR_CHARGING GFX_RGB(0x5B, 0xD6, 0x7A)

static const char *const VIEW_NAMES[VIEW_COUNT] = {N_("Photos"), N_("Albums"), N_("Favorites"), N_("Folders")};

// --- Header ---

static void drawTabs(const App *app)
{
    int widths[VIEW_COUNT], total = 0;
    for (int i = 0; i < VIEW_COUNT; i++) {
        widths[i] = fontTextWidth((int)app->view == i ? FONT_BOLD : FONT_REGULAR, 20, T(VIEW_NAMES[i]));
        total += widths[i] + (i > 0 ? TAB_GAP : 0);
    }
    int x = (GFX_WIDTH - total) / 2;
    uiDrawButton(x - HINT_GAP - uiButtonWidth("ZL"), TAB_TEXT_MIDDLE, "ZL", COLOR_SURFACE_HI, COLOR_DIM);
    for (int i = 0; i < VIEW_COUNT; i++) {
        bool active = (int)app->view == i;
        fontDraw(active ? FONT_BOLD : FONT_REGULAR, 20, x, 18, T(VIEW_NAMES[i]), active ? COLOR_TEXT : COLOR_DIM);
        uiHitAdd(x - TAB_GAP / 2, 4, widths[i] + TAB_GAP, HEADER_H - 8, HIT_TAB, i);
        if (active)
            gfxFillRoundRect(x, 48, widths[i], 3, 1, COLOR_ACCENT);
        x += widths[i] + TAB_GAP;
    }
    uiDrawButton(x - TAB_GAP + HINT_GAP, TAB_TEXT_MIDDLE, "ZR", COLOR_SURFACE_HI, COLOR_DIM);
}

static void drawBattery(int x, int y, int percent, bool charging)
{
    Color fill = charging ? COLOR_CHARGING : percent <= BATTERY_LOW ? COLOR_ERROR : COLOR_TEXT;
    gfxFillRoundRect(x, y, 30, 16, 4, COLOR_DIM);
    gfxFillRoundRect(x + 2, y + 2, 26, 12, 3, COLOR_BG);
    gfxFillRoundRect(x + 31, y + 5, 3, 6, 1, COLOR_DIM);
    int inner = 22 * (percent < 0 ? 0 : percent > 100 ? 100 : percent) / 100;
    if (inner > 0)
        gfxFillRoundRect(x + 4, y + 4, inner, 8, 2, fill);
    if (charging) {  // A lightning bolt over the battery.
        float cx = (float)x + 15.0f, cy = (float)y + 8.0f;
        // Two halves that overlap in the middle, so no seam shows between them.
        gfxTriangle(cx + 2.0f, cy - 8.0f, cx - 5.0f, cy + 1.5f, cx + 1.5f, cy + 1.5f, COLOR_BG);
        gfxTriangle(cx - 2.0f, cy + 8.0f, cx + 5.0f, cy - 1.5f, cx - 1.5f, cy - 1.5f, COLOR_BG);
        gfxTriangle(cx + 1.5f, cy - 6.0f, cx - 3.5f, cy + 1.0f, cx + 1.0f, cy + 1.0f, COLOR_TEXT);
        gfxTriangle(cx - 1.5f, cy + 6.0f, cx + 3.5f, cy - 1.0f, cx - 1.0f, cy - 1.0f, COLOR_TEXT);
    }
}

void uiDrawStatus(const App *app)
{
    const SysInfo *sys = &app->sys;
    int x = GFX_WIDTH - MARGIN;
    if (sys->has_battery) {
        char percent[8];
        snprintf(percent, sizeof(percent), "%d%%", sys->battery_percent);
        x -= 34;
        drawBattery(x, 20, sys->battery_percent, sys->charging);
        x -= fontTextWidth(FONT_REGULAR, 17, percent) + 8;
        fontDraw(FONT_REGULAR, 17, x, 19, percent, sys->charging ? COLOR_CHARGING : COLOR_DIM);
        x -= 20;
    }
    if (sys->has_time) {
        char clock[16];
        utilFormatClock(clock, sizeof(clock), sys->hour, sys->minute, app->config.clock_24h);
        x -= fontTextWidth(FONT_BOLD, 18, clock);
        fontDraw(FONT_BOLD, 18, x, 18, clock, COLOR_TEXT);
    }
}

// Three bars before the name: the touch way into the + menu.
static void drawHeader(const App *app)
{
    for (int i = 0; i < 3; i++)
        gfxFillRoundRect(MARGIN, 22 + i * 7, 22, 3, 1, COLOR_ACCENT);
    int title_w = fontDraw(FONT_BOLD, 26, MARGIN + 36, 16, "KaiPhotos", COLOR_ACCENT);
    uiHitAdd(0, 0, MARGIN + 36 + title_w + 12, HEADER_H, HIT_MENU_BUTTON, 0);
    drawTabs(app);
    uiDrawStatus(app);
}

// --- Footer ---

static const char *overlayHelp(const App *app)
{
    switch (app->overlay) {
    case OVERLAY_WELCOME: return T("[^v] choose  [A] select  [+] exit");
    case OVERLAY_EXIT: return T("[^v] choose  [A] select  [B] back  [+] exit");
    case OVERLAY_MENU:
        return app->menu_page == MENU_PAGE_VIEW || app->menu_page == MENU_PAGE_SEND ||
                       app->menu_page == MENU_PAGE_SOURCES
                   ? T("[^v] choose  [<>] change  [A] select  [B] back  [+] exit")
                   : T("[^v] choose  [A] select  [B] back  [+] exit");
    case OVERLAY_PICKER: return T("[A] open the folder  [B] folder above  [Y] use this folder  [-] cancel");
    case OVERLAY_ABOUT: return T("[B] back");
    case OVERLAY_NEXTCLOUD:
    case OVERLAY_TRANSFER:
    case OVERLAY_SHARE: return T("[B] stop");
    default: return T("[^v] choose  [<>] change  [A] select  [B] back  [+] close");
    }
}

static const char *gridHelp(App *app)
{
    const GridView *g = appGrid(app);
    if (!g->grid.count)
        return app->view == VIEW_FAVORITES ? T("[ZL][ZR] tab  [+] menu")
               : app->scanning             ? T("[ZL][ZR] tab  [X] choose a folder  [+] menu")
                                           : T("[A] look again  [X] choose a folder  [ZL][ZR] tab  [+] menu");
    if (app->view == VIEW_PHOTOS && app->config.order != ORDER_NAME)
        return T("[A] open  [Y] favorite  [L][R] month  [-] size  [ZL][ZR] tab  [+] menu");
    if (app->view == VIEW_ALBUMS && !app->album_open)
        return T("[A] open  [-] size  [L][R] tab  [+] menu");
    if (app->view == VIEW_FOLDERS || app->view == VIEW_ALBUMS)
        return T("[A] open  [Y] favorite  [B] back  [-] size  [L][R] tab  [+] menu");
    return T("[A] open  [Y] favorite  [-] size  [L][R] tab  [+] menu");
}

static void drawOverlay(const App *app)
{
    switch (app->overlay) {
    case OVERLAY_WELCOME: uiDrawWelcome(app); break;
    case OVERLAY_MENU:
    case OVERLAY_EXIT: uiDrawMenu(app); break;
    case OVERLAY_SETTINGS: uiDrawSettings(app); break;
    case OVERLAY_ABOUT: uiDrawAbout(); break;
    case OVERLAY_NEXTCLOUD: uiDrawNextcloud(); break;
    case OVERLAY_PICKER: uiDrawPicker(app); break;
    case OVERLAY_TRANSFER: uiDrawTransfer(app); break;
    case OVERLAY_SHARE: uiDrawShare(app); break;
    default: break;
    }
}

const char *uiPhotoErrorText(ImgError error, ImgType type)
{
    switch (error) {
    case IMG_ERR_READ: return T("This photo can't be read from the card.");
    case IMG_ERR_TOO_BIG: return T("This photo is too big to show.");
    case IMG_ERR_MEMORY: return T("There isn't enough memory to show this photo.");
    case IMG_ERR_CANCELLED: return T("This photo takes too long to show.");
    case IMG_ERR_FORMAT:
        return type == IMG_HEIC   ? T("HEIC photos can't be shown yet.")
               : type == IMG_AVIF ? T("AVIF photos can't be shown yet.")
                                  : T("This kind of picture can't be shown.");
    default: return T("This photo is damaged.");
    }
}

void uiDraw(App *app, uint64_t now_ns)
{
    g_accent = themeAccentColor(app->config.accent);
    uiHitReset();
    uiButtonsSeenReset();
    uiHitClip(-100000, 100000);
    if (app->viewer.open) {
        uiDrawPhoto(app, now_ns);
    } else {
        const uint32_t *background = backgroundPixels();
        if (background)
            gfxCopyFrame(background);
        else
            gfxClear(COLOR_BG);
        uiDrawGrid(app, now_ns);
        drawHeader(app);
    }
    if (app->overlay != OVERLAY_NONE)
        drawOverlay(app);
    if (app->overlay != OVERLAY_NONE)
        uiDrawHelp(MARGIN, FOOTER_Y + 28.0f, GFX_WIDTH - 2 * MARGIN, overlayHelp(app));
    else if (!app->viewer.open)
        uiDrawHelp(MARGIN, FOOTER_Y + 28.0f, GFX_WIDTH - 2 * MARGIN, gridHelp(app));
    if (!app->viewer.show.running)
        uiDrawNotices(app->notice_views, app->notice_count);  // Last: over everything, and its tap first.
}
