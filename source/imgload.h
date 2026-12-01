// Reads and decodes photos on threads of its own: the screen asks, and takes
// what's done a frame or more later. The most wanted goes first; what's no
// longer wanted is cancelled, even half done. Between them the threads keep
// within a memory budget.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "exif.h"
#include "img.h"
#include "photoindex.h"

#define LOAD_THREADS 2                    // With the one that looks for photos, 3: the console has few.
#define LOAD_JOBS_MAX 96                  // Asked for and not taken yet.
#define LOAD_MEMORY_MAX (640ull << 20)    // What the decodes under way may take together.
#define THUMB_SIDE 360                    // A thumbnail's pixels: square, the photo's middle, not turned.
#define THUMB_QUALITY 85

typedef enum { LOAD_THUMB, LOAD_VIEW, LOAD_DETAIL } LoadKind;

typedef struct {
    LoadKind kind;
    uint64_t key;                // photoKey: the thumbnail's name in the cache.
    char path[PHOTO_PATH_MAX];
    ImgRequest request;          // Not a thumbnail's (its cancel isn't looked at).
    int priority;                // The highest first; of the same, the first asked for.
} LoadJob;

typedef struct {
    LoadKind kind;
    uint32_t ticket;
    uint64_t key;
    ImgError error;
    ImgPixels px;                // imgPixelsFree it. With an error, the EXIF thumbnail or nothing.
    bool from_exif;              // px is the small thumbnail kept in the photo's EXIF data.
    bool has_exif;
    ExifInfo exif;               // LOAD_VIEW's. Its GPS is here and nowhere else.
    ImgInfo info;
    uint32_t ms;                 // How long it took.
} LoadDone;

bool loadInit(void);
void loadExit(void);  // Cancels everything, and waits for the threads.

// 0 when there's no more room: ask again later.
uint32_t loadSubmit(const LoadJob *job);
// Nothing comes of it any more.
void loadCancel(uint32_t ticket);
// The next one done of a kind. False if there's none.
bool loadTake(LoadKind kind, LoadDone *out);
// Jobs waiting or under way.
int loadPending(void);
