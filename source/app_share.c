// + > Copy and share > Share on the local network: the network starts and the
// server listens while its page is open, and both stop when it closes, or
// KaiPhotos does (shareserver.h). Off until then: nothing listens at start.
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "capsmem.h"
#include "lang.h"
#include "net.h"
#include "sharethumb.h"
#include "shareserver.h"

#include "about_icon_png.h"
#include "brand_seal_png.h"
#include "share_css.h"
#include "share_js.h"

#define SHOWN_NAME_MAX 64

static bool g_net;  // netInit called for sharing.

static void netDone(void)
{
    if (g_net)
        netExit();
    g_net = false;
}

// The page's files: embedded in the NRO (data/), with the thumbnails made on the server's thread.
static ShareFiles pageFiles(const App *app)
{
    return (ShareFiles){
        .style = {share_css, share_css_size},
        .script = {share_js, share_js_size},
        .icon = {about_icon_png, about_icon_png_size},
        .seal = {brand_seal_png, brand_seal_png_size},
        .thumb = shareThumbJpeg,
        .lang = app->config.language[0] ? app->config.language : "en",
    };
}

// Each photo as the server takes it; names point into shown (SHOWN_NAME_MAX each) or the paths.
static ShareItem *items(const App *app, const uint32_t *photos, size_t n, char (*shown)[SHOWN_NAME_MAX])
{
    ShareItem *out = malloc(n * sizeof(*out));
    for (size_t i = 0; out && i < n; i++) {
        const Photo *p = &app->index.items[photos[i]];
        bool memory = capsMemShownName(p->path, shown[i], SHOWN_NAME_MAX);
        out[i] = (ShareItem){.path = p->path, .name = memory ? shown[i] : photoName(p->path),
                             .key = photoKey(p), .orientation = p->orientation};
    }
    return out;
}

static void start(App *app, const ShareItem *list, size_t n, uint64_t now_ns)
{
    ShareFiles files = pageFiles(app);
    if (!(g_net = netInit())) {
        appNotify(app, NOTICE_ERROR, T("The network couldn't start. Is the console connected to Wi-Fi?"), now_ns);
    } else if (shareStart(list, n, &files)) {
        app->overlay = OVERLAY_SHARE;
    } else {
        ShareStatus s;
        shareStatus(&s);
        appNotify(app, NOTICE_ERROR, s.why, now_ns);
        netDone();
    }
}

void appShareOpen(App *app, uint64_t now_ns)
{
    uint32_t *photos = NULL;
    size_t n = appSendPhotos(app, &photos);
    char (*shown)[SHOWN_NAME_MAX] = n ? malloc(n * sizeof(*shown)) : NULL;
    ShareItem *list = shown ? items(app, photos, n, shown) : NULL;
    free(photos);
    if (list)
        start(app, list, n, now_ns);
    else
        appToast(app, n ? T("Out of memory.") : T("There are no photos to show."), now_ns);
    free(list);
    free(shown);
}

void appShareClose(App *app)
{
    shareStop();
    netDone();
    if (app->overlay == OVERLAY_SHARE)
        app->overlay = OVERLAY_NONE;
}

// Its page is the only way it shares: anything else that closes it stops it.
void appShareTick(App *app, uint64_t now_ns)
{
    (void)now_ns;
    if (g_net && app->overlay != OVERLAY_SHARE)
        appShareClose(app);
}

void appShareExit(App *app)
{
    appShareClose(app);
}
