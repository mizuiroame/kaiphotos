// + > Copy and share: which photos (the one picked, those shown, the
// favorites), copying them to the microSD or sending them to the network
// folder (transfer.h, on its own thread, with a panel that says how far it is),
// and what came of it.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "davnet.h"
#include "lang.h"
#include "transfer.h"

#ifdef KAI_SHARE
#include "shareserver.h"
#endif

// The grid shown: an open album's, or the tab's.
static const GridView *shownGrid(const App *app)
{
    return app->view == VIEW_ALBUMS && app->album_open ? &app->album : &app->grids[app->view];  // As appGrid.
}

// The photo picked: the viewer's, or the grid's cursor's (-1 on an album, or none).
static long pickedPhoto(const App *app)
{
    if (app->viewer.open)
        return appViewerPhoto(app);
    const GridView *g = shownGrid(app);
    return g->built ? appCellPhoto(g, g->cursor) : -1;
}

static const PhotoList *theseList(const App *app)
{
    return app->viewer.open ? &app->viewer.from->list : &shownGrid(app)->list;
}

static size_t favoriteCount(const App *app)
{
    size_t n = 0;
    for (size_t i = 0; i < app->index.count; i++)
        n += appFavoriteShown(app, &app->index.items[i]);
    return n;
}

void appOpenSendPage(App *app)
{
    app->send_what = pickedPhoto(app) >= 0 ? SEND_THIS : SEND_THESE;
    app->overlay = OVERLAY_MENU;
    app->menu_page = MENU_PAGE_SEND;
    app->menu_cursor = 0;
}

void appSendWhatValue(const App *app, char *out, size_t size)
{
    switch (app->send_what) {
    case SEND_THIS: snprintf(out, size, "%s", T("This photo")); break;
    case SEND_THESE: snprintf(out, size, T("Those shown (%d)"), (int)theseList(app)->count); break;
    default: snprintf(out, size, T("Favorites (%d)"), (int)favoriteCount(app)); break;
    }
}

void appSendChangeWhat(App *app, int delta)
{
    app->send_what = (SendWhat)(((int)app->send_what + delta + SEND_WHAT_COUNT) % SEND_WHAT_COUNT);
}

size_t appSendPhotos(App *app, uint32_t **out)
{
    *out = NULL;
    size_t n = 0;
    if (app->send_what == SEND_THIS) {
        long photo = pickedPhoto(app);
        if (photo >= 0 && (*out = malloc(sizeof(**out))))
            (*out)[n++] = (uint32_t)photo;
    } else if (app->send_what == SEND_THESE) {
        const PhotoList *list = theseList(app);
        if (list->count && (*out = malloc(list->count * sizeof(**out))))
            for (; n < list->count; n++)
                (*out)[n] = list->photos[n];
    } else if ((*out = malloc((app->index.count + 1) * sizeof(**out)))) {
        for (size_t i = 0; i < app->index.count; i++)
            if (appFavoriteShown(app, &app->index.items[i]))
                (*out)[n++] = (uint32_t)i;
    }
    return n;
}

void appCopyFolder(const App *app, char *out, size_t size)
{
    const char *library = app->config.library[0] ? app->config.library : CONFIG_DEFAULT_LIBRARY;
    size_t n = strlen(library);
    if (app->config.copy_folder[0])
        snprintf(out, size, "%s", app->config.copy_folder);
    else
        snprintf(out, size, "%s%s%s", library, n && library[n - 1] == '/' ? "" : "/", TRANSFER_FOLDER);
}

// Where sent photos go, as shown: the network folder's address and KaiPhotos.
static void networkFolder(char *out, size_t size)
{
    DavAccount a;
    char shown[DAV_ADDRESS_MAX];
    davGetAccount(&a);
    davShownAddress(a.address, shown, sizeof(shown));
    memset(&a, 0, sizeof(a));
    snprintf(out, size, "%s/%s", shown, TRANSFER_FOLDER);
}

void appSendHelp(const App *app, MenuItem item, char *out, size_t size)
{
    char folder[PHOTO_PATH_MAX];
    switch (item) {
    case MENU_SEND_WHAT:
        snprintf(out, size, "%s", T("Which photos: the one picked, all those shown here (this album or tab), or "
                                    "your favorites. Left and right change it."));
        break;
    case MENU_SEND_CARD:
        appCopyFolder(app, folder, sizeof(folder));
        snprintf(out, size, T("Copies those from the console's memory and the network folder into %s, as new "
                              "files. Photos already on the microSD are left out."), folder);
        break;
    case MENU_SEND_NETWORK:
        if (!davConfigured()) {
            snprintf(out, size, "%s", T("Set up the network folder in Settings first."));
            break;
        }
        networkFolder(folder, sizeof(folder));
        snprintf(out, size, T("Writes them as new files in %s. Nothing there is changed or removed. Photos already "
                              "in the network folder are left out."), folder);
        break;
    case MENU_SEND_SHARE:
        snprintf(out, size, "%s", T("While its page is open, a phone or computer on the same Wi-Fi can see and "
                                    "download these photos in a browser. Nothing can be sent to the console."));
        break;
    default: out[0] = '\0'; break;
    }
}

