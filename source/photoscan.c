#include "photoscan.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "capture.h"
#include "civil.h"
#include "exif.h"
#include "fileio.h"
#include "orient.h"
#include "worker.h"

#define START_BYTES (256u << 10)   // Enough for nearly every photo's headers;
#define MORE_BYTES (8u << 20)      // the rest, with this.
#define FIRST_DATE 631152000       // 1990: file dates before it are a clock that wasn't set.

typedef struct {
    const PhotoIndex *old;
    PhotoIndex *out;
    const volatile bool *cancel;
    volatile size_t *found;
    const char *root;
    bool top;       // The card itself is the library: the console's own folder is left out.
    bool captures;  // The console's Album (capture.h).
} Scan;

bool photoScanName(const char *name)
{
    static const char *const ENDS[] = {"jpg", "jpeg", "jpe", "png", "webp", "gif", "heic", "heif", "avif"};
    const char *dot = strrchr(name, '.');
    if (name[0] == '.' || !dot)
        return false;
    for (size_t i = 0; i < sizeof(ENDS) / sizeof(ENDS[0]); i++)
        if (strcasecmp(dot + 1, ENDS[i]) == 0)
            return true;
    return false;
}

static void setDate(Photo *p, const ExifInfo *exif, bool capture)
{
    // A capture's name says when it was taken, to the second.
    if (capture && captureDateFromName(photoName(p->path), &p->taken)) {
        p->date_source = DATE_NAME;
    } else if (exif->has_taken) {
        p->taken = exif->taken;
        p->date_source = DATE_EXIF;
    } else if (civilFromName(photoName(p->path), &p->taken)) {
        p->date_source = DATE_NAME;
    } else if (p->mtime >= FIRST_DATE) {
        p->taken = p->mtime;
        p->date_source = DATE_FILE;
    } else {
        p->taken = PHOTO_NO_DATE;
        p->date_source = DATE_NONE;
    }
}

// A capture is read as a photo, its date from its name first.
static bool readBytes(Photo *p, const uint8_t *data, size_t size, bool whole, bool capture)
{
    ImgInfo info;
    ImgError error = imgProbe(data, size, &info);
    if (error == IMG_ERR_DAMAGED && !whole)
        return false;
    ExifInfo exif = {.orientation = 1};
    if (info.exif_size)
        exifParse(data + info.exif_offset, info.exif_size, &exif);
    ImgRequest request = {.max_w = 1920, .max_h = 1080};
    uint64_t peak;
    if (error == IMG_OK)
        error = imgCheckLimits(&info, &request, &peak);
    p->w = error == IMG_OK || error == IMG_ERR_TOO_BIG ? info.w : 0;
    p->h = p->w ? info.h : 0;
    p->type = (uint8_t)info.type;
    p->error = (uint8_t)error;
    p->orientation = (uint8_t)orientClean(exif.orientation);
    setDate(p, &exif, capture);
    return true;
}

bool photoScanRead(Photo *p, const uint8_t *data, size_t size, bool whole)
{
    return readBytes(p, data, size, whole, false);
}

// A photo's file, read for what it is. One that can't be read stays, marked so.
static void readPhoto(Photo *p, bool capture)
{
    static const size_t SIZES[] = {START_BYTES, MORE_BYTES};
    for (int i = 0; i < 2; i++) {
        size_t size;
        uint64_t total;
        uint8_t *data = fileReadStart(p->path, SIZES[i], &size, &total);
        bool last = i == 1 || size >= total;
        bool done = data && readBytes(p, data, size, last, capture);
        bool unread = !data;
        free(data);
        if (done)
            return;
        if (unread)
            break;
    }
    ExifInfo none = {.orientation = 1};
    p->w = p->h = 0;
    p->orientation = 1;
    p->type = IMG_UNKNOWN;
    p->error = IMG_ERR_READ;
    setDate(p, &none, capture);
}

