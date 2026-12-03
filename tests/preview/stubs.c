// Host stand-ins for the threads: the loader gives made-up photos (gradients
// and hills, by their path) at the next frame, and the scanner what it's told.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "imgload.h"
#include "languages.h"
#include "orient.h"
#include "photoscan.h"
#include "stubs.h"
#include "thumbstore.h"
#include "updatefetch.h"

#define JOBS 96

int g_stub_calls;
bool g_stub_hold, g_stub_exif, g_stub_cut;
PhotoIndex g_stub_scan;
bool g_stub_scan_ready, g_stub_scan_ok;

static struct {
    uint32_t ticket;
    LoadJob job;
} g_jobs[JOBS];
static uint32_t g_tickets;
static bool g_scanning;

extern PhotoIndex *g_stub_index;  // preview.c: to know a photo's size.

uint32_t loadSubmit(const LoadJob *job)
{
    for (int i = 0; i < JOBS; i++)
        if (!g_jobs[i].ticket) {
            g_jobs[i].ticket = ++g_tickets;
            g_jobs[i].job = *job;
            return g_jobs[i].ticket;
        }
    return 0;
}

void loadCancel(uint32_t ticket)
{
    for (int i = 0; i < JOBS; i++)
        if (ticket && g_jobs[i].ticket == ticket)
            g_jobs[i].ticket = 0;
}

static unsigned hashOf(const char *s)
{
    unsigned h = 5381;
    while (*s)
        h = h * 33 + (unsigned char)*s++;
    return h;
}

static uint32_t mix(const float a[3], const float b[3], float t)
{
    uint32_t c[3];
    for (int i = 0; i < 3; i++)
        c[i] = (uint32_t)(255 * (a[i] + (b[i] - a[i]) * t));
    return 0xFF000000u | c[2] << 16 | c[1] << 8 | c[0];
}

// A landscape of a w x h photo at its point (x, y), upright.
static uint32_t scene(unsigned seed, float w, float h, float x, float y)
{
    float hue = (float)(seed % 628) / 100.0f, u = x / h, v = y / h;
    float sky[3] = {0.45f + 0.35f * sinf(hue), 0.5f + 0.3f * sinf(hue + 2.1f), 0.6f + 0.35f * sinf(hue + 4.2f)};
    float low[3] = {0.98f, 0.82f, 0.62f}, land[3] = {0.12f, 0.2f + 0.1f * sinf(hue), 0.24f};
    float sun_x = 0.3f + (float)(seed / 7 % 100) / 100.0f * w / h * 0.6f, d = hypotf(u - sun_x, v - 0.35f);
    for (int i = 0; i < 3; i++) {
        float ridge = 0.52f + 0.13f * (float)i + 0.06f * sinf(u * (3.0f + (float)i) + (float)(seed % 97) + (float)i * 2);
        if (v > ridge) {
            float far[3] = {land[0] + 0.28f - 0.12f * (float)i, land[1] + 0.22f - 0.1f * (float)i, land[2] + 0.2f - 0.08f * (float)i};
            float near[3] = {far[0] * 0.8f, far[1] * 0.8f, far[2] * 0.8f};
            if (i == 2 || v <= 0.52f + 0.13f * (float)(i + 1) + 0.06f * sinf(u * (4.0f + (float)i) + (float)(seed % 97) + (float)i * 2 + 2))
                return mix(far, near, v);
        }
    }
    if (d < 0.07f)
        return 0xFFE6F4FFu;
    return mix(sky, low, v * 1.6f > 1 ? 1 : v * 1.6f);
}

// The mean of 2 x 2 points, for pictures with smooth edges (the screenshots).
static uint32_t smooth(unsigned seed, float w, float h, float x, float y, float step)
{
    uint32_t sum[3] = {0};
    for (int i = 0; i < 4; i++) {
        uint32_t p = scene(seed, w, h, x + (i % 2 ? step : -step) / 4, y + (i / 2 ? step : -step) / 4);
        for (int c = 0; c < 3; c++)
            sum[c] += p >> (8 * c) & 255;
    }
    return 0xFF000000u | sum[2] / 4 << 16 | sum[1] / 4 << 8 | sum[0] / 4;
}

static void paint(LoadDone *done, const LoadJob *job, const Photo *p)
{
    ImgInfo info = {.type = IMG_JPEG, .w = p->w, .h = p->h};
    ImgRequest r = job->request;
    bool fine = getenv("KAI_SHOTS") != NULL;
    int side = fine ? THUMB_SIDE : 120;
    if (job->kind == LOAD_THUMB)
        r = (ImgRequest){.max_w = side, .max_h = side, .cover = true};
    ImgPlan plan;
    if (!imgPlan(&info, &r, &plan)) {
        done->error = IMG_ERR_DAMAGED;
        return;
    }
    int step = fine || job->kind == LOAD_THUMB ? 1 : 1 + plan.out_w / 900;  // Big ones, coarser: the preview's speed.
    plan.out_w = (plan.out_w + step - 1) / step, plan.out_h = (plan.out_h + step - 1) / step;
    done->px = (ImgPixels){malloc((size_t)plan.out_w * (size_t)plan.out_h * 4), plan.out_w, plan.out_h, plan.x, plan.y, plan.w, plan.h};
    float uw = (float)p->w, uh = (float)p->h;
    if (orientSwaps(p->orientation))
        uw = (float)p->h, uh = (float)p->w;
    for (int y = 0; y < plan.out_h; y++)
        for (int x = 0; x < plan.out_w; x++) {
            float ux, uy;
            orientToUpright(p->orientation, (float)p->w, (float)p->h,
                            (float)plan.x + ((float)x + 0.5f) * (float)plan.w / (float)plan.out_w,
                            (float)plan.y + ((float)y + 0.5f) * (float)plan.h / (float)plan.out_h, &ux, &uy);
            float step = (float)plan.w / (float)plan.out_w;
            done->px.px[y * plan.out_w + x] = fine ? smooth(hashOf(job->path), uw, uh, ux, uy, step)
                                                   : scene(hashOf(job->path), uw, uh, ux, uy);
        }
}

