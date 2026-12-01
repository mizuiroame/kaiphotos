#include "imgload.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "fileio.h"
#include "thumbstore.h"
#include "worker.h"

typedef enum { SLOT_FREE, SLOT_WAITING, SLOT_RUNNING, SLOT_DONE } SlotState;

typedef struct {
    SlotState state;
    uint32_t ticket;       // Its number in the high bits, the slot's in the low ones.
    uint64_t order;        // When it was asked for.
    volatile bool cancel;
    LoadJob job;
    LoadDone done;
} Slot;

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_wake = PTHREAD_COND_INITIALIZER;    // A job came, or it ends.
static pthread_cond_t g_memory = PTHREAD_COND_INITIALIZER;  // A decode gave its memory back.
static Slot g_slots[LOAD_JOBS_MAX];
static Worker g_workers[LOAD_THREADS];
static int g_started;
static bool g_quit;
static uint64_t g_order, g_used;
static uint32_t g_generation;

// --- Memory ---

static bool isCancelled(const volatile bool *cancel)
{
    return __atomic_load_n(cancel, __ATOMIC_RELAXED);
}

static void setCancel(Slot *slot, bool cancel)
{
    __atomic_store_n(&slot->cancel, cancel, __ATOMIC_RELAXED);
}

// Waits until bytes fit beside the decodes under way (or there are none). False if cancelled.
static bool reserve(uint64_t bytes, const volatile bool *cancel)
{
    pthread_mutex_lock(&g_lock);
    while (g_used && g_used + bytes > LOAD_MEMORY_MAX && !g_quit && !isCancelled(cancel))
        pthread_cond_wait(&g_memory, &g_lock);
    bool ok = !g_quit && !isCancelled(cancel);
    if (ok)
        g_used += bytes;
    pthread_mutex_unlock(&g_lock);
    return ok;
}

static void giveBack(uint64_t bytes)
{
    pthread_mutex_lock(&g_lock);
    g_used -= bytes;
    pthread_cond_broadcast(&g_memory);
    pthread_mutex_unlock(&g_lock);
}

// --- A job ---

static ImgError fileErrorAsImage(FileError e)
{
    return e == FILE_TOO_BIG ? IMG_ERR_TOO_BIG : e == FILE_NO_MEMORY ? IMG_ERR_MEMORY : IMG_ERR_READ;
}

static ImgError decodeWithin(const uint8_t *data, size_t size, const ImgRequest *request, LoadDone *done)
{
    uint64_t peak;
    ImgError error = imgProbe(data, size, &done->info);
    if (error == IMG_OK)
        error = imgCheckLimits(&done->info, request, &peak);
    if (error != IMG_OK)
        return error;
    peak += size;  // The file's bytes, in memory meanwhile.
    if (!reserve(peak, request->cancel))
        return IMG_ERR_CANCELLED;
    error = imgDecode(data, size, request, &done->px);
    giveBack(peak);
    return error;
}

// The EXIF data of a photo, and for one that can't be decoded, the thumbnail in it.
static void readExif(const uint8_t *data, size_t size, const ImgRequest *request, LoadDone *done)
{
    const ImgInfo *info = &done->info;
    if (!info->exif_size || info->exif_offset > size || info->exif_size > size - info->exif_offset)
        return;
    const uint8_t *exif = data + info->exif_offset;
    done->has_exif = exifParse(exif, info->exif_size, &done->exif);
    if (done->error == IMG_OK || done->error == IMG_ERR_CANCELLED || !done->exif.thumb_size)
        return;
    ImgRequest small = {.max_w = 512, .max_h = 512, .cancel = request->cancel};
    done->from_exif = imgDecode(exif + done->exif.thumb_offset, done->exif.thumb_size, &small, &done->px) == IMG_OK;
}

static void loadPhoto(const LoadJob *job, const ImgRequest *request, LoadDone *done)
{
    FileError file_error;
    size_t size;
    uint8_t *data = fileRead(job->path, IMG_FILE_MAX, &size, &file_error);
    if (!data) {
        done->error = fileErrorAsImage(file_error);
        return;
    }
    done->error = isCancelled(request->cancel) ? IMG_ERR_CANCELLED : decodeWithin(data, size, request, done);
    if (job->kind == LOAD_VIEW)
        readExif(data, size, request, done);
    free(data);
}

static bool loadKeptThumb(const LoadJob *job, LoadDone *done)
{
    size_t size;
    uint8_t *jpeg = thumbStoreLoad(job->key, &size);
    if (!jpeg)
        return false;
    ImgRequest request = {.max_w = THUMB_SIDE, .max_h = THUMB_SIDE};
    bool ok = imgDecode(jpeg, size, &request, &done->px) == IMG_OK;
    free(jpeg);
    if (!ok)
        thumbStoreDrop(job->key);
    return ok;
}

static void loadThumb(const LoadJob *job, const volatile bool *cancel, LoadDone *done)
{
    if (loadKeptThumb(job, done))
        return;
    ImgRequest request = {.max_w = THUMB_SIDE, .max_h = THUMB_SIDE, .cover = true, .cancel = cancel};
    loadPhoto(job, &request, done);
    if (done->error != IMG_OK)
        return;
    uint8_t *jpeg;
    size_t size;
    if (imgEncodeJpeg(done->px.px, done->px.w, done->px.h, THUMB_QUALITY, &jpeg, &size)) {
        thumbStoreSave(job->key, jpeg, size);
        free(jpeg);
    }
}

