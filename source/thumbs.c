#include "thumbs.h"

#include <stdio.h>
#include <string.h>

#include "gfx.h"
#include "imgload.h"

#define RETRY_FRAMES 240   // A failure is tried again after it hasn't been seen this long.

typedef struct {
    uint64_t key;          // 0: free.
    uint64_t seen;         // The last frame it was drawn in.
    uint32_t ticket;       // While it's being loaded.
    Thumb thumb;
} Entry;

static Entry g_entries[THUMBS_MAX];
static uint64_t g_frame = 1;
static uint64_t g_now;

static void clear(Entry *e)
{
    loadCancel(e->ticket);
    gfxTextureFree(e->thumb.texture);
    memset(e, 0, sizeof(*e));
}

// Its entry, or the one to use for it: a free one, else the least seen (not one seen this frame).
static Entry *entryFor(uint64_t key, bool *there)
{
    Entry *best = NULL;
    for (int i = 0; i < THUMBS_MAX; i++) {
        Entry *e = &g_entries[i];
        if (e->key == key) {
            *there = true;
            return e;
        }
        if (!best || e->seen < best->seen)
            best = e;
    }
    *there = false;
    return best->seen < g_frame ? best : NULL;
}

static void ask(Entry *e, const Photo *p, int priority)
{
    LoadJob job = {.kind = LOAD_THUMB, .key = e->key, .priority = priority};
    snprintf(job.path, sizeof(job.path), "%s", p->path);
    e->ticket = loadSubmit(&job);
}

Thumb thumbsGet(const Photo *p, int priority)
{
    if (p->error != IMG_OK)
        return (Thumb){.state = THUMB_FAILED};
    uint64_t key = photoKey(p);
    if (!key)
        key = 1;
    bool there;
    Entry *e = entryFor(key, &there);
    if (!e)
        return (Thumb){.state = THUMB_LOADING};
    if (!there) {
        clear(e);
        e->key = key;
    }
    e->seen = g_frame;
    if (e->thumb.state == THUMB_LOADING && !e->ticket)
        ask(e, p, priority);
    return e->thumb;
}

static void take(LoadDone *done)
{
    for (int i = 0; i < THUMBS_MAX; i++) {
        Entry *e = &g_entries[i];
        if (!e->key || e->ticket != done->ticket)
            continue;
        e->ticket = 0;
        e->thumb.texture = done->error == IMG_OK ? gfxTextureMake(done->px.w, done->px.h, done->px.px) : 0;
        e->thumb.state = e->thumb.texture ? THUMB_READY : THUMB_FAILED;
        e->thumb.w = done->px.w;
        e->thumb.h = done->px.h;
        e->thumb.ready_ns = g_now;
        break;
    }
    imgPixelsFree(&done->px);
}

void thumbsFrame(uint64_t now_ns)
{
    g_now = now_ns;
    LoadDone done;
    for (int i = 0; i < THUMBS_PER_FRAME && loadTake(LOAD_THUMB, &done); i++)
        take(&done);
    for (int i = 0; i < THUMBS_MAX; i++) {
        Entry *e = &g_entries[i];
        if (!e->key)
            continue;
        if (e->ticket && e->seen < g_frame)
            clear(e);  // Scrolled past before it came.
        else if (e->thumb.state == THUMB_FAILED && g_frame - e->seen > RETRY_FRAMES)
            clear(e);
    }
    g_frame++;
}

void thumbsClear(void)
{
    for (int i = 0; i < THUMBS_MAX; i++)
        clear(&g_entries[i]);
}