// The paths of the photos chosen (pointing into the index), or NULL with a toast.
static char **chosenPaths(App *app, size_t *count, uint64_t now_ns)
{
    uint32_t *photos;
    size_t n = appSendPhotos(app, &photos);
    char **paths = n && n <= TRANSFER_COUNT_MAX ? malloc(n * sizeof(*paths)) : NULL;
    for (size_t i = 0; paths && i < n; i++)
        paths[i] = app->index.items[photos[i]].path;
    free(photos);
    if (!n)
        appToast(app, app->send_what == SEND_THIS ? T("Pick a photo first.") : T("There are no photos to show."),
                 now_ns);
    else if (n > TRANSFER_COUNT_MAX) {
        char text[NOTICE_TEXT_MAX];
        snprintf(text, sizeof(text), T("Up to %d photos at a time."), TRANSFER_COUNT_MAX);
        appToast(app, text, now_ns);
    } else if (!paths)
        appNotify(app, NOTICE_ERROR, T("Out of memory."), now_ns);
    *count = paths ? n : 0;
    return paths;
}

static bool anyWanted(TransferTarget target, char **paths, size_t count)
{
    for (size_t i = 0; i < count; i++)
        if (transferWants(target, paths[i]))
            return true;
    return false;
}

static void startTransfer(App *app, TransferTarget target, uint64_t now_ns)
{
    if (target == TRANSFER_TO_NETWORK && !davConfigured()) {
        appToast(app, T("Set up the network folder in Settings first."), now_ns);
        return;
    }
    size_t count;
    char **paths = chosenPaths(app, &count, now_ns), folder[PHOTO_PATH_MAX];
    if (!paths)
        return;
    if (!anyWanted(target, paths, count)) {
        appToast(app, target == TRANSFER_TO_CARD ? T("These photos are already on the microSD.")
                                                 : T("These photos are already in the network folder."), now_ns);
    } else {
        if (target == TRANSFER_TO_CARD)
            appCopyFolder(app, folder, sizeof(folder));
        else
            networkFolder(folder, sizeof(folder));
        TransferStatus s;
        transferStatus(&s);
        if (transferStart(target, folder, paths, count)) {
            app->transfer_seen = s.serial;
            app->overlay = OVERLAY_TRANSFER;
        } else {
            appNotify(app, NOTICE_ERROR, T("The copying couldn't start."), now_ns);
        }
    }
    free(paths);
}

void appSendChoose(App *app, MenuItem item, uint64_t now_ns)
{
    if (item == MENU_SEND_CARD)
        startTransfer(app, TRANSFER_TO_CARD, now_ns);
    else if (item == MENU_SEND_NETWORK)
        startTransfer(app, TRANSFER_TO_NETWORK, now_ns);
#ifdef KAI_SHARE
    else if (item == MENU_SEND_SHARE)
        appShareOpen(app, now_ns);
#endif
}

void appSendStop(App *app)
{
    (void)app;
    transferCancel();
}

// What came of it, in a notice or two.
static void sayDone(App *app, const TransferStatus *s, uint64_t now_ns)
{
    bool card = s->target == TRANSFER_TO_CARD;
    char text[NOTICE_TEXT_MAX], more[NOTICE_TEXT_MAX / 2] = "";
    if (s->cancelled)
        appToast(app, T("Stopped."), now_ns);
    if (s->skipped)
        snprintf(more, sizeof(more), card ? T("Left out, already on the microSD: %d.")
                                          : T("Left out, already in the network folder: %d."), (int)s->skipped);
    if (s->copied || s->skipped) {
        snprintf(text, sizeof(text), card ? T("Copies made: %d, in %s.") : T("Sent: %d, to %s."), (int)s->copied,
                 s->folder);
        size_t n = strlen(text);
        if (more[0])
            snprintf(text + n, sizeof(text) - n, " %s", more);
        appNotify(app, NOTICE_DONE, text, now_ns);
    }
    if (s->failed) {
        snprintf(text, sizeof(text), card ? T("Not copied: %d. %s") : T("Not sent: %d. %s"), (int)s->failed, s->why);
        appNotify(app, NOTICE_ERROR, text, now_ns);
    }
}

void appSendTick(App *app, uint64_t now_ns)
{
    TransferStatus s;
    transferStatus(&s);
    if (s.running || s.serial == app->transfer_seen)
        return;
    app->transfer_seen = s.serial;
    if (app->overlay == OVERLAY_TRANSFER)
        app->overlay = OVERLAY_NONE;
    sayDone(app, &s, now_ns);
    if (!s.copied)
        return;
    if (app->scanning)
        app->scan_again = true;  // The copies are looked for after what's being found.
    else
        appScan(app, false, now_ns);
}

void appSendExit(void)
{
    transferStop();
}
