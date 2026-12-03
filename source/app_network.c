// The network folder (dav.h): its Settings page, its test, and what a scan
// said of it. KaiVideo's app_network.c (MIT, same author), for photos.
#include "app.h"

#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "davnet.h"
#include "fileio.h"
#include "keyboard_system.h"
#include "lang.h"
#include "net.h"
#include "photoscan.h"
#include "settings.h"
#include "thumbs.h"
#include "thumbstore.h"

#define TEST_TEXT_MAX 256

static pthread_mutex_t g_test_lock = PTHREAD_MUTEX_INITIALIZER;
static bool g_testing, g_tested, g_test_ok;
static char g_test_text[TEST_TEXT_MAX];
static bool g_network;  // netInit was called for the folder.

static bool accountPath(const App *app, char *out, size_t size)
{
    int n = snprintf(out, size, "%s/%s", app->config_folder, DAV_ACCOUNT_FILE);
    return n > 0 && (size_t)n < size;
}

// The console's network, on while there's a folder: without it, no socket opens.
static void useNetwork(void)
{
    bool wanted = davConfigured();
    if (wanted && !g_network)
        g_network = netInit();
    else if (!wanted && g_network) {
        netExit();
        g_network = false;
    }
}

void appNetworkStart(App *app)
{
    char path[CONFIG_FOLDER_MAX + 32];
    fileSetNetReader(davReadStart);
    photoScanSetLister(davList);
    if (accountPath(app, path, sizeof(path)))
        davLoadAccount(path);
    useNetwork();
}

void appNetworkExit(void)
{
    davForget();
    if (g_network)
        netExit();
    g_network = false;
}

// A new account in use: written, and looked for again.
static void save(App *app, const DavAccount *a, uint64_t now_ns)
{
    char path[CONFIG_FOLDER_MAX + 32];
    davUseAccount(a);
    davForget();  // The listing's connections were the old account's.
    if (!accountPath(app, path, sizeof(path)) || !davSaveAccount(path))
        appNotify(app, NOTICE_ERROR, T("The settings couldn't be saved on the card."), now_ns);
    useNetwork();
    appScan(app, false, now_ns);
}

void appNetworkUse(App *app, const DavAccount *a, uint64_t now_ns)
{
    save(app, a, now_ns);
}

static void typeAddress(App *app, uint64_t now_ns)
{
    DavAccount a;
    davGetAccount(&a);
    char shown[DAV_ADDRESS_MAX], text[DAV_ADDRESS_MAX], address[DAV_ADDRESS_MAX];
    davShownAddress(a.address, shown, sizeof(shown));
    // Room for "http://" and the last '/' that may be added.
    SystemKeyboardResult result = systemKeyboardInput(T("Address: \\\\PC\\Photos (shared folder) or 192.168.0.10:8080 (WebDAV)"),
                                                      shown, text, sizeof(text), sizeof(text) - 10);
    if (result == SYSTEM_KEYBOARD_UNAVAILABLE) {
        appNotify(app, NOTICE_ERROR, T("The keyboard couldn't open."), now_ns);
    } else if (result == SYSTEM_KEYBOARD_OK && !text[0]) {
        // Nothing typed: the address stays.
    } else if (result == SYSTEM_KEYBOARD_OK && !davNormalizeAddress(text, address, sizeof(address))) {
        appNotify(app, NOTICE_ERROR, T("That isn't a network folder's address: \\\\PC\\Photos, smb://, http:// or https://."), now_ns);
    } else if (result == SYSTEM_KEYBOARD_OK) {
        davSetAddress(&a, address);  // Another server: the old one's user and password aren't sent there.
        save(app, &a, now_ns);
        appNotify(app, NOTICE_DONE, T("Network folder set: its photos are looked for now."), now_ns);
    }
    memset(&a, 0, sizeof(a));
}

// After a password is typed: how the card keeps it.
static void sayHowKept(App *app, const DavAccount *a, uint64_t now_ns)
{
    if (!a->user[0] || !a->password[0])
        return;
    if (davIsSmbAddress(a->address))
        appNotify(app, NOTICE_DONE, T("Saved on the card as its hash, which opens this share just as the password does."), now_ns);
    else
        appNotify(app, NOTICE_DONE, T("Saved: the password is only encoded on the card. Use a user that can only read the photos."), now_ns);
}

static void typeAccount(App *app, uint64_t now_ns)
{
    DavAccount a;
    davGetAccount(&a);
    if (!a.address[0]) {
        appToast(app, T("Enter the folder's address first."), now_ns);
        memset(&a, 0, sizeof(a));
        return;
    }
    char user[DAV_TEXT_MAX], password[DAV_TEXT_MAX] = "";
    SystemKeyboardResult result = systemKeyboardInput(T("User name (empty: none; DOMAIN\\user for a domain)"), a.user,
                                                      user, sizeof(user), sizeof(user) - 1);
    if (result == SYSTEM_KEYBOARD_OK && user[0])
        result = systemKeyboardPassword(T("Password"), password, sizeof(password), sizeof(password) - 1);
    if (result == SYSTEM_KEYBOARD_UNAVAILABLE) {
        appNotify(app, NOTICE_ERROR, T("The keyboard couldn't open."), now_ns);
    } else if (result == SYSTEM_KEYBOARD_OK) {
        snprintf(a.user, sizeof(a.user), "%s", user);
        a.forget_password = false;
        if (davSetPassword(&a, password)) {
            save(app, &a, now_ns);
            sayHowKept(app, &a, now_ns);
        } else {
            appNotify(app, NOTICE_ERROR, T("That password can't be used."), now_ns);
        }
    }
    memset(password, 0, sizeof(password));
    memset(&a, 0, sizeof(a));
}

