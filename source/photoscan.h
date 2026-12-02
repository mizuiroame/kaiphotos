// Finds the photos in the library's folder and what each is (photoindex.h).
// Photos known and unchanged aren't read again. Runs on a thread of its own
// (photoScanStart); photoScanRun is the work itself.
#pragma once

#include "capsmem.h"
#include "photoindex.h"

#define SCAN_DEPTH_MAX 16

// What the album service said of the captures in the console's memory.
typedef struct {
    CapsMemStatus status;  // CAPS_MEM_OK also when they weren't asked for.
    uint32_t result;       // The failing call's.
    size_t listed, added;  // Screenshots it listed, and those not on the microSD too.
} ScanMemory;

// Fills out (empty) with the photos under root, then those under captures (the
// console's Album, capture.h; NULL or "" for none: a missing one is no error);
// old: the index before, or an empty one. found counts as it goes. False if
// cancelled, or root can't be opened.
bool photoScanRun(const char *root, const char *captures, const PhotoIndex *old, PhotoIndex *out,
                  const volatile bool *cancel, volatile size_t *found);
// photoScanRun, then with memory the captures in the console's memory
// (capsmem.h), those also on the microSD left out; report (or NULL) says how
// the service answered. If it fails, the rest is still found.
bool photoScanRunWith(const char *root, const char *captures, bool memory, const PhotoIndex *old, PhotoIndex *out,
                      const volatile bool *cancel, volatile size_t *found, ScanMemory *report);
// Reads what a photo is from its file's bytes (its start is enough for most) into p:
// type, size, orientation and date (its name's, or its file's, without EXIF's).
// False if more of the file is needed.
bool photoScanRead(Photo *p, const uint8_t *data, size_t size, bool whole);
// A name that may be a photo's (its extension; what it is, its bytes say).
bool photoScanName(const char *name);

// The thread. Start copies what it needs of old; false if it's already at work.
bool photoScanStart(const char *root, const char *captures, bool memory, const PhotoIndex *old);
bool photoScanBusy(size_t *found);
// Once done: the new index (out, to be freed), and whether the folder could be read. False before.
bool photoScanTake(PhotoIndex *out, bool *ok);
// What the service said in the scan taken last.
void photoScanMemory(ScanMemory *out);
void photoScanStop(void);
