// Background threads: below the screen's in priority on the console (as the
// other Kai apps' workers), with room on their stack for the decoders.
#pragma once

#include <stdbool.h>

#ifdef __SWITCH__
#include <switch.h>
#else
#include <pthread.h>
#endif

typedef struct {
#ifdef __SWITCH__
    Thread thread;
#else
    pthread_t thread;
#endif
    void (*run)(void *);
    void *arg;
} Worker;

// w stays in place until joined.
bool workerStart(Worker *w, void (*run)(void *), void *arg);
void workerJoin(Worker *w);
