// Share on the local network's server (shareserver.h): one thread, one
// connection at a time, each closed after its answer.
#include "shareserver.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "copyname.h"
#include "fileio.h"
#include "httpserve.h"
#include "lang.h"
#include "sharepage.h"
#include "worker.h"

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

#define POLL_MS 200          // How soon a stop is seen.
#define CLIENT_WAIT_MS 5000  // A browser that says nothing for this long is dropped.
#define LISTEN_BACKLOG 16    // A browser asks for several thumbnails at once; they wait their turn.
#define PHOTO_MAX (256u << 20)

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static ShareStatus g_status;
static bool g_stop;  // Atomic.
static struct {
    Worker worker;
    bool started;
    int listener;
    ShareItem *items;    // Paths copied; names only for the page.
    size_t count;
    char *page;
    size_t page_size;
    ShareFiles files;
} g_job = {.listener = -1};

static bool stopping(void)
{
    return __atomic_load_n(&g_stop, __ATOMIC_RELAXED);
}

static bool sendAll(int fd, const void *data, size_t size)
{
    const char *p = data;
    while (size && !stopping()) {
        ssize_t n = send(fd, p, size, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return false;
        p += n;
        size -= (size_t)n;
    }
    return size == 0;
}

static void sendAnswer(int fd, HttpRoute route, const char *type, const void *body, size_t size, const char *name,
                       bool head)
{
    char top[HTTP_HEAD_MAX];
    if (!httpRouteOk(route)) {
        body = httpErrorBody(route);
        size = strlen(body);
    }
    size_t n = httpHead(route, type, size, name, top, sizeof(top));
    if (n && sendAll(fd, top, n) && !head)
        sendAll(fd, body, size);
}

static void sendPhoto(int fd, const HttpRequest *r)
{
    const char *path = g_job.items[r->photo].path;
    char name[COPY_NAME_MAX];
    if (!copyNameFor(path, name, sizeof(name)))
        snprintf(name, sizeof(name), "photo-%zu.jpg", r->photo + 1);
    size_t size = 0;
    FileError error;
    uint8_t *data = fileRead(path, PHOTO_MAX, &size, &error);
    if (!data) {
        sendAnswer(fd, HTTP_NOT_FOUND, NULL, NULL, 0, NULL, r->head);
        return;
    }
    sendAnswer(fd, r->route, httpPhotoType(name), data, size, r->route == HTTP_DOWNLOAD ? name : NULL, r->head);
    free(data);
    pthread_mutex_lock(&g_lock);
    g_status.served++;
    pthread_mutex_unlock(&g_lock);
}

static void sendThumb(int fd, const HttpRequest *r)
{
    const ShareItem *item = &g_job.items[r->photo];
    size_t size = 0;
    uint8_t *jpeg = g_job.files.thumb ? g_job.files.thumb(item->path, item->key, item->orientation, &size) : NULL;
    sendAnswer(fd, jpeg ? HTTP_THUMB : HTTP_NOT_FOUND, "image/jpeg", jpeg, size, NULL, r->head);
    free(jpeg);
}

// The page and its own files.
static void sendFile(int fd, const HttpRequest *r)
{
    const ShareBlob *blob = r->route == HTTP_STYLE    ? &g_job.files.style
                            : r->route == HTTP_SCRIPT ? &g_job.files.script
                            : r->route == HTTP_ICON   ? &g_job.files.icon
                                                      : &g_job.files.seal;
    if (r->route == HTTP_INDEX)
        sendAnswer(fd, HTTP_INDEX, httpFileType(HTTP_INDEX), g_job.page, g_job.page_size, NULL, r->head);
    else if (blob->data && blob->size)
        sendAnswer(fd, r->route, httpFileType(r->route), blob->data, blob->size, NULL, r->head);
    else
        sendAnswer(fd, HTTP_NOT_FOUND, NULL, NULL, 0, NULL, r->head);
}

// Reads a request (up to HTTP_REQUEST_MAX, a few seconds at most) and answers it.
static void serveClient(int fd)
{
    char *buf = malloc(HTTP_REQUEST_MAX);
    size_t len = 0;
    HttpRequest r = {.route = HTTP_BAD};
    for (int waited = 0; buf && waited < CLIENT_WAIT_MS && !stopping();) {
        struct pollfd p = {.fd = fd, .events = POLLIN};
        int ready = poll(&p, 1, POLL_MS);
        waited += POLL_MS;
        if (ready <= 0)
            continue;
        ssize_t n = recv(fd, buf + len, HTTP_REQUEST_MAX - len, 0);
        if (n <= 0)
            break;
        len += (size_t)n;
        if ((r = httpParse(buf, len, g_job.count)).route != HTTP_WAIT)
            break;
        r.route = HTTP_BAD;
    }
    free(buf);
    if (httpFileType(r.route)) {
        sendFile(fd, &r);
    } else if (r.route == HTTP_THUMB) {
        sendThumb(fd, &r);
    } else if (r.route == HTTP_PHOTO || r.route == HTTP_DOWNLOAD) {
        sendPhoto(fd, &r);
    } else if (!stopping()) {
        sendAnswer(fd, r.route, NULL, NULL, 0, NULL, r.head);
    }
}

static void run(void *arg)
{
    (void)arg;
    while (!stopping()) {
        struct pollfd p = {.fd = g_job.listener, .events = POLLIN};
        if (poll(&p, 1, POLL_MS) <= 0)
            continue;
        int fd = accept(g_job.listener, NULL, NULL);
        if (fd < 0)
            continue;
        serveClient(fd);
        shutdown(fd, SHUT_RDWR);
        close(fd);
    }
}

// The console's address on the network, as text.
static void localAddress(char *out, size_t size)
{
#ifdef __SWITCH__
    struct in_addr a = {.s_addr = (in_addr_t)gethostid()};
#else
    struct in_addr a = {.s_addr = htonl(INADDR_LOOPBACK)};
#endif
    if (!inet_ntop(AF_INET, &a, out, (socklen_t)size))
        snprintf(out, size, "127.0.0.1");
}

// A socket listening on HTTP_PORT or one of the next ones: its port, or 0.
static int listenOn(int *fd_out)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return 0;
    int yes = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    for (int port = HTTP_PORT; port < HTTP_PORT + SHARE_PORT_TRIES; port++) {
        struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port)};
        a.sin_addr.s_addr = htonl(INADDR_ANY);
        if (bind(fd, (struct sockaddr *)&a, sizeof(a)) == 0 && listen(fd, LISTEN_BACKLOG) == 0) {
            *fd_out = fd;
            return port;
        }
    }
    close(fd);
    return 0;
}