static void addPhoto(Scan *s, char *path, const struct stat *st)
{
    Photo p = {.path = path, .size = (int64_t)st->st_size, .mtime = (int64_t)st->st_mtime};
    long known = photoIndexFind(s->old, path);
    if (known >= 0 && s->old->items[known].size == p.size && s->old->items[known].mtime == p.mtime &&
        s->old->items[known].error != IMG_ERR_READ) {
        Photo same = s->old->items[known];
        same.path = path;
        photoIndexAdd(s->out, &same);
    } else {
        readPhoto(&p, s->captures);
        photoIndexAdd(s->out, &p);
    }
    __atomic_store_n(s->found, s->out->count, __ATOMIC_RELAXED);
}

static bool scanFolder(Scan *s, const char *folder, int depth)
{
    DIR *dir = opendir(s->top && depth == 0 ? s->root : folder);  // The card's top needs its slash ("sdmc:/").
    if (!dir)
        return false;
    char *path = malloc(PHOTO_PATH_MAX);
    struct dirent *entry;
    while (path && !__atomic_load_n(s->cancel, __ATOMIC_RELAXED) && (entry = readdir(dir)) != NULL) {
        const char *name = entry->d_name;
        if (name[0] == '.' || (s->top && depth == 0 && strcasecmp(name, "Nintendo") == 0))
            continue;
        int n = snprintf(path, PHOTO_PATH_MAX, "%s/%s", folder, name);
        struct stat st;
        if (n <= 0 || n >= PHOTO_PATH_MAX)
            continue;
        bool photo = photoScanName(name);
        if (!photo && strchr(name, '.') && strrchr(name, '.') != name && entry->d_type == DT_REG)
            continue;  // Another kind of file: not even asked about.
        if (stat(path, &st) != 0)
            continue;
        if (S_ISDIR(st.st_mode)) {
            if (depth + 1 < SCAN_DEPTH_MAX)
                scanFolder(s, path, depth + 1);
        } else if (photo && S_ISREG(st.st_mode)) {
            addPhoto(s, path, &st);
        }
    }
    free(path);
    closedir(dir);
    return true;
}

// A file found twice (the captures' folder within the library's) is kept once.
static void dropTwins(PhotoIndex *index)
{
    size_t kept = 0;
    for (size_t i = 0; i < index->count; i++) {
        if (kept && strcmp(index->items[kept - 1].path, index->items[i].path) == 0) {
            free(index->items[i].path);
            continue;
        }
        index->items[kept++] = index->items[i];
    }
    index->count = kept;
}

// The 16 digits of the microSD's captures' names (wherever they were found:
// in the Album, or copied into the library), sorted, to leave out the
// console's memory's copies of them. NULL if out of memory.
static char (*sdStamps(const PhotoIndex *index, size_t *count))[CAPS_MEM_STAMP]
{
    char(*stamps)[CAPS_MEM_STAMP] = malloc((index->count + 1) * sizeof(*stamps));
    int64_t unused;
    *count = 0;
    for (size_t i = 0; stamps && i < index->count; i++) {
        const char *name = photoName(index->items[i].path);
        if (!capsMemIsPath(index->items[i].path) && captureDateFromName(name, &unused)) {
            memcpy(stamps[*count], name, CAPS_MEM_STAMP - 1);
            stamps[(*count)++][CAPS_MEM_STAMP - 1] = '\0';
        }
    }
    if (stamps)
        qsort(stamps, *count, sizeof(*stamps), (int (*)(const void *, const void *))strcmp);
    return stamps;
}

// Those listed in the console's memory, after the microSD's captures.
static void scanMemory(Scan *s, ScanMemory *report)
{
    CapsMemEntry *list;
    size_t count, known;
    report->status = capsMemList(&list, &count, &report->result);
    report->listed = count;
    char(*stamps)[CAPS_MEM_STAMP] = report->status == CAPS_MEM_OK ? sdStamps(s->out, &known) : NULL;
    char *path = malloc(PHOTO_PATH_MAX);
    for (size_t i = 0; stamps && path && i < count && !__atomic_load_n(s->cancel, __ATOMIC_RELAXED); i++) {
        char stamp[CAPS_MEM_STAMP];
        capsMemStamp(&list[i], stamp);
        if (bsearch(stamp, stamps, known, sizeof(*stamps), (int (*)(const void *, const void *))strcmp) ||
            !capsMemPath(&list[i], path, PHOTO_PATH_MAX))
            continue;
        struct stat st = {.st_size = (off_t)list[i].size};
        addPhoto(s, path, &st);
        report->added++;
    }
    free(path);
    free(stamps);
    free(list);
}

