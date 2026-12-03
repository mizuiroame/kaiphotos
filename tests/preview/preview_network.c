// The network folder (dav.h): Settings > Network folder's rows by button and
// by touch, its photos in Albums and their details, and a scan that couldn't
// read it.
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "buttons.h"
#include "civil.h"
#include "davnet.h"
#include "preview.h"
#include "settings.h"
#include "stubs.h"

#define NET_PHOTOS 5

static void typeNext(const char *a, const char *b)
{
    g_stub_typed[0] = a;
    g_stub_typed[1] = b;
    g_stub_typed_count = b ? 2 : 1;
}

// Notices sent away by tapping them, so none hides a row the next tap needs.
static void clearNotices(App *app)
{
    for (int i = 0; i < 8 && tap(app, HIT_NOTICE, 0); i++)
        ;
    settle(app);  // A tap right after one somewhere else isn't taken as a new one.
}

static void openNetworkPage(App *app)
{
    clearNotices(app);
    appOpenSettings(app);
    app->settings_cursor = SETTING_OPEN_NETWORK;
    render("settings_main_network", app);
    expect(tap(app, HIT_SETTING, SETTING_OPEN_NETWORK) && app->settings_page == SETTINGS_PAGE_NETWORK,
           "a tap opens the network folder's page");
}

static void typeAddressAndAccount(App *app)
{
    DavAccount a;
    render("settings_network_empty", app);
    app->settings_cursor = SETTING_NET_ACCOUNT;
    press(app, HidNpadButton_A);
    davGetAccount(&a);
    expect(!a.user[0], "no account before an address");
    settle(app);

    typeNext("\\\\PC\\Photos", NULL);
    int calls = g_stub_calls;
    app->settings_cursor = SETTING_NET_ADDRESS;
    press(app, HidNpadButton_A);
    davGetAccount(&a);
    expect(!strcmp(a.address, "smb://PC/Photos/") && g_stub_calls > calls, "A types the address, and looks");
    settle(app);

    typeNext("kai", "secret");
    clearNotices(app);
    app->settings_cursor = SETTING_NET_ACCOUNT;
    expect(tap(app, HIT_SETTING, SETTING_NET_ACCOUNT), "a tap on the picked row types the account");
    davGetAccount(&a);
    expect(!strcmp(a.user, "kai") && !strncmp(a.password, DAV_NT_HASH_PREFIX, strlen(DAV_NT_HASH_PREFIX)),
           "a share's password is kept as its hash");
    settle(app);
    typeNext("ftp://nas", NULL);
    app->settings_cursor = SETTING_NET_ADDRESS;
    press(app, HidNpadButton_A);
    davGetAccount(&a);
    expect(!strcmp(a.address, "smb://PC/Photos/"), "an FTP address isn't taken");
    settle(app);
}

static void toggleAndTest(App *app)
{
    DavAccount a;
    app->settings_cursor = SETTING_NET_UNSIGNED;
    press(app, HidNpadButton_Right);
    davGetAccount(&a);
    expect(a.allow_unsigned, "right lets an unsigned server in");
    settle(app);
    expect(tap(app, HIT_SETTING, SETTING_NET_UNSIGNED), "a tap on the picked row steps it");
    davGetAccount(&a);
    expect(!a.allow_unsigned, "and a tap signs again");
    settle(app);
    app->settings_cursor = SETTING_NET_TEST;
    press(app, HidNpadButton_A);
    frames(app, 30);
    render("settings_network", app);
    expect(tap(app, HIT_SETTING, SETTING_NET_TEST) && tap(app, HIT_SETTING, SETTING_NET_TEST), "two taps test it");
    frames(app, 30);
    settle(app);
}

// Frames, with real time passing for the sign-in's thread, until done says so (5 s at most).
static bool waitFor(App *app, bool (*done)(const App *app))
{
    for (int i = 0; i < 500; i++) {
        frames(app, 1);
        if (done(app))
            return true;
        struct timespec t = {0, 10000000L};
        nanosleep(&t, NULL);
    }
    return false;
}

static bool waiting(const App *app)
{
    char login[NC_URL_MAX];
    return app->overlay == OVERLAY_NEXTCLOUD && appNextcloudView(login, sizeof(login)) == NC_PHASE_WAITING;
}

static bool closed(const App *app)
{
    return app->overlay != OVERLAY_NEXTCLOUD;
}

