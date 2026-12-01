// The thumbnails on the screen: kept as textures, the least seen going first,
// and asked for as the grids show them. Only the thread that draws uses this.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "photoindex.h"

#define THUMBS_MAX 160          // Textures: about 80 MB.
#define THUMBS_PER_FRAME 2      // Sent to the GPU each frame.

typedef enum { THUMB_LOADING, THUMB_READY, THUMB_FAILED } ThumbState;

typedef struct {
    ThumbState state;
    unsigned texture;
    int w, h;              // The texture's size.
    uint64_t ready_ns;     // Since when it's there: it fades in.
} Thumb;

// The photo's thumbnail, seen this frame; asked for if it isn't there. priority: the closer
// to what's looked at, the higher.
Thumb thumbsGet(const Photo *p, int priority);
// Each frame, before drawing: takes what's done, and lets go of what's no longer seen.
void thumbsFrame(uint64_t now_ns);
// None are kept (the cache was cleared, the app ends).
void thumbsClear(void);
