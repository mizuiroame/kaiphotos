// Copying photos to the microSD, or sending them to the network folder, on a
// thread of its own, one photo at a time, only when the person asks. Never
// over a file that's there: a taken name becomes "a-2.jpg" (copyname.h).
// Nothing is changed or removed, but a copy's own half-written file when its
// writing fails.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "copyname.h"
#include "photoindex.h"

#define TRANSFER_COUNT_MAX 5000
#define TRANSFER_FILE_MAX (256u << 20)   // A photo larger than this isn't copied.
#define TRANSFER_WHY_MAX 192
#define TRANSFER_FOLDER "KaiPhotos"      // The copies' folder: in the library, and at the network folder's top.
#define TRANSFER_PART ".kaiphotos-part"  // A copy being written on the card, until it's whole.

typedef enum { TRANSFER_TO_CARD, TRANSFER_TO_NETWORK } TransferTarget;
typedef enum { TRANSFER_WROTE, TRANSFER_TAKEN, TRANSFER_FAILED } TransferWrite;

// Where copies go. Called on the transfer's thread.
typedef struct {
    // Makes the folder if it isn't there (and learns the names in it). False with why.
    bool (*prepare)(void *ctx, char *why, size_t why_size);
    bool (*taken)(void *ctx, const char *name);
    // Writes a new file: TAKEN if the name was taken meanwhile (nothing written).
    TransferWrite (*write)(void *ctx, const char *name, const uint8_t *data, size_t size, char *why, size_t why_size);
    void *ctx;
} TransferSink;

typedef struct {
    TransferTarget target;
    bool running, cancelled;
    bool stopping;                   // Asked to stop, while running.
    size_t total, at;                // at: those done (copied, left out or failed).
    size_t copied, skipped, failed;  // skipped: already there (on the card, or in the network folder).
    char name[COPY_NAME_MAX];        // The photo at work, as shown.
    char why[TRANSFER_WHY_MAX];      // The first failure's reason.
    char folder[PHOTO_PATH_MAX];     // Where they go, as shown.
    unsigned serial;                 // One more each time one ends.
} TransferStatus;

// Whether a photo goes: to the card those not on it (the console's memory,
// the network folder); to the network folder those not in it.
bool transferWants(TransferTarget target, const char *path);

// A folder of the card (kept by the caller while it's in use) as a sink.
void transferCardSink(TransferSink *out, const char *folder);
// The network folder's sink (transfernet.c in the app); NULL: none.
void transferSetNetSink(const TransferSink *sink);

// Copies paths (copied here) to the card's folder, or to the network folder
// (folder: as shown). False if one is at work, there's nothing to do, or no
// network folder's sink.
bool transferStart(TransferTarget target, const char *folder, char *const *paths, size_t count);
// The same into sink; all: every path, even those transferWants leaves out (tests).
bool transferStartWith(TransferTarget target, const TransferSink *sink, const char *folder, char *const *paths,
                       size_t count, bool all);
void transferStatus(TransferStatus *out);
// Stops after the photo at work.
void transferCancel(void);
// Cancels, and waits for the thread (at exit).
void transferStop(void);
