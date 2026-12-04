// + > Copy and share in the preview: its page, by buttons and by taps, the
// viewer's button, the transfer panel and its end, and the copies' folder in
// Settings > Library.
#include <stdio.h>
#include <string.h>

#include "buttons.h"
#include "civil.h"
#include "davnet.h"
#include "preview.h"
#include "settings.h"
#include "stubs.h"

#define NET_SEND_PHOTOS 3

static void scanWithNetwork(App *app)
{
    static const char *const PATHS[NET_SEND_PHOTOS] = {"dav:/Trips/x.jpg", "dav:/Trips/y.jpg",
                                                       "dav:/Trips/Caf\xC3\xA9.jpg"};
    makeIndex(&g_stub_scan);
    for (int i = 0; i < NET_SEND_PHOTOS; i++) {
        Civil c = {2026, 11, 29, 10 + i, 0, 0};
        Photo p = {.path = (char *)PATHS[i], .size = 900000, .mtime = 1700000000, .taken = civilSeconds(&c),
                   .w = 1600, .h = 1200, .orientation = 1, .type = IMG_JPEG, .date_source = DATE_FILE};
        photoIndexAdd(&g_stub_scan, &p);
    }
    photoIndexSort(&g_stub_scan);
    g_stub_scan_ready = g_stub_scan_ok = true;
    appScan(app, false, g_now);
    settle(app);
}

static void clearNotices(App *app)
{
    memset(&app->notices, 0, sizeof(app->notices));
    frames(app, 2);
}

// Ends the stand-in's transfer as if it had copied, left out and failed some.
static void finishTransfer(App *app, size_t copied, size_t skipped, size_t failed)
{
    g_stub_transfer.running = g_stub_transfer.stopping = false;
    g_stub_transfer.copied = copied;
    g_stub_transfer.skipped = skipped;
    g_stub_transfer.failed = failed;
    g_stub_transfer.at = g_stub_transfer.total;
    snprintf(g_stub_transfer.why, sizeof(g_stub_transfer.why), "%s", "The server doesn't let this user write there.");
    g_stub_transfer.serial++;
    frames(app, 2);
}

// The page by buttons: open, change which photos, back.
static void pageByButtons(App *app)
{
    press(app, HidNpadButton_Plus);
    menuTo(app, MENU_SEND);
    press(app, HidNpadButton_A);
    expect(app->overlay == OVERLAY_MENU && app->menu_page == MENU_PAGE_SEND, "the menu opens Copy and share");
    expect(app->send_what == SEND_THIS, "a photo picked: this photo");
    render("send_page", app);
    press(app, HidNpadButton_Right);
    expect(app->send_what == SEND_THESE, "right: those shown");
    render("send_these", app);
    press(app, HidNpadButton_Right);
    expect(app->send_what == SEND_FAVORITES, "right again: the favorites");
    press(app, HidNpadButton_Left);
    press(app, HidNpadButton_Left);
    expect(app->send_what == SEND_THIS, "left goes back");
    for (int row = 1; row < 3; row++) {  // Each row's line under them: seen in the pictures.
        char name[32];
        app->menu_cursor = row;
        frames(app, 1);
        snprintf(name, sizeof(name), "send_row_%d", row);
        render(name, app);
    }
    press(app, HidNpadButton_B);
    expect(app->menu_page == MENU_PAGE_MAIN && app->menu_cursor == menuRow(app, MENU_SEND), "B: back to the menu, on its row");
    press(app, HidNpadButton_Right);
    expect(app->menu_page == MENU_PAGE_SEND, "right opens it too");
    expect(tap(app, HIT_MENU_ITEM, MENU_SEND_WHAT) && app->send_what == SEND_THESE, "a tap changes which photos");
    expect(tap(app, HIT_MENU_BACK, 0) && app->menu_page == MENU_PAGE_MAIN, "its Back pill");
    press(app, HidNpadButton_B);
}

// Sending: started by button, stopped by tap; then by tap, stopped by B; what an end says.
static void sending(App *app)
{
    int starts = g_stub_transfer_starts;
    appOpenSendPage(app);
    app->menu_cursor = 2;
    press(app, HidNpadButton_A);
    expect(g_stub_transfer_starts == starts + 1 && app->overlay == OVERLAY_TRANSFER, "A sends this photo");
    expect(g_stub_transfer.target == TRANSFER_TO_NETWORK && strstr(g_stub_transfer.folder, "PC/Photos/KaiPhotos"),
           "to KaiPhotos in the network folder");
    render("transfer_network", app);
    expect(tap(app, HIT_TRANSFER_STOP, 0) && g_stub_transfer.stopping, "a tap on Stop stops it");
    render("transfer_stopping", app);
    g_stub_transfer.cancelled = true;
    finishTransfer(app, 0, 0, 0);
    g_stub_transfer.cancelled = false;
    expect(app->overlay == OVERLAY_NONE, "once stopped, the panel closes");
    clearNotices(app);

    appOpenSendPage(app);
    app->send_what = SEND_THESE;
    frames(app, 2);
    expect(tap(app, HIT_MENU_ITEM, MENU_SEND_NETWORK) && app->overlay == OVERLAY_TRANSFER, "a tap sends them");
    press(app, HidNpadButton_B);
    expect(g_stub_transfer.stopping, "B stops it");
    finishTransfer(app, 180, 3, 2);
    expect(app->overlay == OVERLAY_NONE && app->notices.count == 2, "its end: what was sent, and what failed");
    render("transfer_sent", app);
    clearNotices(app);
}

