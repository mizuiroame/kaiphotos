#include "slideshow.h"

#include <stdlib.h>
#include <string.h>

static uint64_t nextRandom(uint64_t *state)
{
    *state ^= *state << 13;
    *state ^= *state >> 7;
    *state ^= *state << 17;
    return *state;
}

// Fisher-Yates over all but the first.
static void shuffleRest(size_t *order, size_t count, uint64_t seed)
{
    uint64_t state = seed | 1;
    for (size_t i = count; i-- > 2;) {
        size_t j = 1 + (size_t)(nextRandom(&state) % i);
        size_t t = order[i];
        order[i] = order[j];
        order[j] = t;
    }
}

bool showStart(Slideshow *s, size_t count, size_t first, ShowOrder order, uint64_t seed, ShowFilter filter,
               const void *arg)
{
    showStop(s);
    s->order = count ? malloc(count * sizeof(*s->order)) : NULL;
    if (!s->order)
        return false;
    for (size_t i = 0; i < count; i++) {  // From first on, around.
        size_t position = (first + i) % count;
        if (!filter || filter(position, arg))
            s->order[s->count++] = position;
    }
    if (!s->count) {
        showStop(s);
        return false;
    }
    if (order == SHOW_SHUFFLED)
        shuffleRest(s->order, s->count, seed);
    s->running = true;
    return true;
}

void showStop(Slideshow *s)
{
    free(s->order);
    memset(s, 0, sizeof(*s));
}

size_t showPosition(const Slideshow *s)
{
    return s->count ? s->order[s->at] : 0;
}

size_t showNextPosition(const Slideshow *s)
{
    return s->count ? s->order[(s->at + 1) % s->count] : 0;
}

void showSeen(Slideshow *s, uint64_t now_ns)
{
    if (!s->shown_ns)
        s->shown_ns = now_ns ? now_ns : 1;
}

bool showDue(const Slideshow *s, uint64_t now_ns, int seconds)
{
    return s->running && s->shown_ns && now_ns >= s->shown_ns &&
           now_ns - s->shown_ns >= (uint64_t)seconds * 1000000000ull;
}

void showAdvance(Slideshow *s)
{
    if (s->count)
        s->at = (s->at + 1) % s->count;
    s->shown_ns = 0;
}