bool loadTake(LoadKind kind, LoadDone *out)
{
    for (int i = 0; i < JOBS && !g_stub_hold; i++) {
        if (!g_jobs[i].ticket || g_jobs[i].job.kind != kind)
            continue;
        const LoadJob *job = &g_jobs[i].job;
        long at = photoIndexFind(g_stub_index, job->path);
        memset(out, 0, sizeof(*out));
        out->kind = kind;
        out->ticket = g_jobs[i].ticket;
        out->key = job->key;
        out->ms = 214;
        g_jobs[i].ticket = 0;
        if (at < 0) {
            out->error = IMG_ERR_READ;
            return true;
        }
        const Photo *p = &g_stub_index->items[at];
        out->error = (ImgError)p->error;
        out->info = (ImgInfo){.type = (ImgType)p->type, .w = p->w, .h = p->h};
        if (p->error == IMG_OK || (g_stub_cut && kind == LOAD_VIEW && p->w > 0)) {
            paint(out, job, p);
            out->from_exif = p->error != IMG_OK;
        }
        if (g_stub_exif && kind == LOAD_VIEW) {
            out->has_exif = true;
            out->exif = (ExifInfo){.orientation = p->orientation, .make = "Mizu Cams", .model = "Pebble 7 Pro",
                                   .lens = "Pebble 24mm f/1.8", .exposure = 0.004, .f_number = 1.8, .iso = 400,
                                   .focal_mm = 6.7, .has_gps = true, .latitude = -4.6, .longitude = 12.25};
        }
        return true;
    }
    return false;
}

// The scanner.
ScanMemory g_stub_memory;  // What the album service "said" in the last scan.

void photoScanMemory(ScanMemory *out)
{
    *out = g_stub_memory;
}

bool photoScanStart(const char *root, const char *captures, bool memory, bool network, const PhotoIndex *old)
{
    (void)root, (void)captures, (void)memory, (void)network, (void)old;
    g_stub_calls++;
    if (g_scanning)
        return false;
    g_scanning = true;
    return true;
}

bool photoScanBusy(size_t *found)
{
    if (found)
        *found = g_stub_scan.count ? g_stub_scan.count / 2 : 37;
    return g_scanning && !g_stub_scan_ready;
}

bool photoScanTake(PhotoIndex *out, bool *ok)
{
    if (!g_scanning || !g_stub_scan_ready)
        return false;
    g_scanning = g_stub_scan_ready = false;
    *out = g_stub_scan;
    *ok = g_stub_scan_ok;
    memset(&g_stub_scan, 0, sizeof(g_stub_scan));
    return true;
}

void photoScanStop(void)
{
    g_scanning = false;
}

// The thumbnails' cache.
void thumbStoreOpen(const char *folder, uint64_t limit) { (void)folder, (void)limit; }
void thumbStoreClose(void) {}
void thumbStoreSetLimit(uint64_t limit) { (void)limit; }
void thumbStoreClear(void) { g_stub_calls++; }
int g_stub_thumbs_dropped;
void thumbStoreDrop(uint64_t key) { (void)key; g_stub_thumbs_dropped++; }
bool thumbStoreSize(uint64_t *bytes, size_t *count)
{
    *bytes = 45 * 1024 * 1024 + 300000;
    *count = 1312;
    return true;
}

// Languages: only English (the preview loads another through KAI_LANG_FILE).
int languagesFind(const char *folder) { (void)folder; return 1; }
int languagesCount(void) { return 2; }
const char *languageId(int index) { return index ? "es" : "en"; }
const char *languageName(int index) { return index ? "Espa\xC3\xB1ol (Latinoam\xC3\xA9rica)" : "English"; }
int languageIndex(const char *id) { return strcmp(id, "es") == 0; }
bool languageUse(const char *id) { (void)id; return true; }

// The update check: what Settings > About shows is set by the preview.
UpdateStatus g_stub_update;

void updateFetchInit(const char *nro_path)
{
    memset(&g_stub_update, 0, sizeof(g_stub_update));
    g_stub_update.place = updatePlaceOf(nro_path);
}

bool updateFetchCheck(void)
{
    g_stub_calls++;
    g_stub_update.state = UPDATE_CHECKING;
    g_stub_update.serial++;
    return true;
}

bool updateFetchInstall(void)
{
    g_stub_calls++;
    g_stub_update.state = UPDATE_DOWNLOADING;
    g_stub_update.serial++;
    return true;
}

void updateFetchStatus(UpdateStatus *out) { *out = g_stub_update; }
void updateFetchExit(void) {}
