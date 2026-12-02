// Stand-ins for the network folder's server (davnet.h), the network and the
// system keyboard: the account is kept here, the keyboard types what the
// preview queued, and the scan reports what g_stub_network says.
#include <stdio.h>
#include <string.h>

#include "davnet.h"
#include "keyboard_system.h"
#include "nclogin.h"
#include "net.h"
#include "stubs.h"

ScanNetwork g_stub_network;
const char *g_stub_typed[STUB_TYPED_MAX];
int g_stub_typed_count;
static DavAccount g_account;
static int g_typed_next;

void photoScanNetwork(ScanNetwork *out)
{
    *out = g_stub_network;
}

void photoScanSetLister(ScanLister lister)
{
    (void)lister;
}

void davUseAccount(const DavAccount *a) { g_account = *a; }
void davGetAccount(DavAccount *out) { *out = g_account; }
bool davConfigured(void) { return g_account.address[0] != '\0'; }
void davLoadAccount(const char *path) { (void)path; }
bool davSaveAccount(const char *path) { (void)path; g_stub_calls++; return true; }
bool davPasswordMissing(void) { return false; }
void davForget(void) {}

bool davList(const char *location, DavEntry **out, size_t *count, char *why, size_t why_size)
{
    (void)location, (void)why, (void)why_size;
    *out = NULL;
    *count = 0;
    return false;
}

uint8_t *davReadStart(const char *location, size_t max, bool whole, size_t *size, uint64_t *total, char *why,
                      size_t why_size)
{
    (void)location, (void)max, (void)whole, (void)why, (void)why_size;
    *size = 0;
    *total = 0;
    return NULL;
}

bool davTest(char *out, size_t size)
{
    snprintf(out, size, "The network folder answers. At its top: folders 2, photos 14.");
    return true;
}

NcPoll g_stub_nc_poll = NC_WAITING;

bool ncStart(const char *typed, NcFlow *out, char *why, size_t why_size)
{
    (void)why, (void)why_size;
    memset(out, 0, sizeof(*out));
    snprintf(out->login, sizeof(out->login), "https://%s/index.php/login/v2/flow/"
             "Kx7Qm2Vb9Rt4Lw8Np3Hs6Jd1Fg5Zc0Ya7Ue2Io9Tr4Ew8Qn3Mb6Vc1Xz5Lk0Jh7Gf2Ds9Ap4", typed);
    snprintf(out->endpoint, sizeof(out->endpoint), "https://%s/index.php/login/v2/poll", typed);
    snprintf(out->token, sizeof(out->token), "token");
    return true;
}

NcPoll ncPoll(const NcFlow *flow, DavAccount *out, char *why, size_t why_size)
{
    (void)flow;
    if (g_stub_nc_poll == NC_DONE) {
        memset(out, 0, sizeof(*out));
        snprintf(out->address, sizeof(out->address), "https://cloud.example.com/remote.php/dav/files/kai/");
        snprintf(out->user, sizeof(out->user), "kai");
        snprintf(out->password, sizeof(out->password), "app-password");
    } else if (g_stub_nc_poll == NC_FAILED) {
        snprintf(why, why_size, "No Nextcloud answered at that address.");
    }
    return g_stub_nc_poll;
}

bool netInit(void) { return true; }
void netExit(void) {}

// What's queued, or a cancel when nothing is.
static SystemKeyboardResult typed(char *out, size_t size)
{
    g_stub_calls++;  // The keyboard opened.
    if (g_typed_next >= g_stub_typed_count)
        return SYSTEM_KEYBOARD_CANCELLED;
    snprintf(out, size, "%s", g_stub_typed[g_typed_next++]);
    if (g_typed_next == g_stub_typed_count)
        g_typed_next = g_stub_typed_count = 0;
    return SYSTEM_KEYBOARD_OK;
}

SystemKeyboardResult systemKeyboardInput(const char *title, const char *initial, char *out, size_t size,
                                         size_t max_length)
{
    (void)title, (void)initial, (void)max_length;
    return typed(out, size);
}

SystemKeyboardResult systemKeyboardPassword(const char *title, char *out, size_t size, size_t max_length)
{
    (void)title, (void)max_length;
    return typed(out, size);
}
