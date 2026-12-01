#include "photoindex.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fileio.h"
#include "orient.h"

#define MAGIC "KPIX"
#define VERSION 1u
#define HEADER 14          // Magic, version, count, the root's length.
#define RECORD 38          // Besides the path: its length, three 64-bit numbers, w, h and four bytes.
#define FILE_MAX_BYTES (64u << 20)

bool photoIndexAdd(PhotoIndex *index, const Photo *p)
{
    if (index->count >= PHOTO_COUNT_MAX || strlen(p->path) >= PHOTO_PATH_MAX || !strchr(p->path, '/'))
        return false;
    if (index->count == index->capacity) {
        size_t capacity = index->capacity ? index->capacity * 2 : 64;
        Photo *items = realloc(index->items, capacity * sizeof(*items));
        if (!items)
            return false;
        index->items = items;
        index->capacity = capacity;
    }
    char *path = strdup(p->path);
    if (!path)
        return false;
    index->items[index->count] = *p;
    index->items[index->count++].path = path;
    return true;
}

static int comparePaths(const void *a, const void *b)
{
    return strcmp(((const Photo *)a)->path, ((const Photo *)b)->path);
}

void photoIndexSort(PhotoIndex *index)
{
    if (index->count)
        qsort(index->items, index->count, sizeof(*index->items), comparePaths);
}

long photoIndexFind(const PhotoIndex *index, const char *path)
{
    Photo key = {.path = (char *)path};
    const Photo *p = index->count ? bsearch(&key, index->items, index->count, sizeof(key), comparePaths) : NULL;
    return p ? (long)(p - index->items) : -1;
}

void photoIndexFree(PhotoIndex *index)
{
    for (size_t i = 0; i < index->count; i++)
        free(index->items[i].path);
    free(index->items);
    memset(index, 0, sizeof(*index));
}

// --- The file: little-endian, every number at a fixed size ---

typedef struct {
    const uint8_t *data;
    size_t size, at;
    bool bad;
} Reader;

static uint64_t take(Reader *r, int bytes)
{
    if (r->bad || r->size - r->at < (size_t)bytes) {
        r->bad = true;
        return 0;
    }
    uint64_t v = 0;
    for (int i = 0; i < bytes; i++)
        v |= (uint64_t)r->data[r->at + (size_t)i] << (8 * i);
    r->at += (size_t)bytes;
    return v;
}

static bool takeText(Reader *r, char *out, size_t size)
{
    size_t n = (size_t)take(r, 2);
    if (r->bad || n >= size || r->size - r->at < n || memchr(r->data + r->at, 0, n)) {
        r->bad = true;
        return false;
    }
    memcpy(out, r->data + r->at, n);
    out[n] = '\0';
    r->at += n;
    return true;
}

uint32_t photoIndexSum(const uint8_t *data, size_t size)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < size; i++)
        h = (h ^ data[i]) * 16777619u;
    return h;
}

static bool takePhoto(Reader *r, Photo *p, char *path)
{
    if (!takeText(r, path, PHOTO_PATH_MAX))
        return false;
    p->path = path;
    p->size = (int64_t)take(r, 8);
    p->mtime = (int64_t)take(r, 8);
    p->taken = (int64_t)take(r, 8);
    uint32_t w = (uint32_t)take(r, 4), h = (uint32_t)take(r, 4);
    p->orientation = (uint8_t)take(r, 1);
    p->type = (uint8_t)take(r, 1);
    p->date_source = (uint8_t)take(r, 1);
    p->error = (uint8_t)take(r, 1);
    p->w = (int)w;
    p->h = (int)h;
    return !r->bad && path[0] && w <= 0x7FFFFFFF && h <= 0x7FFFFFFF && p->orientation >= 1 && p->orientation <= 8 &&
           p->type < IMG_TYPE_COUNT && p->date_source <= DATE_FILE && p->error < IMG_ERROR_COUNT;
}

