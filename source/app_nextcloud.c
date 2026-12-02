// Signing in to Nextcloud (nclogin.h) from Settings > Network folder: the
// server's address is typed, a thread asks for a sign-in page and then asks
// every few seconds whether the person allowed KaiPhotos on the phone, while
// the panel shows the page as a QR code (ui_nextcloud.c). B, or a tap beside
// the panel, stops it.
#include "app.h"

#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "davnet.h"
#include "keyboard_system.h"
#include "lang.h"
#include "nclogin.h"
#include "net.h"

#define POLL_EVERY_MS 2000
#define STEP_MS 100
#define WAIT_MAX_S (20 * 60)  // Nextcloud keeps a flow for 20 minutes.
#define WHY_MAX 192
#define EXIT_WAIT_STEPS 220  // 22 s.

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static struct {
    NcPhase phase;
    bool running, cancel;
    char typed[NC_URL_MAX];
    NcFlow flow;
    DavAccount account;
    char why[WHY_MAX];
    bool network;  // netInit called for the sign-in.
} g_nc;

static bool cancelled(void)
{
    pthread_mutex_lock(&g_lock);
    bool c = g_nc.cancel;
    pthread_mutex_unlock(&g_lock);
    return c;
}

static void sleepMs(int ms)
{
    struct timespec t = {ms / 1000, (long)(ms % 1000) * 1000000L};
    nanosleep(&t, NULL);
}

static void finish(NcPhase phase, const DavAccount *a, const char *why)
{
    pthread_mutex_lock(&g_lock);
    g_nc.phase = phase;
    if (a)
        g_nc.account = *a;
    snprintf(g_nc.why, sizeof(g_nc.why), "%s", why ? why : "");
    g_nc.running = false;
    pthread_mutex_unlock(&g_lock);
}

static void *flowThread(void *arg)
{
    (void)arg;
    NcFlow flow;
    char why[WHY_MAX] = "";
    if (!ncStart(g_nc.typed, &flow, why, sizeof(why))) {
        finish(NC_PHASE_FAILED, NULL, why);
        return NULL;
    }
    pthread_mutex_lock(&g_lock);
    g_nc.flow = flow;
    g_nc.phase = NC_PHASE_WAITING;
    pthread_mutex_unlock(&g_lock);
    DavAccount a;
    int waited = 0;
    for (; waited < WAIT_MAX_S * 1000; waited += POLL_EVERY_MS) {
        for (int ms = 0; ms < POLL_EVERY_MS && !cancelled(); ms += STEP_MS)
            sleepMs(STEP_MS);
        if (cancelled())
            break;
        NcPoll result = ncPoll(&flow, &a, why, sizeof(why));
        if (result != NC_WAITING) {
            finish(result == NC_DONE ? NC_PHASE_DONE : NC_PHASE_FAILED, &a, why);
            memset(&a, 0, sizeof(a));
            memset(&flow, 0, sizeof(flow));
            return NULL;
        }
    }
    memset(&flow, 0, sizeof(flow));
    bool late = waited >= WAIT_MAX_S * 1000;
    finish(late ? NC_PHASE_FAILED : NC_PHASE_IDLE, NULL, late ? T("Nextcloud wasn't allowed in time.") : "");
    return NULL;
}

