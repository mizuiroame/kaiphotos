#include "album.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "capture.h"
#include "util.h"

// The index is by path, but a folder's photos needn't be together ("a/b.jpg",
// "a/c/d.jpg", "a/e.jpg"): the folder of the last photo is tried first, then all.
static Album *albumFor(AlbumList *list, size_t *capacity, const char *path, size_t length)
{
    for (size_t i = list->count; i-- > 0;)
        if (strncmp(list->items[i].path, path, length) == 0 && list->items[i].path[length] == '\0')
            return &list->items[i];
    if (list->count == *capacity) {
        size_t bigger = *capacity ? *capacity * 2 : 16;
        Album *items = realloc(list->items, bigger * sizeof(*items));
        if (!items)
            return NULL;
        list->items = items;
        *capacity = bigger;
    }
    Album *a = &list->items[list->count++];
    memset(a, 0, sizeof(*a));
    memcpy(a->path, path, length);
    a->newest = PHOTO_NO_DATE;
    return a;
}

static void addTo(Album *a, const Photo *p, uint32_t place)
{
    bool shown = p->error == IMG_OK, first = a->count++ == 0;
    // Its cover is the newest photo that can be shown.
    if (first || (shown && !a->cover_shown) || (shown == a->cover_shown && p->taken > a->cover_taken)) {
        a->cover = place;
        a->cover_shown = shown;
        a->cover_taken = p->taken;
    }
    if (first || p->taken > a->newest)
        a->newest = p->taken;
}

// The names are set once the list no longer moves.
static void setNames(AlbumList *list)
{
    for (size_t i = 0; i < list->count; i++)
        list->items[i].name = photoName(list->items[i].path);
}

static int compareNewest(const void *pa, const void *pb)
{
    const Album *a = pa, *b = pb;
    if (a->newest != b->newest)
        return a->newest > b->newest ? -1 : 1;
    return strcmp(a->path, b->path);
}

static int compareNames(const void *pa, const void *pb)
{
    const Album *a = pa, *b = pb;
    int c = utilCompareNames(photoName(a->path), photoName(b->path));
    return c ? c : strcmp(a->path, b->path);
}

// The captures' album, first of all: room for it is made at the list's start.
static bool addCaptures(AlbumList *list, size_t *capacity, const PhotoIndex *index)
{
    Album captures = {.newest = PHOTO_NO_DATE};
    snprintf(captures.path, sizeof(captures.path), "%s", CAPTURE_ROOT);
    for (size_t i = 0; i < index->count; i++)
        if (captureIsPath(index->items[i].path))
            addTo(&captures, &index->items[i], (uint32_t)i);
    if (!captures.count)
        return true;
    if (!albumFor(list, capacity, CAPTURE_ROOT, sizeof(CAPTURE_ROOT) - 1))
        return false;
    memmove(list->items + 1, list->items, (list->count - 1) * sizeof(*list->items));
    list->items[0] = captures;
    return true;
}

bool albumListBuild(AlbumList *list, const PhotoIndex *index, bool captures)
{
    memset(list, 0, sizeof(*list));
    size_t capacity = 0;
    for (size_t i = 0; i < index->count; i++) {
        const Photo *p = &index->items[i];
        if (captureIsPath(p->path))
            continue;  // In their own album.
        Album *a = albumFor(list, &capacity, p->path, (size_t)(photoName(p->path) - p->path) - 1);
        if (!a) {
            albumListFree(list);
            return false;
        }
        addTo(a, p, (uint32_t)i);
    }
    if (list->count)
        qsort(list->items, list->count, sizeof(*list->items), compareNewest);
    if (captures && !addCaptures(list, &capacity, index)) {
        albumListFree(list);
        return false;
    }
    setNames(list);
    return true;
}

// folder without the slashes at its end.
static size_t cleanLength(const char *folder)
{
    size_t n = strlen(folder);
    while (n > 0 && folder[n - 1] == '/')
        n--;
    return n;
}

bool albumListInside(AlbumList *list, const PhotoIndex *index, const char *folder)
{
    memset(list, 0, sizeof(*list));
    size_t capacity = 0, n = cleanLength(folder);
    for (size_t i = 0; i < index->count; i++) {
        const Photo *p = &index->items[i];
        if (strncmp(p->path, folder, n) != 0 || p->path[n] != '/' || captureIsPath(p->path))
            continue;
        const char *slash = strchr(p->path + n + 1, '/');
        if (!slash)
            continue;  // Right in it.
        Album *a = albumFor(list, &capacity, p->path, (size_t)(slash - p->path));
        if (!a) {
            albumListFree(list);
            return false;
        }
        addTo(a, p, (uint32_t)i);
    }
    if (list->count)
        qsort(list->items, list->count, sizeof(*list->items), compareNames);
    setNames(list);
    return true;
}

void albumListFree(AlbumList *list)
{
    free(list->items);
    memset(list, 0, sizeof(*list));
}

bool albumHas(const Photo *p, const void *arg)
{
    const char *folder = arg;
    if (captureIsRoot(folder))
        return captureIsPath(p->path);  // The captures' album: all of them, at any depth.
    size_t n = cleanLength(folder);
    return !captureIsPath(p->path) && strncmp(p->path, folder, n) == 0 && p->path[n] == '/' &&
           !strchr(p->path + n + 1, '/');
}

bool folderInside(const char *folder, const char *root)
{
    size_t n = cleanLength(root);
    return strncmp(folder, root, n) == 0 && (folder[n] == '\0' || folder[n] == '/');
}

bool folderUp(char *folder, const char *root)
{
    size_t n = cleanLength(folder);
    folder[n] = '\0';
    if (!folderInside(folder, root) || n <= cleanLength(root))
        return false;
    char *slash = strrchr(folder, '/');
    if (!slash)
        return false;
    *slash = '\0';
    return true;
}
