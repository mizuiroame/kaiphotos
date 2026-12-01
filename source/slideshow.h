// The slideshow: which photo comes next, and when. Pure logic.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SHOW_FADE_NS 700000000ull

typedef enum { SHOW_IN_ORDER, SHOW_SHUFFLED, SHOW_ORDER_COUNT } ShowOrder;
typedef enum { SHOW_FADE, SHOW_CUT, SHOW_TRANSITION_COUNT } ShowTransition;

typedef struct {
    bool running;
    size_t *order;        // Positions of the photos it goes through,
    size_t count, at;     // and where it is.
    uint64_t shown_ns;    // Since when the photo is seen; 0 until it is.
} Slideshow;

// True for the positions to be shown.
typedef bool (*ShowFilter)(size_t position, const void *arg);

// Starts at position first (or the next one shown) of count. False if there's nothing to show.
bool showStart(Slideshow *s, size_t count, size_t first, ShowOrder order, uint64_t seed, ShowFilter filter,
               const void *arg);
void showStop(Slideshow *s);
size_t showPosition(const Slideshow *s);
// The photo after this one, for loading it early.
size_t showNextPosition(const Slideshow *s);
// The photo is on the screen: its time starts. Before that it doesn't run.
void showSeen(Slideshow *s, uint64_t now_ns);
// True when it's time for the next one.
bool showDue(const Slideshow *s, uint64_t now_ns, int seconds);
void showAdvance(Slideshow *s);
