#include "timeline.h"

#include <stdlib.h>
#include <string.h>

#include "civil.h"
#include "util.h"

#define DAY 86400

// What sorts a photo, so comparing doesn't reach into the index.
typedef struct {
    int64_t taken;
    const char *path;
    uint32_t photo;
} Key;

static int byPath(const Key *a, const Key *b)
{
    int c = strcmp(a->path, b->path);
    return c ? c : (a->photo > b->photo) - (a->photo < b->photo);
}

static int compareOldest(const void *pa, const void *pb)
{
    const Key *a = pa, *b = pb;
    bool na = a->taken == PHOTO_NO_DATE, nb = b->taken == PHOTO_NO_DATE;
    if (na != nb)
        return na ? 1 : -1;
    if (a->taken != b->taken)
        return a->taken < b->taken ? -1 : 1;
    return byPath(a, b);
}

static int compareNewest(const void *pa, const void *pb)
{
    const Key *a = pa, *b = pb;
    bool na = a->taken == PHOTO_NO_DATE, nb = b->taken == PHOTO_NO_DATE;
    if (na != nb)
        return na ? 1 : -1;
    if (a->taken != b->taken)
        return a->taken > b->taken ? -1 : 1;
    return byPath(a, b);
}

static int compareName(const void *pa, const void *pb)
{
    const Key *a = pa, *b = pb;
    int c = utilCompareNames(photoName(a->path), photoName(b->path));
    return c ? c : byPath(a, b);
}

int photoMonth(int64_t taken)
{
    if (taken == PHOTO_NO_DATE)
        return INT32_MIN;
    Civil c = civilFrom(taken);
    return c.year * 12 + c.month - 1;
}

// A number that is the same for photos of the same group.
static int64_t groupOf(int64_t taken, PhotoGroup group)
{
    if (group == GROUP_NONE)
        return 0;
    if (taken == PHOTO_NO_DATE)
        return INT64_MIN;
    if (group == GROUP_MONTH)
        return photoMonth(taken);
    return taken >= 0 ? taken / DAY : (taken - DAY + 1) / DAY;
}

static bool makeSections(PhotoList *list, const Key *keys, PhotoGroup group)
{
    size_t count = 0;
    for (size_t i = 0; i < list->count; i++)
        count += i == 0 || groupOf(keys[i].taken, group) != groupOf(keys[i - 1].taken, group);
    if (!count)
        return true;
    list->sections = malloc(count * sizeof(*list->sections));
    if (!list->sections)
        return false;
    for (size_t i = 0; i < list->count; i++) {
        if (i == 0 || groupOf(keys[i].taken, group) != groupOf(keys[i - 1].taken, group))
            list->sections[list->section_count++] = (PhotoSection){i, 0, keys[i].taken};
        list->sections[list->section_count - 1].count++;
    }
    return true;
}

bool photoListBuild(PhotoList *list, const PhotoIndex *index, PhotoOrder order, PhotoGroup group, PhotoFilter filter,
                    const void *arg)
{
    memset(list, 0, sizeof(*list));
    if (!index->count)
        return true;
    Key *keys = malloc(index->count * sizeof(*keys));
    if (!keys)
        return false;
    for (size_t i = 0; i < index->count; i++)
        if (!filter || filter(&index->items[i], arg))
            keys[list->count++] = (Key){index->items[i].taken, index->items[i].path, (uint32_t)i};
    qsort(keys, list->count, sizeof(*keys),
          order == ORDER_NAME ? compareName : order == ORDER_OLDEST ? compareOldest : compareNewest);
    list->photos = malloc((list->count ? list->count : 1) * sizeof(*list->photos));
    bool ok = list->photos && makeSections(list, keys, order == ORDER_NAME ? GROUP_NONE : group);
    for (size_t i = 0; ok && i < list->count; i++)
        list->photos[i] = keys[i].photo;
    free(keys);
    if (!ok)
        photoListFree(list);
    return ok;
}

void photoListFree(PhotoList *list)
{
    free(list->photos);
    free(list->sections);
    memset(list, 0, sizeof(*list));
}

size_t photoListSection(const PhotoList *list, size_t at)
{
    size_t lo = 0, hi = list->section_count;
    while (hi - lo > 1) {
        size_t mid = (lo + hi) / 2;
        if (list->sections[mid].first <= at)
            lo = mid;
        else
            hi = mid;
    }
    return lo;
}

static int monthAt(const PhotoList *list, const PhotoIndex *index, size_t at)
{
    return photoMonth(index->items[list->photos[at]].taken);
}

size_t photoListMonth(const PhotoList *list, const PhotoIndex *index, size_t at, int delta)
{
    if (!list->count)
        return 0;
    if (at >= list->count)
        at = list->count - 1;
    int month = monthAt(list, index, at);
    if (delta > 0) {
        size_t next = at;
        while (next < list->count && monthAt(list, index, next) == month)
            next++;
        return next < list->count ? next : list->count - 1;
    }
    size_t start = at;
    while (start > 0 && monthAt(list, index, start - 1) == month)
        start--;
    if (start < at || start == 0)
        return start;
    month = monthAt(list, index, start - 1);
    while (start > 0 && monthAt(list, index, start - 1) == month)
        start--;
    return start;
}

long photoListFind(const PhotoList *list, uint32_t photo)
{
    for (size_t i = 0; i < list->count; i++)
        if (list->photos[i] == photo)
            return (long)i;
    return -1;
}
