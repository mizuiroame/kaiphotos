// + > Copy and share > Share on the local network (built only with KAI_SHARE):
// the network starts and the server listens while its page is open, and both
// stop when it closes, or KaiPhotos does (shareserver.h).
#ifdef KAI_SHARE
#include <stdlib.h>

#include "app.h"
#include "lang.h"
#include "net.h"
#include "shareserver.h"

static bool g_net;  // netInit called for sharing.

static void netDone(void)
{
    if (g_net)
        netExit();
    g_net = false;
}

void appShareOpen(App *app, uint64_t now_ns)
{
    uint32_t *photos;
    size_t n = appSendPhotos(app, &photos);
    char **paths = n ? malloc(n * sizeof(*paths)) : NULL;
    for (size_t i = 0; paths && i < n; i++)
        paths[i] = app->index.items[photos[i]].path;
    free(photos);
    if (!paths) {
        appToast(app, n ? T("Out of memory.") : T("There are no photos to show."), now_ns);
        return;
    }
    if (!(g_net = netInit())) {
        appNotify(app, NOTICE_ERROR, T("The network couldn't start. Is the console connected to Wi-Fi?"), now_ns);
    } else if (shareStart(paths, n)) {
        app->overlay = OVERLAY_SHARE;
    } else {
        ShareStatus s;
        shareStatus(&s);
        appNotify(app, NOTICE_ERROR, s.why, now_ns);
        netDone();
    }
    free(paths);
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
#endif
