// The network folder's server (davnet.h), from KaiVideo's davnet.c (MIT, same
// author): WebDAV and SMB only, and photos read whole or by their start.
#include "davnet.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fileio.h"
#include "lang.h"
#include "nclogin.h"
#include "net.h"
#include "photoscan.h"
#include "smbnet.h"

#define ACCOUNT_TEXT_MAX 1024
#define LISTING_MAX_BYTES (8u << 20)
#define LIST_STALL_S 8L
#define LIST_TIMEOUT_S 30L
#define READ_STALL_S 10L
#define HTTP_MULTI_STATUS 207
#define HTTP_PARTIAL 206
#define HTTP_UNAUTHORIZED 401
#define HTTP_FORBIDDEN 403
#define HTTP_NOT_FOUND 404
#define HTTP_NOT_ALLOWED 405
#define HTTP_CONFLICT 409
#define HTTP_PRECONDITION 412
#define HTTP_FULL 507
#define WRITE_STALL_S 20L
#define URL_MAX 2048
#define AUTH_MAX 512
#define RANGE_MAX 48
#define NC_ANSWER_MAX (64u << 10)
#define NC_START_TIMEOUT_S 20L
#define NC_POLL_TIMEOUT_S 15L

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static DavAccount g_account;

void davUseAccount(const DavAccount *a)
{
    pthread_mutex_lock(&g_lock);
    g_account = *a;
    pthread_mutex_unlock(&g_lock);
}

void davGetAccount(DavAccount *out)
{
    pthread_mutex_lock(&g_lock);
    *out = g_account;
    pthread_mutex_unlock(&g_lock);
}

bool davConfigured(void)
{
    pthread_mutex_lock(&g_lock);
    bool set = g_account.address[0] != '\0';
    pthread_mutex_unlock(&g_lock);
    return set;
}

void davLoadAccount(const char *path)
{
    DavAccount a;
    size_t size = 0;
    FileError error;
    char *text = (char *)fileRead(path, ACCOUNT_TEXT_MAX, &size, &error);
    bool older = davAccountRead(&a, text ? text : "");
    if (text) {
        memset(text, 0, size);
        free(text);
    }
    davUseAccount(&a);
    memset(&a, 0, sizeof(a));
    if (older)
        davSaveAccount(path);  // A password kept as typed: now as its hash, or encoded.
}

bool davSaveAccount(const char *path)
{
    DavAccount a;
    char text[ACCOUNT_TEXT_MAX];
    davGetAccount(&a);
    bool ok = davAccountWrite(&a, text, sizeof(text)) && fileWriteSafe(path, text, strlen(text));
    memset(text, 0, sizeof(text));
    memset(&a, 0, sizeof(a));
    return ok;
}

bool davPasswordMissing(void)
{
    pthread_mutex_lock(&g_lock);
    bool missing = g_account.user[0] && g_account.forget_password && !g_account.password[0];
    pthread_mutex_unlock(&g_lock);
    return missing;
}

// Not typed yet (not remembered): nothing is sent, and why says so.
static bool sayMissing(char *why, size_t why_size)
{
    if (!davPasswordMissing())
        return false;
    snprintf(why, why_size, "%s", T("The network folder's password isn't remembered: type it in Settings."));
    return true;
}

void davForget(void)
{
    smbForget();
}

// What a failed answer means, for the person.
static void explain(const NetResponse *r, char *why, size_t size)
{
    const char *text;
    switch (r->problem) {
    case NET_NO_NAME: text = T("The name in the address couldn't be found. Check it, or use the server's IP address."); break;
    case NET_NO_CONNECT: text = T("Nothing answered at that address and port. Is the server on, and is the port right?"); break;
    case NET_TIMEOUT: text = T("The server didn't answer in time. Is the console on the same network as the server?"); break;
    case NET_SECURE: text = T("The secure connection failed. Does the server use https on that port?"); break;
    case NET_CERTIFICATE: text = T("The server's certificate isn't trusted."); break;
    case NET_STATUS:
        if (r->status == HTTP_UNAUTHORIZED)
            text = T("Wrong user name or password.");
        else if (r->status == HTTP_FORBIDDEN)
            text = T("The server doesn't let this user see that folder.");
        else if (r->status == HTTP_NOT_FOUND)
            text = T("That folder isn't on the server.");
        else if (r->status == HTTP_NOT_ALLOWED)
            text = T("That address answers, but it isn't a WebDAV folder. Check the path after the port.");
        else {
            snprintf(why, size, T("The server answered %ld."), r->status);
            return;
        }
        break;
    default: text = T("The connection failed. Check the address and the network."); break;
    }
    snprintf(why, size, "%s", text);
}

