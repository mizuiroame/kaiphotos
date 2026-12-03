#include "transfer.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "capsmem.h"
#include "dav.h"
#include "fileio.h"
#include "lang.h"
#include "worker.h"

#define PATH_LEN (PHOTO_PATH_MAX + COPY_NAME_MAX + 32)

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static TransferStatus g_status;
static TransferSink g_net_sink;
static bool g_has_net_sink;
static bool g_cancel;  // Atomic.
#define CANCELLED() __atomic_load_n(&g_cancel, __ATOMIC_RELAXED)
static struct {
    Worker worker;
    bool started;  // To be joined.
    TransferSink sink;
    char **paths;
    size_t count;
    bool all;
    char card_folder[PHOTO_PATH_MAX];
} g_job;

bool transferWants(TransferTarget target, const char *path)
{
    bool network = davIsLocation(path);
    return target == TRANSFER_TO_CARD ? network || capsMemIsPath(path) : !network;
}

// --- The card ---

static bool joinPath(char *out, const char *folder, const char *name, const char *end)
{
    int n = snprintf(out, PATH_LEN, "%s/%s%s", folder, name, end);
    return n > 0 && n < PATH_LEN;
}

static bool isFolder(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

// Each folder on the way is made ("sdmc:" itself isn't one).
static bool cardPrepare(void *ctx, char *why, size_t why_size)
{
    const char *folder = ctx;
    char path[PHOTO_PATH_MAX];
    snprintf(path, sizeof(path), "%s", folder);
    for (char *p = strchr(path + 1, '/'); p; p = strchr(p + 1, '/')) {
        *p = '\0';
        if (p > path && p[-1] != ':' && !isFolder(path))
            mkdir(path, 0777);
        *p = '/';
    }
    mkdir(path, 0777);
    if (isFolder(path))
        return true;
    snprintf(why, why_size, T("The folder %s can't be made on the microSD."), folder);
    return false;
}

static bool cardTaken(void *ctx, const char *name)
{
    char path[PATH_LEN];
    struct stat st;
    return !joinPath(path, ctx, name, "") || stat(path, &st) == 0;
}

// Written beside it first, then given its name: never over a file, never half of one.
static TransferWrite cardWrite(void *ctx, const char *name, const uint8_t *data, size_t size, char *why,
                               size_t why_size)
{
    char path[PATH_LEN], part[PATH_LEN];
    struct stat st;
    if (!joinPath(path, ctx, name, "") || !joinPath(part, ctx, name, TRANSFER_PART))
        return TRANSFER_TAKEN;
    FILE *f = fopen(part, "wb");
    bool ok = f && (!size || fwrite(data, 1, size, f) == size);
    ok = f && fclose(f) == 0 && ok;
    if (ok && stat(path, &st) == 0) {
        remove(part);
        return TRANSFER_TAKEN;
    }
    if (ok && rename(part, path) == 0)
        return TRANSFER_WROTE;
    remove(part);
    snprintf(why, why_size, "%s", T("The copy couldn't be written on the microSD. Is it full?"));
    return TRANSFER_FAILED;
}

void transferCardSink(TransferSink *out, const char *folder)
{
    *out = (TransferSink){cardPrepare, cardTaken, cardWrite, (void *)folder};
}

void transferSetNetSink(const TransferSink *sink)
{
    pthread_mutex_lock(&g_lock);
    g_has_net_sink = sink != NULL;
    if (sink)
        g_net_sink = *sink;
    pthread_mutex_unlock(&g_lock);
}

// --- The work ---

static void setStatus(const char *name, size_t copied, size_t skipped, size_t failed, const char *why)
{
    pthread_mutex_lock(&g_lock);
    if (name)
        snprintf(g_status.name, sizeof(g_status.name), "%s", name);
    g_status.copied += copied;
    g_status.skipped += skipped;
    g_status.failed += failed;
    g_status.at += copied + skipped + failed;
    if (why && why[0] && !g_status.why[0])
        snprintf(g_status.why, sizeof(g_status.why), "%s", why);
    pthread_mutex_unlock(&g_lock);
}

static void shownName(const char *path, char *out, size_t size)
{
    if (!capsMemShownName(path, out, size))
        snprintf(out, size, "%s", photoName(path));
}

// One photo: read whole, then written under the first name not taken.
static bool copyOne(const TransferSink *sink, const char *path, char *why, size_t why_size)
{
    char base[COPY_NAME_MAX], name[COPY_NAME_MAX];
    size_t size;
    FileError error;
    uint8_t *data = fileRead(path, TRANSFER_FILE_MAX, &size, &error);
    if (!data) {
        snprintf(why, why_size, "%s", error == FILE_TOO_BIG ? T("The photo is too large to copy.")
                                      : error == FILE_NO_MEMORY ? T("Out of memory.")
                                                                : T("The file couldn't be read."));
        return false;
    }
    TransferWrite result = TRANSFER_TAKEN;
    if (copyNameFor(path, base, sizeof(base)))
        for (int n = 1; n <= COPY_TRIES_MAX && result == TRANSFER_TAKEN && !CANCELLED(); n++)
            if (copyNameTry(base, n, name, sizeof(name)) && !sink->taken(sink->ctx, name))
                result = sink->write(sink->ctx, name, data, size, why, why_size);
    free(data);
    if (result == TRANSFER_TAKEN && !CANCELLED())
        snprintf(why, why_size, "%s", T("No free name for the copy."));
    return result == TRANSFER_WROTE;
}

static size_t wanted(TransferTarget target, char *const *paths, size_t count, bool all)
{
    size_t n = 0;
    for (size_t i = 0; i < count; i++)
        n += all || transferWants(target, paths[i]);
    return n;
}

static void run(void *arg)
{
    (void)arg;
    TransferTarget target = g_status.target;
    char why[TRANSFER_WHY_MAX] = "", shown[COPY_NAME_MAX];
    bool ready = !wanted(target, g_job.paths, g_job.count, g_job.all) ||
                 g_job.sink.prepare(g_job.sink.ctx, why, sizeof(why));
    for (size_t i = 0; i < g_job.count && !CANCELLED(); i++) {
        const char *path = g_job.paths[i];
        shownName(path, shown, sizeof(shown));
        if (!g_job.all && !transferWants(target, path)) {
            setStatus(shown, 0, 1, 0, NULL);
            continue;
        }
        setStatus(shown, 0, 0, 0, NULL);
        if (!ready) {
            setStatus(NULL, 0, 0, 1, why);
            continue;
        }
        char failed[TRANSFER_WHY_MAX] = "";
        bool ok = copyOne(&g_job.sink, path, failed, sizeof(failed));
        if (!ok && CANCELLED())
            break;  // Stopped in the middle: not a failure.
        setStatus(NULL, ok, 0, !ok, failed);
    }
    for (size_t i = 0; i < g_job.count; i++)
        free(g_job.paths[i]);
    free(g_job.paths);
    g_job.paths = NULL;
    pthread_mutex_lock(&g_lock);
    g_status.cancelled = CANCELLED();
    g_status.running = g_status.stopping = false;
    g_status.serial++;
    pthread_mutex_unlock(&g_lock);
}

static char **copyPaths(char *const *paths, size_t count)
{
    char **out = calloc(count, sizeof(*out));
    for (size_t i = 0; out && i < count; i++)
        if (!(out[i] = strdup(paths[i]))) {
            while (i)
                free(out[--i]);
            free(out);
            return NULL;
        }
    return out;
}

bool transferStartWith(TransferTarget target, const TransferSink *sink, const char *folder, char *const *paths,
                       size_t count, bool all)
{
    pthread_mutex_lock(&g_lock);
    bool busy = g_status.running;
    pthread_mutex_unlock(&g_lock);
    if (busy || !count || count > TRANSFER_COUNT_MAX)
        return false;
    if (g_job.started)
        workerJoin(&g_job.worker);
    g_job.started = false;
    g_job.paths = copyPaths(paths, count);
    if (!g_job.paths)
        return false;
    g_job.sink = *sink;
    g_job.count = count;
    g_job.all = all;
    __atomic_store_n(&g_cancel, false, __ATOMIC_RELAXED);
    pthread_mutex_lock(&g_lock);
    unsigned serial = g_status.serial;
    memset(&g_status, 0, sizeof(g_status));
    g_status = (TransferStatus){.target = target, .running = true, .total = count, .serial = serial};
    snprintf(g_status.folder, sizeof(g_status.folder), "%s", folder);
    pthread_mutex_unlock(&g_lock);
    g_job.started = workerStart(&g_job.worker, run, NULL);
    if (g_job.started)
        return true;
    for (size_t i = 0; i < count; i++)
        free(g_job.paths[i]);
    free(g_job.paths);
    g_job.paths = NULL;
    pthread_mutex_lock(&g_lock);
    g_status.running = false;
    pthread_mutex_unlock(&g_lock);
    return false;
}

bool transferStart(TransferTarget target, const char *folder, char *const *paths, size_t count)
{
    TransferSink sink;
    if (target == TRANSFER_TO_CARD) {
        pthread_mutex_lock(&g_lock);
        bool busy = g_status.running;
        pthread_mutex_unlock(&g_lock);
        if (busy)
            return false;
        snprintf(g_job.card_folder, sizeof(g_job.card_folder), "%s", folder);
        transferCardSink(&sink, g_job.card_folder);
    } else {
        pthread_mutex_lock(&g_lock);
        bool has = g_has_net_sink;
        sink = g_net_sink;
        pthread_mutex_unlock(&g_lock);
        if (!has)
            return false;
    }
    return transferStartWith(target, &sink, folder, paths, count, false);
}

void transferStatus(TransferStatus *out)
{
    pthread_mutex_lock(&g_lock);
    *out = g_status;
    pthread_mutex_unlock(&g_lock);
}

void transferCancel(void)
{
    __atomic_store_n(&g_cancel, true, __ATOMIC_RELAXED);
    pthread_mutex_lock(&g_lock);
    g_status.stopping = g_status.running;
    pthread_mutex_unlock(&g_lock);
}

void transferStop(void)
{
    transferCancel();
    if (g_job.started)
        workerJoin(&g_job.worker);
    g_job.started = false;
}