void appNextcloudBegin(App *app, uint64_t now_ns)
{
    // One under way (or stopped but not ended yet) goes on, with its code.
    pthread_mutex_lock(&g_lock);
    bool busy = g_nc.running;
    if (busy) {
        g_nc.cancel = false;
        g_nc.phase = g_nc.flow.login[0] ? NC_PHASE_WAITING : NC_PHASE_STARTING;
    }
    pthread_mutex_unlock(&g_lock);
    if (busy) {
        app->overlay = OVERLAY_NEXTCLOUD;
        return;
    }
    char typed[NC_URL_MAX], url[NC_URL_MAX];
    SystemKeyboardResult result = systemKeyboardInput(T("Nextcloud's address (cloud.example.com)"), "", typed,
                                                      sizeof(typed), sizeof(typed) - 32);
    if (result == SYSTEM_KEYBOARD_UNAVAILABLE)
        appNotify(app, NOTICE_ERROR, T("The keyboard couldn't open."), now_ns);
    if (result != SYSTEM_KEYBOARD_OK || !typed[0])
        return;
    if (!ncStartUrl(typed, url, sizeof(url))) {
        appNotify(app, NOTICE_ERROR, T("That isn't a Nextcloud server's address."), now_ns);
        return;
    }
    if (!g_nc.network)
        g_nc.network = netInit();
    pthread_mutex_lock(&g_lock);
    memset(&g_nc.flow, 0, sizeof(g_nc.flow));
    snprintf(g_nc.typed, sizeof(g_nc.typed), "%s", typed);
    g_nc.phase = NC_PHASE_STARTING;
    g_nc.cancel = false;
    g_nc.why[0] = '\0';
    pthread_t thread;
    g_nc.running = pthread_create(&thread, NULL, flowThread, NULL) == 0;
    bool started = g_nc.running;
    pthread_mutex_unlock(&g_lock);
    if (!started) {
        appNotify(app, NOTICE_ERROR, T("The network can't be used."), now_ns);
        return;
    }
    pthread_detach(thread);
    app->overlay = OVERLAY_NEXTCLOUD;
}

void appNextcloudCancel(App *app)
{
    pthread_mutex_lock(&g_lock);
    g_nc.cancel = true;
    if (g_nc.phase != NC_PHASE_DONE)
        g_nc.phase = NC_PHASE_IDLE;
    pthread_mutex_unlock(&g_lock);
    if (app->overlay == OVERLAY_NEXTCLOUD)
        app->overlay = OVERLAY_SETTINGS;
}

NcPhase appNextcloudView(char *login, size_t size)
{
    pthread_mutex_lock(&g_lock);
    NcPhase phase = g_nc.phase;
    snprintf(login, size, "%s", g_nc.flow.login);
    pthread_mutex_unlock(&g_lock);
    return phase;
}

void appNextcloudTick(App *app, uint64_t now_ns)
{
    pthread_mutex_lock(&g_lock);
    NcPhase phase = g_nc.phase;
    bool ended = !g_nc.running;
    DavAccount a = g_nc.account;
    char why[WHY_MAX];
    snprintf(why, sizeof(why), "%s", g_nc.why);
    if (phase == NC_PHASE_DONE || phase == NC_PHASE_FAILED) {
        g_nc.phase = NC_PHASE_IDLE;
        memset(&g_nc.account, 0, sizeof(g_nc.account));
    }
    pthread_mutex_unlock(&g_lock);
    if (phase == NC_PHASE_DONE) {
        appNetworkUse(app, &a, now_ns);
        char text[NOTICE_TEXT_MAX];
        snprintf(text, sizeof(text), T("Signed in to Nextcloud as %s: its files are the network folder."), a.user);
        appNotify(app, NOTICE_DONE, text, now_ns);
    } else if (phase == NC_PHASE_FAILED) {
        appNotify(app, NOTICE_ERROR, why, now_ns);
    }
    // Ended, or stopped just as it was reopened: the panel closes.
    if ((phase != NC_PHASE_STARTING && phase != NC_PHASE_WAITING && ended) && app->overlay == OVERLAY_NEXTCLOUD)
        app->overlay = OVERLAY_SETTINGS;
    memset(&a, 0, sizeof(a));
}

static bool running(void)
{
    pthread_mutex_lock(&g_lock);
    bool r = g_nc.running;
    pthread_mutex_unlock(&g_lock);
    return r;
}

void appNextcloudExit(void)
{
    pthread_mutex_lock(&g_lock);
    g_nc.cancel = true;
    pthread_mutex_unlock(&g_lock);
    // A request ends within its timeout (15 or 20 s); the wait between them at once.
    for (int i = 0; i < EXIT_WAIT_STEPS && running(); i++)
        sleepMs(STEP_MS);
    if (g_nc.network)
        netExit();
    g_nc.network = false;
}