// A location's URL and Authorization. False with why if there's no folder or it's too long.
static bool requestOf(const char *location, char url[URL_MAX], char auth[AUTH_MAX], char *why, size_t why_size)
{
    DavAccount a;
    davGetAccount(&a);
    bool set = a.address[0] != '\0';
    bool ok = set && davUrlOf(a.address, location, url, URL_MAX) && davAuthorization(&a, auth, AUTH_MAX);
    memset(&a, 0, sizeof(a));
    if (!ok)
        snprintf(why, why_size, "%s",
                 set ? T("That folder's name is too long.") : T("Set up the network folder in Settings first."));
    return ok;
}

static bool webList(const char *location, DavEntry **out, size_t *count, char *why, size_t why_size)
{
    char url[URL_MAX], auth[AUTH_MAX];
    if (!requestOf(location, url, auth, why, why_size))
        return false;
    size_t length = strlen(url);
    if (length + 1 < URL_MAX && url[length - 1] != '/')
        strcat(url, "/");  // A folder: some servers redirect without the '/', losing the method.
    NetClient *c = netClientOpen();
    NetRequest request = {.url = url, .authorization = auth, .custom_method = "PROPFIND", .depth = "1",
                          .plain_http = true, .stall_s = LIST_STALL_S, .timeout_s = LIST_TIMEOUT_S};
    NetResponse r;
    bool answered = c && netFetchText(c, &request, LISTING_MAX_BYTES, &r);
    netClientClose(c);
    memset(auth, 0, sizeof(auth));
    if (!c) {
        snprintf(why, why_size, "%s", T("The network can't be used."));
        return false;
    }
    if (!answered) {
        explain(&r, why, why_size);
        return false;
    }
    bool ok = r.status == HTTP_MULTI_STATUS && davParseListing(r.data, url, out, count);
    netResponseFree(&r);
    if (!ok)
        snprintf(why, why_size, "%s",
                 T("That address answers, but it isn't a WebDAV folder. Check the path after the port."));
    return ok;
}

bool davList(const char *location, DavEntry **out, size_t *count, char *why, size_t why_size)
{
    *out = NULL;
    *count = 0;
    if (sayMissing(why, why_size))
        return false;
    DavAccount a;
    davGetAccount(&a);
    bool listed;
    switch (davProtocolOf(a.address)) {
    case DAV_SMB: listed = smbList(&a, location, out, count, why, why_size); break;
    case DAV_WEBDAV: listed = webList(location, out, count, why, why_size); break;
    default:
        snprintf(why, why_size, "%s", T("Set up the network folder in Settings first."));
        listed = false;
        break;
    }
    memset(&a, 0, sizeof(a));
    return listed;
}

// --- Reading a photo ---

typedef struct {
    uint8_t *data;
    size_t size, max;
    bool more;  // There was more than max.
} Bytes;

static bool addBytes(const void *data, size_t size, void *user)
{
    Bytes *b = user;
    size_t room = b->max - b->size, n = size < room ? size : room;
    memcpy(b->data + b->size, data, n);
    b->size += n;
    b->more = n < size;
    return !b->more;
}

static uint8_t *webRead(const char *location, size_t max, bool whole, size_t *size, uint64_t *total, char *why,
                        size_t why_size)
{
    char url[URL_MAX], auth[AUTH_MAX], range[RANGE_MAX];
    if (!requestOf(location, url, auth, why, why_size))
        return NULL;
    snprintf(range, sizeof(range), "0-%llu", (unsigned long long)max - 1);
    Bytes b = {malloc(max ? max : 1), 0, max, false};
    long long full = -1;
    long status = 0;
    char error[NET_ERROR_MAX] = "";
    NetClient *c = b.data ? netClientOpen() : NULL;
    NetRequest request = {.url = url, .authorization = auth, .range = whole ? NULL : range, .total_size = &full,
                          .plain_http = true, .stall_s = READ_STALL_S};
    bool ok = c && netFetch(c, &request, addBytes, &b, &status, error, sizeof(error));
    netClientClose(c);
    memset(auth, 0, sizeof(auth));
    if (ok && b.more && whole) {
        ok = false;  // Larger than it may be.
        *total = (uint64_t)max + 1;
    }
    if (!ok) {
        snprintf(why, why_size, "%s", c ? T("The file couldn't be read.") : T("Out of memory."));
        free(b.data);
        return NULL;
    }
    *size = b.size;
    *total = status == HTTP_PARTIAL && full >= 0 ? (uint64_t)full : b.more ? (uint64_t)max + 1 : b.size;
    return b.data;
}

