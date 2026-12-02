#include "net.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include <curl/curl.h>

#ifdef __SWITCH__
#include <switch.h>
#endif

#define CONNECT_TIMEOUT_S 10L
#define STALL_TIMEOUT_S 20L  // No data for this long: the transfer has failed.
#define STALL_BYTES_PER_S 1L
#define MAX_REDIRECTS 5L     // GitHub's release files go through one.

struct NetClient {
    CURL *curl;
};

static int g_users;  // netInit calls not yet ended; on the main thread only.

bool netInit(void)
{
    if (g_users > 0) {
        g_users++;
        return true;
    }
#ifdef __SWITCH__
    if (R_FAILED(socketInitializeDefault()))
        return false;
#endif
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
#ifdef __SWITCH__
        socketExit();
#endif
        return false;
    }
    g_users = 1;
    return true;
}

void netExit(void)
{
    if (g_users <= 0 || --g_users > 0)
        return;
    curl_global_cleanup();
#ifdef __SWITCH__
    socketExit();
#endif
}

NetClient *netClientOpen(void)
{
    NetClient *c = calloc(1, sizeof(*c));
    if (c)
        c->curl = curl_easy_init();
    if (c && !c->curl) {
        free(c);
        c = NULL;
    }
    return c;
}

void netClientClose(NetClient *c)
{
    if (!c)
        return;
    curl_easy_cleanup(c->curl);
    free(c);
}

typedef struct {
    NetSink sink;
    void *user;
    bool stopped;
} Transfer;

static size_t onData(char *data, size_t one, size_t count, void *user)
{
    Transfer *t = user;
    size_t n = one * count;
    if (t->sink(data, n, t->user))
        return n;
    t->stopped = true;
    return 0;
}

static int onProgress(void *user, curl_off_t down_total, curl_off_t down, curl_off_t up_total, curl_off_t up)
{
    (void)down_total, (void)down, (void)up_total, (void)up;
    const NetRequest *r = user;
    return r->cancel && *r->cancel ? 1 : 0;
}

static void setOptions(CURL *curl, const NetRequest *r, struct curl_slist *headers, Transfer *t, char *error)
{
    curl_easy_reset(curl);  // Keeps the connection.
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(curl, CURLOPT_URL, r->url);
    // Only https, redirects too.
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS, (long)CURLPROTO_HTTPS);
    curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS, (long)CURLPROTO_HTTPS);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, NET_USER_AGENT);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, MAX_REDIRECTS);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, CONNECT_TIMEOUT_S);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, r->timeout_s);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, STALL_BYTES_PER_S);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, r->stall_s ? r->stall_s : STALL_TIMEOUT_S);
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, error);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, onData);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, t);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, onProgress);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, (void *)r);
}

bool netFetch(NetClient *c, const NetRequest *request, NetSink sink, void *user, long *status, char *error,
              size_t error_size)
{
    char curl_error[CURL_ERROR_SIZE] = "";
    Transfer t = {sink, user, false};
    struct curl_slist *headers = request->accept_json ? curl_slist_append(NULL, "Accept: application/json") : NULL;
    setOptions(c->curl, request, headers, &t, curl_error);
    CURLcode rc = curl_easy_perform(c->curl);
    long code = 0;
    curl_easy_getinfo(c->curl, CURLINFO_RESPONSE_CODE, &code);
    curl_slist_free_all(headers);
    if (status)
        *status = code;
    if ((rc == CURLE_OK || t.stopped) && code >= 200 && code < 300)
        return true;
    if (rc != CURLE_OK && !t.stopped)
        snprintf(error, error_size, "%s", curl_error[0] ? curl_error : curl_easy_strerror(rc));
    else
        snprintf(error, error_size, "The server answered %ld", code);
    return false;
}

typedef struct {
    NetResponse *out;
    size_t max, cap;
    bool too_big;
} TextSink;

static bool addText(const void *data, size_t size, void *user)
{
    TextSink *s = user;
    if (size > s->max - s->out->size) {
        s->too_big = true;
        return false;
    }
    if (s->out->size + size + 1 > s->cap) {
        size_t cap = (s->out->size + size + 1) * 2;
        char *grown = realloc(s->out->data, cap);
        if (!grown) {
            s->too_big = true;  // As good as: it doesn't fit.
            return false;
        }
        s->out->data = grown;
        s->cap = cap;
    }
    memcpy(s->out->data + s->out->size, data, size);
    s->out->size += size;
    s->out->data[s->out->size] = '\0';
    return true;
}

bool netFetchText(NetClient *c, const NetRequest *request, size_t max_bytes, NetResponse *out)
{
    memset(out, 0, sizeof(*out));
    TextSink sink = {out, max_bytes, 0, false};
    bool ok = netFetch(c, request, addText, &sink, &out->status, out->error, sizeof(out->error));
    if (ok && sink.too_big) {
        snprintf(out->error, sizeof(out->error), "The answer is too large");
        ok = false;
    }
    if (ok && !out->data) {  // An empty answer is still text.
        out->data = calloc(1, 1);
        ok = out->data != NULL;
    }
    if (!ok)
        netResponseFree(out);
    return ok;
}

void netResponseFree(NetResponse *r)
{
    free(r->data);
    r->data = NULL;
    r->size = 0;
}
