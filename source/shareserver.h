// Share on the local network: a small HTTP server on its own thread, only
// while + > Copy and share > Share on the local network's page is open. It
// answers GET and HEAD of the page listing the photos shared and of each of
// them (httpserve.h), and nothing else: nothing can be sent to the console.
//
// Built only with KAI_SHARE (make KAI_SHARE=1): it listens on a socket (bind,
// listen, accept) and asks the console its address (gethostid, nifm), calls
// no other Kai app makes on the console, not yet tried on one.
#pragma once

#include <stdbool.h>
#include <stddef.h>

#define SHARE_ADDRESS_MAX 64
#define SHARE_WHY_MAX 160
#define SHARE_PORT_TRIES 10  // HTTP_PORT, and the next ones if it's taken.

typedef struct {
    bool running;
    int port;
    char address[SHARE_ADDRESS_MAX];  // "http://192.168.1.5:8080/"
    size_t count;                     // Photos shared.
    unsigned served;                  // Photos sent to a browser.
    char why[SHARE_WHY_MAX];          // Why it stopped, or couldn't start.
} ShareStatus;

// Starts sharing count photos (their paths are copied); the network must be
// up (netInit). False, with why in the status, if it couldn't listen.
bool shareStart(char *const *paths, size_t count);
void shareStatus(ShareStatus *out);
// Stops listening, closes every connection and joins its thread.
void shareStop(void);