// --- The network folder ---

static ScanLister g_lister;

void photoScanSetLister(ScanLister lister)
{
    __atomic_store_n(&g_lister, lister, __ATOMIC_RELEASE);
}

// A listed entry's location under folder ("dav:" for the top). False if too long or not a name to use.
static bool netPath(const char *folder, const DavEntry *e, char *out)
{
    if (e->name[0] == '.' || !e->name[0] || strchr(e->name, '/'))
        return false;
    int n = snprintf(out, PHOTO_PATH_MAX, "%s/%s", folder, e->name);
    return n > 0 && n < PHOTO_PATH_MAX;
}

// folder: "dav:" for the top, "dav:/Trips" below. False if it couldn't be listed (why says why).
static bool scanNetFolder(Scan *s, ScanLister list, const char *folder, int depth, ScanNetwork *report)
{
    DavEntry *entries;
    size_t count;
    char why[SCAN_WHY_MAX];
    if (!list(depth ? folder : DAV_ROOT, &entries, &count, why, sizeof(why))) {
        if (!depth)
            snprintf(report->why, sizeof(report->why), "%s", why);
        return false;
    }
    char *path = malloc(PHOTO_PATH_MAX);
    for (size_t i = 0; path && i < count && !__atomic_load_n(s->cancel, __ATOMIC_RELAXED); i++) {
        const DavEntry *e = &entries[i];
        if (!netPath(folder, e, path))
            continue;
        if (e->is_dir && depth + 1 < SCAN_DEPTH_MAX) {
            scanNetFolder(s, list, path, depth + 1, report);
        } else if (!e->is_dir && photoScanName(e->name) && e->size != 0) {
            struct stat st = {.st_size = (off_t)(e->size > 0 ? e->size : 0), .st_mtime = (time_t)e->modified};
            addPhoto(s, path, &st);
            report->added++;
        }
    }
    free(path);
    free(entries);
    return true;
}

// The network folder's photos the old index had, kept while it doesn't answer.
static void keepNetPhotos(Scan *s, ScanNetwork *report)
{
    for (size_t i = 0; i < s->old->count; i++) {
        if (strncmp(s->old->items[i].path, DAV_PREFIX, sizeof(DAV_PREFIX) - 1) == 0 &&
            photoIndexAdd(s->out, &s->old->items[i]))
            report->kept++;
    }
}

static void scanNetwork(Scan *s, ScanNetwork *report)
{
    ScanLister list = __atomic_load_n(&g_lister, __ATOMIC_ACQUIRE);
    report->asked = true;
    report->ok = list && scanNetFolder(s, list, "dav:", 0, report);
    if (!report->ok)
        keepNetPhotos(s, report);
}

bool photoScanRunWith(const char *root, const char *captures, bool memory, bool network, const PhotoIndex *old,
                      PhotoIndex *out, const volatile bool *cancel, volatile size_t *found, ScanMemory *report,
                      ScanNetwork *net_report)
{
    ScanNetwork net_unused;
    net_report = net_report ? net_report : &net_unused;
    memset(net_report, 0, sizeof(*net_report));
    char folder[PHOTO_PATH_MAX];
    size_t n = strlen(root);
    ScanMemory unused;
    report = report ? report : &unused;
    memset(report, 0, sizeof(*report));
    memset(out, 0, sizeof(*out));
    __atomic_store_n(found, (size_t)0, __ATOMIC_RELAXED);
    if (!n || n >= sizeof(folder))
        return false;
    memcpy(folder, root, n + 1);
    while (n > 1 && folder[n - 1] == '/')
        folder[--n] = '\0';
    snprintf(out->root, sizeof(out->root), "%s", root);
    Scan scan = {old, out, cancel, found, root, folder[n - 1] == ':', false};
    bool ok = scanFolder(&scan, folder, 0);
    if (ok && captures && captures[0]) {  // Missing or unreadable: no captures, the library still counts.
        Scan beside = {old, out, cancel, found, captures, false, true};
        scanFolder(&beside, captures, 0);
    }
    if (ok && memory) {
        Scan inside = {old, out, cancel, found, CAPS_MEM_ROOT, false, true};
        scanMemory(&inside, report);
    }
    if (ok && network) {
        Scan far = {old, out, cancel, found, DAV_ROOT, false, false};
        scanNetwork(&far, net_report);
    }
    photoIndexSort(out);
    dropTwins(out);
    if (!ok || __atomic_load_n(cancel, __ATOMIC_RELAXED)) {
        photoIndexFree(out);
        return false;
    }
    return true;
}