static void toggleUnsigned(App *app, uint64_t now_ns)
{
    DavAccount a;
    davGetAccount(&a);
    if (!davIsSmbAddress(a.address)) {
        appToast(app, T("Signing is only for shared folders (SMB)."), now_ns);
    } else {
        a.allow_unsigned = !a.allow_unsigned;
        save(app, &a, now_ns);
        appToast(app, a.allow_unsigned ? T("Not signed: someone on your network could change what's read. Use it "
                                           "only for an old NAS.")
                                       : T("The connection is signed again."), now_ns);
    }
    memset(&a, 0, sizeof(a));
}

static void *testThread(void *arg)
{
    (void)arg;
    char text[TEST_TEXT_MAX];
    bool ok = davTest(text, sizeof(text));
    pthread_mutex_lock(&g_test_lock);
    snprintf(g_test_text, sizeof(g_test_text), "%s", text);
    g_test_ok = ok;
    g_testing = false;
    g_tested = true;
    pthread_mutex_unlock(&g_test_lock);
    return NULL;
}

static void test(App *app, uint64_t now_ns)
{
    if (!davConfigured()) {
        appToast(app, T("Enter the folder's address first."), now_ns);
        return;
    }
    pthread_mutex_lock(&g_test_lock);
    bool busy = g_testing;
    pthread_t thread;
    if (!busy)
        g_testing = pthread_create(&thread, NULL, testThread, NULL) == 0;
    bool started = !busy && g_testing;
    pthread_mutex_unlock(&g_test_lock);
    if (started)
        pthread_detach(thread);
    appToast(app, busy || started ? T("Testing the connection...") : T("The network can't be used."), now_ns);
}

// The network photos' thumbnails leave the card with the folder (docs/privacy.md).
static void dropNetworkThumbs(const App *app)
{
    for (size_t i = 0; i < app->index.count; i++)
        if (davIsLocation(app->index.items[i].path))
            thumbStoreDrop(photoKey(&app->index.items[i]));
    thumbsClear();
}

static void forget(App *app, uint64_t now_ns)
{
    if (!davConfigured()) {
        appToast(app, T("Enter the folder's address first."), now_ns);
        return;
    }
    dropNetworkThumbs(app);
    DavAccount none = {0};
    save(app, &none, now_ns);
    appNotify(app, NOTICE_DONE, T("The network folder is forgotten."), now_ns);
}

bool appNetworkActivate(App *app, int row, uint64_t now_ns)
{
    switch (row) {
    case SETTING_NET_ADDRESS: typeAddress(app, now_ns); return true;
    case SETTING_NET_ACCOUNT: typeAccount(app, now_ns); return true;
    case SETTING_NET_NEXTCLOUD: appNextcloudBegin(app, now_ns); return true;
    case SETTING_NET_TEST: test(app, now_ns); return true;
    case SETTING_NET_UNSIGNED: toggleUnsigned(app, now_ns); return true;
    case SETTING_NET_FORGET: forget(app, now_ns); return true;
    default: return false;
    }
}

void appNetworkValue(int row, char *out, size_t size)
{
    DavAccount a;
    davGetAccount(&a);
    char shown[DAV_ADDRESS_MAX];
    davShownAddress(a.address, shown, sizeof(shown));
    switch (row) {
    case SETTING_OPEN_NETWORK:
    case SETTING_NET_ADDRESS: snprintf(out, size, "%s", a.address[0] ? shown : T("None")); break;
    case SETTING_NET_ACCOUNT: snprintf(out, size, "%s", a.user[0] ? a.user : T("None")); break;
    case SETTING_NET_UNSIGNED: snprintf(out, size, "%s", a.allow_unsigned ? T("On") : T("Off")); break;
    default: out[0] = '\0'; break;
    }
    memset(&a, 0, sizeof(a));
}

void appNetworkTick(App *app, uint64_t now_ns)
{
    char text[TEST_TEXT_MAX] = "";
    bool ok = false;
    pthread_mutex_lock(&g_test_lock);
    if (g_tested) {
        ok = g_test_ok;
        snprintf(text, sizeof(text), "%s", g_test_text);
        g_tested = false;
    }
    pthread_mutex_unlock(&g_test_lock);
    if (text[0])
        appNotify(app, ok ? NOTICE_DONE : NOTICE_ERROR, text, now_ns);
}

void appNetworkScanMessage(App *app, uint64_t now_ns)
{
    ScanNetwork report;
    photoScanNetwork(&report);
    if (!report.asked || report.ok)
        return;
    char text[NOTICE_TEXT_MAX];
    snprintf(text, sizeof(text), T("The network folder couldn't be read: %s Its photos are shown as they were."),
             report.why);
    appNotify(app, NOTICE_ERROR, text, now_ns);
}