static void nextcloud(App *app)
{
    settle(app);
    clearNotices(app);
    g_stub_nc_poll = NC_WAITING;
    typeNext("cloud.example.com", NULL);
    app->settings_cursor = SETTING_NET_NEXTCLOUD;
    press(app, HidNpadButton_A);
    expect(waitFor(app, waiting), "A types the server and shows its code");
    render("nextcloud_waiting", app);
    press(app, HidNpadButton_B);
    expect(app->overlay == OVERLAY_SETTINGS, "B stops it");

    typeNext("cloud.example.com", NULL);
    expect(tap(app, HIT_SETTING, SETTING_NET_NEXTCLOUD) && waitFor(app, waiting), "a tap on the picked row starts it");
    expect(tap(app, HIT_OVERLAY_OUT, 0) && app->overlay == OVERLAY_SETTINGS, "a tap beside the panel stops it");

    g_stub_nc_poll = NC_DONE;
    typeNext("cloud.example.com", NULL);
    press(app, HidNpadButton_A);
    expect(waitFor(app, closed), "once allowed, the panel closes");
    DavAccount a;
    davGetAccount(&a);
    expect(!strcmp(a.user, "kai") && strstr(a.address, "/remote.php/dav/files/kai/"), "its files are the folder");
    press(app, HidNpadButton_Plus);  // Over the grid: a long notice would hide rows of Settings.
    render("notice_nextcloud_done", app);
    settle(app);
    g_stub_nc_poll = NC_WAITING;
    openNetworkPage(app);
}

static void addNetPhotos(PhotoIndex *index)
{
    static const char *const PATHS[NET_PHOTOS] = {"dav:/top.jpg", "dav:/Trips/a.jpg", "dav:/Trips/b.jpg",
                                                  "dav:/Trips/Snow day/c.jpg", "dav:/Trips/Snow day/d.jpg"};
    for (int i = 0; i < NET_PHOTOS; i++) {
        Civil c = {2026, 11, 20 + i, 10, 0, 0};
        Photo p = {.path = (char *)PATHS[i], .size = 900000, .mtime = 1700000000, .taken = civilSeconds(&c),
                   .w = 1600, .h = 1200, .orientation = 1, .type = IMG_JPEG, .date_source = DATE_FILE};
        photoIndexAdd(index, &p);
    }
    photoIndexSort(index);
}

static void netAlbums(App *app)
{
    makeIndex(&g_stub_scan);
    addNetPhotos(&g_stub_scan);
    g_stub_scan_ready = g_stub_scan_ok = true;
    appScan(app, false, g_now);
    settle(app);
    appSetView(app, VIEW_ALBUMS);
    GridView *g = appGrid(app);
    size_t top = g->albums.count;
    for (size_t i = 0; i < g->albums.count; i++)
        if (!strcmp(g->albums.items[i].path, "dav:"))
            top = i;
    expect(top < g->albums.count, "the network folder's top is an album");
    g->cursor = top < g->albums.count ? top : 0;
    render("albums_network", app);
    press(app, HidNpadButton_A);
    expect(app->album_open && appGrid(app)->list.count == 1, "it holds the photo at its top");
    appGrid(app)->cursor = 0;
    press(app, HidNpadButton_A);
    press(app, HidNpadButton_X);
    render("photo_info_network", app);
    press(app, HidNpadButton_B);
    press(app, HidNpadButton_B);
    expect(tap(app, HIT_BACK, 0) && !app->album_open, "back out of it");
}

static void failedScan(App *app)
{
    g_stub_network = (ScanNetwork){.asked = true, .kept = NET_PHOTOS};
    snprintf(g_stub_network.why, sizeof(g_stub_network.why), "%s",
             "Nothing answered at that address. Is the computer on, and is the folder shared?");
    makeIndex(&g_stub_scan);
    addNetPhotos(&g_stub_scan);
    g_stub_scan_ready = g_stub_scan_ok = true;
    appScan(app, true, g_now);
    settle(app);
    render("notice_network_failed", app);
    g_stub_network = (ScanNetwork){0};
}

void networkScenes(App *app)
{
    openNetworkPage(app);
    typeAddressAndAccount(app);
    nextcloud(app);
    typeNext("\\\\PC\\Photos", NULL);  // Back to the share for the rest.
    app->settings_cursor = SETTING_NET_ADDRESS;
    press(app, HidNpadButton_A);
    settle(app);
    clearNotices(app);
    toggleAndTest(app);
    press(app, HidNpadButton_Plus);
    netAlbums(app);
    failedScan(app);

    openNetworkPage(app);
    app->settings_cursor = SETTING_NET_FORGET;
    g_stub_thumbs_dropped = 0;
    press(app, HidNpadButton_A);
    expect(!davConfigured() && g_stub_thumbs_dropped == NET_PHOTOS, "A forgets it, and its photos' thumbnails");
    press(app, HidNpadButton_Plus);
    makeIndex(&g_stub_scan);
    g_stub_scan_ready = g_stub_scan_ok = true;
    appScan(app, false, g_now);
    settle(app);
    appSetView(app, VIEW_PHOTOS);
}