bool photoScanRun(const char *root, const char *captures, const PhotoIndex *old, PhotoIndex *out,
                  const volatile bool *cancel, volatile size_t *found)
{
    return photoScanRunWith(root, captures, false, false, old, out, cancel, found, NULL, NULL);
}

// --- The thread ---

static struct {
    Worker worker;
    bool started;
    volatile bool done, cancel;
    volatile size_t found;
    char root[PHOTO_PATH_MAX], captures[PHOTO_PATH_MAX];
    bool memory, network;
    ScanMemory report, last_report;
    ScanNetwork net_report, last_net_report;
    PhotoIndex old, out;
    bool ok;
} g_scan;

static void scanThread(void *unused)
{
    (void)unused;
    g_scan.ok = photoScanRunWith(g_scan.root, g_scan.captures, g_scan.memory, g_scan.network, &g_scan.old, &g_scan.out,
                                 &g_scan.cancel, &g_scan.found, &g_scan.report, &g_scan.net_report);
    __atomic_store_n(&g_scan.done, true, __ATOMIC_RELEASE);
}

static bool copyIndex(const PhotoIndex *from, PhotoIndex *to)
{
    memset(to, 0, sizeof(*to));
    for (size_t i = 0; i < from->count; i++)
        if (!photoIndexAdd(to, &from->items[i]))
            return false;
    return true;
}

bool photoScanStart(const char *root, const char *captures, bool memory, bool network, const PhotoIndex *old)
{
    size_t room = sizeof(g_scan.root);
    if (g_scan.started || strlen(root) >= room || (captures && strlen(captures) >= room))
        return false;
    ScanMemory last = g_scan.last_report;
    ScanNetwork last_net = g_scan.last_net_report;
    memset(&g_scan, 0, sizeof(g_scan));
    g_scan.last_report = last;
    g_scan.last_net_report = last_net;
    g_scan.memory = memory;
    g_scan.network = network;
    snprintf(g_scan.root, sizeof(g_scan.root), "%s", root);
    snprintf(g_scan.captures, sizeof(g_scan.captures), "%s", captures ? captures : "");
    if (strcmp(old->root, root) == 0 && !copyIndex(old, &g_scan.old))
        photoIndexFree(&g_scan.old);  // Read again, then.
    g_scan.started = workerStart(&g_scan.worker, scanThread, NULL);
    if (!g_scan.started)
        photoIndexFree(&g_scan.old);
    return g_scan.started;
}

bool photoScanBusy(size_t *found)
{
    if (found)
        *found = __atomic_load_n(&g_scan.found, __ATOMIC_RELAXED);
    return g_scan.started && !__atomic_load_n(&g_scan.done, __ATOMIC_ACQUIRE);
}

bool photoScanTake(PhotoIndex *out, bool *ok)
{
    if (!g_scan.started || !__atomic_load_n(&g_scan.done, __ATOMIC_ACQUIRE))
        return false;
    workerJoin(&g_scan.worker);
    g_scan.started = false;
    photoIndexFree(&g_scan.old);
    *out = g_scan.out;
    *ok = g_scan.ok;
    g_scan.last_report = g_scan.report;
    g_scan.last_net_report = g_scan.net_report;
    memset(&g_scan.out, 0, sizeof(g_scan.out));
    return true;
}

void photoScanMemory(ScanMemory *out)
{
    *out = g_scan.last_report;
}

void photoScanNetwork(ScanNetwork *out)
{
    *out = g_scan.last_net_report;
}

void photoScanStop(void)
{
    __atomic_store_n(&g_scan.cancel, true, __ATOMIC_RELAXED);
    if (g_scan.started)
        workerJoin(&g_scan.worker);
    g_scan.started = false;
    photoIndexFree(&g_scan.old);
    photoIndexFree(&g_scan.out);
}