static uint8_t *smbRead(const DavAccount *a, const char *location, size_t max, bool whole, size_t *size,
                        uint64_t *total, char *why, size_t why_size)
{
    SmbFile *f = smbFileOpen(a, location, why, why_size);
    if (!f)
        return NULL;
    int64_t length = smbFileSize(f);
    *total = length > 0 ? (uint64_t)length : 0;
    size_t want = length < 0 ? 0 : (uint64_t)length < max ? (size_t)length : max;
    uint8_t *data = length >= 0 && !(whole && (uint64_t)length > max) ? malloc(want ? want : 1) : NULL;
    int64_t got = data ? smbFileRead(f, 0, data, want, NULL) : -1;
    smbFileClose(f);
    if (got != (int64_t)want) {
        free(data);
        snprintf(why, why_size, "%s", T("The file couldn't be read."));
        return NULL;
    }
    *size = want;
    *total = (uint64_t)length;
    return data;
}

uint8_t *davReadStart(const char *location, size_t max, bool whole, size_t *size, uint64_t *total, char *why,
                      size_t why_size)
{
    *size = 0;
    *total = 0;
    if (sayMissing(why, why_size))
        return NULL;
    DavAccount a;
    davGetAccount(&a);
    uint8_t *data = NULL;
    switch (davProtocolOf(a.address)) {
    case DAV_SMB: data = smbRead(&a, location, max, whole, size, total, why, why_size); break;
    case DAV_WEBDAV: data = webRead(location, max, whole, size, total, why, why_size); break;
    default: snprintf(why, why_size, "%s", T("Set up the network folder in Settings first.")); break;
    }
    memset(&a, 0, sizeof(a));
    return data;
}

// --- Writing a photo sent there ---

// Why a write was refused, for the person.
static void explainWrite(const NetResponse *r, char *why, size_t size)
{
    if (r->problem == NET_STATUS && (r->status == HTTP_FORBIDDEN || r->status == HTTP_NOT_ALLOWED))
        snprintf(why, size, "%s", T("The server doesn't let this user write there."));
    else if (r->problem == NET_STATUS && r->status == HTTP_CONFLICT)  // Its folder isn't there.
        snprintf(why, size, "%s", T("That folder isn't on the server."));
    else if (r->problem == NET_STATUS && r->status == HTTP_FULL)
        snprintf(why, size, "%s", T("The network folder is full."));
    else
        explain(r, why, size);
}

// A request without a body to read: what it came to in r (status, problem).
static bool webAsk(NetRequest *request, NetResponse *r)
{
    NetClient *c = netClientOpen();
    request->plain_http = true;
    bool ok = c && netFetchText(c, request, NC_ANSWER_MAX, r);
    if (!c) {
        memset(r, 0, sizeof(*r));
        r->problem = NET_OTHER;
    }
    netClientClose(c);
    netResponseFree(r);
    return ok;
}

static bool webMakeFolder(const char *location, char *why, size_t why_size)
{
    char url[URL_MAX], auth[AUTH_MAX];
    if (!requestOf(location, url, auth, why, why_size))
        return false;
    size_t length = strlen(url);
    if (length + 1 < URL_MAX && url[length - 1] != '/')
        strcat(url, "/");
    NetRequest request = {.url = url, .authorization = auth, .custom_method = "MKCOL", .stall_s = LIST_STALL_S,
                          .timeout_s = LIST_TIMEOUT_S};
    NetResponse r;
    bool ok = webAsk(&request, &r);
    if (!ok && r.problem == NET_STATUS && r.status == HTTP_NOT_ALLOWED) {
        // There already (or not a WebDAV folder): a listing says which.
        DavEntry *entries;
        size_t count;
        ok = webList(location, &entries, &count, why, why_size);
        if (ok)
            free(entries);
    } else if (!ok) {
        explainWrite(&r, why, why_size);
    }
    memset(auth, 0, sizeof(auth));
    return ok;
}

static DavWrite webWriteNew(const char *location, const uint8_t *data, size_t size, char *why, size_t why_size)
{
    char url[URL_MAX], auth[AUTH_MAX];
    if (!requestOf(location, url, auth, why, why_size))
        return DAV_WRITE_FAILED;
    NetRequest request = {.url = url, .authorization = auth, .upload = data ? data : (const uint8_t *)"",
                          .upload_size = size, .only_new = true, .stall_s = WRITE_STALL_S};
    NetResponse r;
    bool ok = webAsk(&request, &r);
    memset(auth, 0, sizeof(auth));
    if (ok)
        return DAV_WRITE_OK;
    if (r.problem == NET_STATUS && r.status == HTTP_PRECONDITION)
        return DAV_WRITE_EXISTS;
    explainWrite(&r, why, why_size);
    return DAV_WRITE_FAILED;
}