// Copying to the card: the card's own photos are only left out; the network folder's are copied.
static void copying(App *app)
{
    int starts = g_stub_transfer_starts;
    appSetView(app, VIEW_PHOTOS);
    GridView *g = appGrid(app);
    for (g->cursor = 0; g->cursor + 1 < g->grid.count; g->cursor++)  // A photo of the card.
        if (!strncmp(app->index.items[appCellPhoto(g, g->cursor)].path, "sdmc:", 5))
            break;
    appOpenSendPage(app);
    app->menu_cursor = 1;
    press(app, HidNpadButton_A);
    expect(g_stub_transfer_starts == starts && app->notices.count == 1, "the card's own photo: already there");
    render("send_already", app);
    clearNotices(app);
    appOpenSendPage(app);
    app->send_what = SEND_THESE;
    app->menu_cursor = 1;
    press(app, HidNpadButton_A);
    expect(g_stub_transfer_starts == starts + 1 && g_stub_transfer.target == TRANSFER_TO_CARD &&
               !strcmp(g_stub_transfer.folder, "sdmc:/photos/KaiPhotos"),
           "those shown: copied to KaiPhotos in the photos' folder");
    render("transfer_card", app);
    finishTransfer(app, NET_SEND_PHOTOS, 180, 0);
    render("transfer_copied", app);
    clearNotices(app);
}

// The viewer's button opens the page, on this photo.
static void fromViewer(App *app)
{
    appSetView(app, VIEW_PHOTOS);
    press(app, HidNpadButton_A);
    expect(app->viewer.open, "a photo opens");
    render("photo_send_button", app);
    expect(tap(app, HIT_PHOTO_SEND, 0) && app->overlay == OVERLAY_MENU && app->menu_page == MENU_PAGE_SEND &&
               app->send_what == SEND_THIS,
           "the viewer's button opens Copy and share, on this photo");
    press(app, HidNpadButton_B);
    expect(app->overlay == OVERLAY_MENU && app->menu_page == MENU_PAGE_MAIN, "B: the menu, as its other pages");
    press(app, HidNpadButton_B);
    expect(app->viewer.open && app->overlay == OVERLAY_NONE, "B again: the photo");
    press(app, HidNpadButton_B);
    expect(!app->viewer.open, "and once more, the grid");
}

// Share on the local network: its page by A and by a tap; B and its Stop pill stop it.
static void sharing(App *app)
{
    appOpenSendPage(app);
    app->send_what = SEND_THESE;
    app->menu_cursor = menuRow(app, MENU_SEND_SHARE);
    press(app, HidNpadButton_A);
    expect(app->overlay == OVERLAY_SHARE && g_stub_share.running, "A shares those shown");
    render("share_page", app);
    press(app, HidNpadButton_B);
    expect(app->overlay == OVERLAY_NONE && !g_stub_share.running, "B stops sharing");
    appOpenSendPage(app);
    frames(app, 2);
    expect(tap(app, HIT_MENU_ITEM, MENU_SEND_SHARE) && app->overlay == OVERLAY_SHARE, "a tap shares them too");
    expect(tap(app, HIT_SHARE_STOP, 0) && app->overlay == OVERLAY_NONE && !g_stub_share.running,
           "its Stop sharing pill stops it");
    appOpenSendPage(app);
    app->menu_cursor = menuRow(app, MENU_SEND_SHARE);
    press(app, HidNpadButton_A);
    app->overlay = OVERLAY_NONE;  // As anything else that closed it.
    frames(app, 1);
    expect(!g_stub_share.running, "its page closed any other way stops it too");
}

// Settings > Library > Copies on the microSD: the picker chooses it, by button and by tap.
static void copiesFolder(App *app)
{
    appOpenSettings(app);
    app->settings_cursor = SETTING_OPEN_LIBRARY;
    press(app, HidNpadButton_A);
    app->settings_cursor = SETTING_COPY_FOLDER;
    render("settings_copy_folder", app);
    press(app, HidNpadButton_A);
    expect(app->overlay == OVERLAY_PICKER && app->picker_copies, "A opens the picker for the copies");
    render("picker_copies", app);
    press(app, HidNpadButton_Y);
    expect(app->overlay == OVERLAY_SETTINGS && app->config.copy_folder[0], "Y uses the folder shown");
    app->config.copy_folder[0] = '\0';
    expect(tap(app, HIT_SETTING, SETTING_COPY_FOLDER) && app->overlay == OVERLAY_PICKER, "a tap opens it too");
    expect(tap(app, HIT_PICKER_CANCEL, 0) && app->overlay == OVERLAY_SETTINGS && !app->config.copy_folder[0],
           "Cancel leaves it as it was");
    press(app, HidNpadButton_Plus);
}

void sendScenes(App *app)
{
    DavAccount a = {0};
    snprintf(a.address, sizeof(a.address), "%s", "smb://PC/Photos/");
    davUseAccount(&a);
    scanWithNetwork(app);
    appSetView(app, VIEW_PHOTOS);
    clearNotices(app);
    pageByButtons(app);
    sending(app);
    copying(app);
    fromViewer(app);
    sharing(app);
    copiesFolder(app);
    davUseAccount(&(DavAccount){0});
    makeIndex(&g_stub_scan);
    g_stub_scan_ready = g_stub_scan_ok = true;
    appScan(app, false, g_now);
    settle(app);
}
