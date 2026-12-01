// The photos known: what each is and when it was taken, kept in one file so a
// start doesn't read every photo again. No GPS is kept. A damaged index, or one
// of another version or folder, is dropped and made again.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "img.h"

#define PHOTO_PATH_MAX 512
#define PHOTO_COUNT_MAX 100000
#define PHOTO_NO_DATE INT64_MIN

// Where a photo's date comes from.
typedef enum { DATE_NONE, DATE_EXIF, DATE_NAME, DATE_FILE } DateSource;

typedef struct {
    char *path;         // "sdmc:/photos/2024/a.jpg".
    int64_t size, mtime;
    int64_t taken;      // civil.h's seconds, PHOTO_NO_DATE without.
    int w, h;           // As stored; 0 if it can't be told.
    uint8_t orientation;
    uint8_t type;       // ImgType.
    uint8_t date_source;
    uint8_t error;      // ImgError: IMG_OK if it can be shown.
} Photo;

typedef struct {
    char root[PHOTO_PATH_MAX];  // The library's folder.
    Photo *items;               // By path.
    size_t count, capacity;
} PhotoIndex;

// Adds a copy of p (its path too). False when out of memory or room.
bool photoIndexAdd(PhotoIndex *index, const Photo *p);
void photoIndexSort(PhotoIndex *index);
// The photo at path, or -1.
long photoIndexFind(const PhotoIndex *index, const char *path);
void photoIndexFree(PhotoIndex *index);

// Reads a kept index into an empty one. False, left empty, if it's damaged.
bool photoIndexParse(PhotoIndex *index, const uint8_t *data, size_t size);
// The file's bytes; free them.
uint8_t *photoIndexWrite(const PhotoIndex *index, size_t *size);
// The sum at the file's end, of what's before it.
uint32_t photoIndexSum(const uint8_t *data, size_t size);

bool photoIndexLoad(PhotoIndex *index, const char *path);
bool photoIndexSave(const PhotoIndex *index, const char *path);

// The photo's upright size.
void photoUprightSize(const Photo *p, int *w, int *h);
// A number for a photo's file as it is now: another one once it changes.
uint64_t photoKey(const Photo *p);
// The file name in a path, and its folder ("sdmc:/photos/2024").
const char *photoName(const char *path);
void photoFolder(const char *path, char *out, size_t size);
