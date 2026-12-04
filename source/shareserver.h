// Share on the local network: a small HTTP server on its own thread, only
// while + > Copy and share > Share on the local network's page is open. It
// answers GET and HEAD of the page listing the photos shared and of each of
// them (httpserve.h), and nothing else: nothing can be sent to the console.
//
// It listens on a socket (bind, listen, accept) and asks the console its
// address (gethostid, nifm); off until its page opens.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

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

// A photo shared: where it is, the name the page shows, and what its thumbnail needs.
typedef struct {
    const char *path;
    const char *name;
    uint64_t key;      // photoKey: its thumbnail in the cache.
    int orientation;   // Its EXIF orientation: thumbnails are sent upright.
} ShareItem;

typedef struct {
    const void *data;
    size_t size;
} ShareBlob;

// The page's own files, kept as given (they must outlive the sharing), and the thumbnails.
typedef struct {
    ShareBlob style, script, icon, seal;
    // A photo's thumbnail as a JPEG to free, on the server's thread; NULL: there's none.
    uint8_t *(*thumb)(const char *path, uint64_t key, int orientation, size_t *size);
    const char *lang;  // The page's language ("es").
} ShareFiles;

// Starts sharing count photos (copied, and the page made now); the network
// must be up (netInit). False, with why in the status, if it couldn't listen.
bool shareStart(const ShareItem *items, size_t count, const ShareFiles *files);
void shareStatus(ShareStatus *out);
// Stops listening, closes every connection and joins its thread.
void shareStop(void);