bool photoIndexParse(PhotoIndex *index, const uint8_t *data, size_t size)
{
    memset(index, 0, sizeof(*index));
    if (!data || size < HEADER + 4 || memcmp(data, MAGIC, 4) != 0)
        return false;
    Reader sum = {data, size, size - 4, false};
    if ((uint32_t)take(&sum, 4) != photoIndexSum(data, size - 4))
        return false;
    Reader r = {data, size - 4, 4, false};
    if (take(&r, 4) != VERSION)
        return false;
    size_t count = (size_t)take(&r, 4);
    bool ok = count <= PHOTO_COUNT_MAX && count <= r.size / RECORD && takeText(&r, index->root, sizeof(index->root));
    for (size_t i = 0; ok && i < count; i++) {
        char path[PHOTO_PATH_MAX];
        Photo p = {0};
        ok = takePhoto(&r, &p, path) && photoIndexAdd(index, &p);
        // In order, as it was written: what's looked for in it counts on that.
        ok = ok && (i == 0 || strcmp(index->items[i - 1].path, index->items[i].path) < 0);
    }
    if (!ok || r.at != r.size) {
        photoIndexFree(index);
        return false;
    }
    return true;
}

static void put(uint8_t **p, uint64_t v, int bytes)
{
    for (int i = 0; i < bytes; i++)
        *(*p)++ = (uint8_t)(v >> (8 * i));
}

static void putText(uint8_t **p, const char *text)
{
    size_t n = strlen(text);
    put(p, n, 2);
    memcpy(*p, text, n);
    *p += n;
}

uint8_t *photoIndexWrite(const PhotoIndex *index, size_t *size)
{
    size_t total = HEADER + strlen(index->root) + 4;
    for (size_t i = 0; i < index->count; i++)
        total += RECORD + strlen(index->items[i].path);
    uint8_t *data = malloc(total), *p = data;
    if (!data)
        return NULL;
    memcpy(p, MAGIC, 4);
    p += 4;
    put(&p, VERSION, 4);
    put(&p, index->count, 4);
    putText(&p, index->root);
    for (size_t i = 0; i < index->count; i++) {
        const Photo *o = &index->items[i];
        putText(&p, o->path);
        put(&p, (uint64_t)o->size, 8);
        put(&p, (uint64_t)o->mtime, 8);
        put(&p, (uint64_t)o->taken, 8);
        put(&p, (uint32_t)o->w, 4);
        put(&p, (uint32_t)o->h, 4);
        *p++ = o->orientation;
        *p++ = o->type;
        *p++ = o->date_source;
        *p++ = o->error;
    }
    put(&p, photoIndexSum(data, (size_t)(p - data)), 4);
    *size = (size_t)(p - data);
    return data;
}

bool photoIndexLoad(PhotoIndex *index, const char *path)
{
    memset(index, 0, sizeof(*index));
    fileRecover(path);
    size_t size;
    FileError error;
    uint8_t *data = fileRead(path, FILE_MAX_BYTES, &size, &error);
    bool ok = data && photoIndexParse(index, data, size);
    free(data);
    return ok;
}

bool photoIndexSave(const PhotoIndex *index, const char *path)
{
    size_t size;
    uint8_t *data = photoIndexWrite(index, &size);
    bool ok = data && fileWriteSafe(path, data, size);
    free(data);
    return ok;
}

// --- About a photo ---

void photoUprightSize(const Photo *p, int *w, int *h)
{
    bool swap = orientSwaps(p->orientation);
    *w = swap ? p->h : p->w;
    *h = swap ? p->w : p->h;
}

uint64_t photoKey(const Photo *p)
{
    uint64_t h = 14695981039346656037ull;
    for (const char *c = p->path; *c; c++)
        h = (h ^ (uint8_t)*c) * 1099511628211ull;
    h = (h ^ (uint64_t)p->size) * 1099511628211ull;
    h = (h ^ (uint64_t)p->mtime) * 1099511628211ull;
    return h;
}

const char *photoName(const char *path)
{
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

void photoFolder(const char *path, char *out, size_t size)
{
    const char *slash = strrchr(path, '/');
    snprintf(out, size, "%.*s", slash ? (int)(slash - path) : 0, path);
}