bool davMakeFolder(const char *location, char *why, size_t why_size)
{
    if (sayMissing(why, why_size))
        return false;
    DavAccount a;
    davGetAccount(&a);
    bool ok = false;
    switch (davProtocolOf(a.address)) {
    case DAV_SMB: ok = smbMakeFolder(&a, location, why, why_size); break;
    case DAV_WEBDAV: ok = webMakeFolder(location, why, why_size); break;
    default: snprintf(why, why_size, "%s", T("Set up the network folder in Settings first.")); break;
    }
    memset(&a, 0, sizeof(a));
    return ok;
}

DavWrite davWriteNew(const char *location, const uint8_t *data, size_t size, char *why, size_t why_size)
{
    if (sayMissing(why, why_size))
        return DAV_WRITE_FAILED;
    DavAccount a;
    davGetAccount(&a);
    DavWrite result = DAV_WRITE_FAILED;
    switch (davProtocolOf(a.address)) {
    case DAV_SMB: {
        SmbWrite w = smbWriteNew(&a, location, data, size, why, why_size);
        result = w == SMB_WRITE_OK ? DAV_WRITE_OK : w == SMB_WRITE_EXISTS ? DAV_WRITE_EXISTS : DAV_WRITE_FAILED;
        break;
    }
    case DAV_WEBDAV: result = webWriteNew(location, data, size, why, why_size); break;
    default: snprintf(why, why_size, "%s", T("Set up the network folder in Settings first.")); break;
    }
    memset(&a, 0, sizeof(a));
    return result;
}

bool davTest(char *out, size_t size)
{
    DavEntry *entries;
    size_t count;
    DavAccount a;
    davGetAccount(&a);
    // SMB on a connection of its own: an answer even while a scan waits on the server.
    bool listed = davIsSmbAddress(a.address) ? smbListFresh(&a, DAV_ROOT, &entries, &count, out, size)
                                             : davList(DAV_ROOT, &entries, &count, out, size);
    memset(&a, 0, sizeof(a));
    if (!listed)
        return false;
    int folders = 0, photos = 0;
    for (size_t i = 0; i < count; i++) {
        if (entries[i].is_dir)
            folders++;
        else if (photoScanName(entries[i].name))
            photos++;
    }
    free(entries);
    snprintf(out, size, T("The network folder answers. At its top: folders %d, photos %d."), folders, photos);
    return true;
}

// --- Nextcloud's sign-in (nclogin.h) ---

static bool ncPost(const char *url, const char *body, long timeout_s, NetResponse *r)
{
    NetClient *c = netClientOpen();
    NetRequest request = {.url = url, .post_form = body, .plain_http = true, .accept_json = true,
                          .timeout_s = timeout_s};
    bool ok = c && netFetchText(c, &request, NC_ANSWER_MAX, r);
    if (!c) {
        memset(r, 0, sizeof(*r));
        r->problem = NET_OTHER;
    }
    netClientClose(c);
    return ok;
}

bool ncStart(const char *typed, NcFlow *out, char *why, size_t why_size)
{
    char url[NC_URL_MAX];
    if (!ncStartUrl(typed, url, sizeof(url))) {
        snprintf(why, why_size, "%s", T("That isn't a Nextcloud server's address."));
        return false;
    }
    NetResponse r;
    bool ok = ncPost(url, "", NC_START_TIMEOUT_S, &r) && ncParseStart(r.data, out);
    if (!ok && r.problem == NET_CERTIFICATE)
        snprintf(why, why_size, "%s", T("The server's certificate isn't trusted."));
    else if (!ok)
        snprintf(why, why_size, "%s", T("No Nextcloud answered at that address."));
    netResponseFree(&r);
    return ok;
}

NcPoll ncPoll(const NcFlow *flow, DavAccount *out, char *why, size_t why_size)
{
    char body[NC_TOKEN_MAX * 3 + 8];
    if (!ncPollBody(flow, body, sizeof(body))) {
        snprintf(why, why_size, "%s", T("No Nextcloud answered at that address."));
        return NC_FAILED;
    }
    NetResponse r;
    bool answered = ncPost(flow->endpoint, body, NC_POLL_TIMEOUT_S, &r);
    memset(body, 0, sizeof(body));
    NcPoll result = NC_WAITING;  // Not allowed yet (404), or a moment without the network.
    if (answered) {
        result = ncParseDone(r.data, out) ? NC_DONE : NC_FAILED;
        if (result == NC_FAILED)
            snprintf(why, why_size, "%s", T("Nextcloud's answer couldn't be read."));
        memset(r.data, 0, r.size);
    } else if (r.problem == NET_STATUS && r.status != HTTP_NOT_FOUND) {
        result = NC_FAILED;
        snprintf(why, why_size, T("The server answered %ld."), r.status);
    }
    netResponseFree(&r);
    return result;
}
