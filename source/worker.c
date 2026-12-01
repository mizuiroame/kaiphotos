#include "worker.h"

#ifdef __SWITCH__

#define STACK_SIZE 0x80000
#define PRIORITY 0x2E  // Below the screen's.

static void entry(void *arg)
{
    Worker *w = arg;
    w->run(w->arg);
}

bool workerStart(Worker *w, void (*run)(void *), void *arg)
{
    w->run = run;
    w->arg = arg;
    if (R_FAILED(threadCreate(&w->thread, entry, w, NULL, STACK_SIZE, PRIORITY, -2)))
        return false;
    if (R_FAILED(threadStart(&w->thread))) {
        threadClose(&w->thread);
        return false;
    }
    return true;
}

void workerJoin(Worker *w)
{
    threadWaitForExit(&w->thread);
    threadClose(&w->thread);
}

#else

static void *entry(void *arg)
{
    Worker *w = arg;
    w->run(w->arg);
    return NULL;
}

bool workerStart(Worker *w, void (*run)(void *), void *arg)
{
    w->run = run;
    w->arg = arg;
    return pthread_create(&w->thread, NULL, entry, w) == 0;
}

void workerJoin(Worker *w)
{
    pthread_join(w->thread, NULL);
}

#endif