static void freeItems(void)
{
    for (size_t i = 0; g_job.items && i < g_job.count; i++)
        free((char *)g_job.items[i].path);
    free(g_job.items);
    free(g_job.page);
    g_job.items = NULL;
    g_job.page = NULL;
    g_job.count = g_job.page_size = 0;
}

// The items (their paths copied) and the page, made here, on the caller's thread (its texts are T()'s).
static bool copyItems(const ShareItem *items, size_t count, const ShareFiles *files)
{
    const char **names = calloc(count ? count : 1, sizeof(*names));
    g_job.items = calloc(count ? count : 1, sizeof(*g_job.items));
    g_job.count = count;
    g_job.files = *files;
    bool ok = names && g_job.items;
    for (size_t i = 0; ok && i < count; i++) {
        g_job.items[i] = items[i];
        g_job.items[i].name = NULL;
        ok = (g_job.items[i].path = strdup(items[i].path)) != NULL;
        names[i] = items[i].name ? items[i].name : "";
    }
    if (ok)
        ok = (g_job.page = sharePageBuild(names, count, files->lang ? files->lang : "en", &g_job.page_size)) != NULL;
    free(names);
    return ok;
}

static bool failed(const char *why)
{
    pthread_mutex_lock(&g_lock);
    g_status.running = false;
    snprintf(g_status.why, sizeof(g_status.why), "%s", why);
    pthread_mutex_unlock(&g_lock);
    freeItems();
    return false;
}

bool shareStart(const ShareItem *items, size_t count, const ShareFiles *files)
{
    shareStop();
    if (!copyItems(items, count, files))
        return failed(T("Out of memory."));
    int port = listenOn(&g_job.listener);
    if (!port)
        return failed(T("No port could be opened for sharing."));
    char ip[INET_ADDRSTRLEN];
    localAddress(ip, sizeof(ip));
    __atomic_store_n(&g_stop, false, __ATOMIC_RELAXED);
    pthread_mutex_lock(&g_lock);
    g_status = (ShareStatus){.running = true, .port = port, .count = count};
    snprintf(g_status.address, sizeof(g_status.address), "http://%s:%d/", ip, port);
    pthread_mutex_unlock(&g_lock);
    if ((g_job.started = workerStart(&g_job.worker, run, NULL)))
        return true;
    close(g_job.listener);
    g_job.listener = -1;
    return failed(T("Sharing couldn't start."));
}

void shareStatus(ShareStatus *out)
{
    pthread_mutex_lock(&g_lock);
    *out = g_status;
    pthread_mutex_unlock(&g_lock);
}

void shareStop(void)
{
    __atomic_store_n(&g_stop, true, __ATOMIC_RELAXED);
    if (g_job.started) {
        workerJoin(&g_job.worker);
        g_job.started = false;
    }
    if (g_job.listener >= 0) {
        close(g_job.listener);
        g_job.listener = -1;
    }
    freeItems();
    pthread_mutex_lock(&g_lock);
    g_status.running = false;
    pthread_mutex_unlock(&g_lock);
}
