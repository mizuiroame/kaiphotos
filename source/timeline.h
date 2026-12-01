// Photos in order, in groups by day or month: what the grids show. A list of
// places in the index; it's made again when the index is.
#pragma once

#include "photoindex.h"

typedef enum { ORDER_NEWEST, ORDER_OLDEST, ORDER_NAME, ORDER_COUNT } PhotoOrder;
typedef enum { GROUP_MONTH, GROUP_DAY, GROUP_NONE, GROUP_COUNT } PhotoGroup;

typedef struct {
    size_t first, count;  // Of the list's photos.
    int64_t date;         // Its first photo's, PHOTO_NO_DATE for those without.
} PhotoSection;

typedef struct {
    uint32_t *photos;     // Places in the index.
    size_t count;
    PhotoSection *sections;
    size_t section_count;
} PhotoList;

// True for the photos to be in the list.
typedef bool (*PhotoFilter)(const Photo *p, const void *arg);

// Photos without a date go last, in their own group. filter NULL: all of them.
bool photoListBuild(PhotoList *list, const PhotoIndex *index, PhotoOrder order, PhotoGroup group, PhotoFilter filter,
                    const void *arg);
void photoListFree(PhotoList *list);
// The section of the photo at position at.
size_t photoListSection(const PhotoList *list, size_t at);
// The first photo of the month after (delta 1) or before (-1) the one at at is
// in, in the list's order; from inside a month, -1 goes to its start first.
size_t photoListMonth(const PhotoList *list, const PhotoIndex *index, size_t at, int delta);
// The place of the index's photo in the list, or -1.
long photoListFind(const PhotoList *list, uint32_t photo);
// Year * 12 + month (0 to 11), or INT32_MIN without a date.
int photoMonth(int64_t taken);