static void runJob(Slot *slot)
{
    static const LoadDone NOTHING;
    LoadDone done = NOTHING;
    const LoadJob *job = &slot->job;
    uint64_t start = imgNowMs();
    if (job->kind == LOAD_THUMB) {
        loadThumb(job, &slot->cancel, &done);
    } else {
        ImgRequest request = job->request;
        request.cancel = &slot->cancel;
        loadPhoto(job, &request, &done);
    }
    done.kind = job->kind;
    done.ticket = slot->ticket;
    done.key = job->key;
    done.ms = (uint32_t)(imgNowMs() - start);
    pthread_mutex_lock(&g_lock);
    if (isCancelled(&slot->cancel) || g_quit) {
        imgPixelsFree(&done.px);
        slot->state = SLOT_FREE;
    } else {
        slot->done = done;
        slot->state = SLOT_DONE;
    }
    pthread_mutex_unlock(&g_lock);
}

// The waiting job most wanted. Locked.
static Slot *pick(bool spare)
{
    Slot *best = NULL;
    for (int i = 0; i < LOAD_JOBS_MAX; i++) {
        Slot *s = &g_slots[i];
        if (s->state != SLOT_WAITING || (spare && s->job.kind == LOAD_DETAIL))
            continue;
        if (!best || s->job.priority > best->job.priority ||
            (s->job.priority == best->job.priority && s->order < best->order))
            best = s;
    }
    return best;
}

// The second thread never takes the detail of a big photo: a thumbnail or the next photo always has a way through.
static void loaderThread(void *arg)
{
    bool spare = arg != NULL;
    pthread_mutex_lock(&g_lock);
    while (!g_quit) {
        Slot *slot = pick(spare);
        if (!slot) {
            pthread_cond_wait(&g_wake, &g_lock);
            continue;
        }
        slot->state = SLOT_RUNNING;
        pthread_mutex_unlock(&g_lock);
        runJob(slot);
        pthread_mutex_lock(&g_lock);
    }
    pthread_mutex_unlock(&g_lock);
}

// --- For the screen ---

bool loadInit(void)
{
    g_quit = false;
    for (g_started = 0; g_started < LOAD_THREADS; g_started++)
        if (!workerStart(&g_workers[g_started], loaderThread, g_started ? &g_workers : NULL))
            break;
    return g_started > 0;
}

void loadExit(void)
{
    pthread_mutex_lock(&g_lock);
    g_quit = true;
    for (int i = 0; i < LOAD_JOBS_MAX; i++)
        setCancel(&g_slots[i], true);
    pthread_cond_broadcast(&g_wake);
    pthread_cond_broadcast(&g_memory);
    pthread_mutex_unlock(&g_lock);
    while (g_started)
        workerJoin(&g_workers[--g_started]);
    for (int i = 0; i < LOAD_JOBS_MAX; i++) {
        if (g_slots[i].state == SLOT_DONE)
            imgPixelsFree(&g_slots[i].done.px);
        g_slots[i].state = SLOT_FREE;
    }
}

uint32_t loadSubmit(const LoadJob *job)
{
    uint32_t ticket = 0;
    pthread_mutex_lock(&g_lock);
    for (uint32_t i = 0; i < LOAD_JOBS_MAX && !ticket && !g_quit; i++) {
        Slot *s = &g_slots[i];
        if (s->state != SLOT_FREE)
            continue;
        g_generation = (g_generation + 1) & 0xFFFFFF;
        ticket = s->ticket = (g_generation ? g_generation : ++g_generation) << 8 | i;
        s->order = ++g_order;
        setCancel(s, false);
        s->job = *job;
        s->state = SLOT_WAITING;
        pthread_cond_broadcast(&g_wake);  // Either thread may be the one that can take it.
    }
    pthread_mutex_unlock(&g_lock);
    return ticket;
}

void loadCancel(uint32_t ticket)
{
    uint32_t i = ticket & 0xFF;
    if (!ticket || i >= LOAD_JOBS_MAX)
        return;
    pthread_mutex_lock(&g_lock);
    Slot *s = &g_slots[i];
    if (s->ticket == ticket) {
        setCancel(s, true);
        if (s->state == SLOT_DONE)
            imgPixelsFree(&s->done.px);
        if (s->state == SLOT_DONE || s->state == SLOT_WAITING)
            s->state = SLOT_FREE;
        pthread_cond_broadcast(&g_memory);
    }
    pthread_mutex_unlock(&g_lock);
}

bool loadTake(LoadKind kind, LoadDone *out)
{
    Slot *first = NULL;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < LOAD_JOBS_MAX; i++) {
        Slot *s = &g_slots[i];
        if (s->state == SLOT_DONE && s->job.kind == kind && (!first || s->order < first->order))
            first = s;
    }
    if (first) {
        *out = first->done;
        first->state = SLOT_FREE;
    }
    pthread_mutex_unlock(&g_lock);
    return first != NULL;
}

int loadPending(void)
{
    int n = 0;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < LOAD_JOBS_MAX; i++)
        n += g_slots[i].state == SLOT_WAITING || g_slots[i].state == SLOT_RUNNING;
    pthread_mutex_unlock(&g_lock);
    return n;
}
