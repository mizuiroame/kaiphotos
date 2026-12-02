// The console's own captures (screenshots) saved on the microSD, in
// sdmc:/Nintendo/Album. KaiPhotos only reads the files there: no capture
// service is asked, so captures kept in the console's memory aren't seen.
// On Switch 1 the layout is Album/YYYY/MM/DD/<YYYYMMDDHHMMSSxx>-<title id>.jpg
// (and .mp4 videos, never listed); any layout is walked, the date taken from
// such a name when there is one.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "photoindex.h"

#define CAPTURE_ROOT "sdmc:/Nintendo/Album"

// Where the captures show (Settings > Library > Console captures).
typedef enum {
    CAPTURES_EVERYWHERE,  // In Photos, and as their own album.
    CAPTURES_ALBUM,       // Only as their own album.
    CAPTURES_OFF,         // Not even looked for.
    CAPTURES_COUNT,
} CaptureShow;

// True for a file under CAPTURE_ROOT (any case: the card's names don't care).
bool captureIsPath(const char *path);
// True for CAPTURE_ROOT itself: the Captures album's path.
bool captureIsRoot(const char *path);
// The date in a capture's name, "2025061518302100-0123456789ABCDEF0123456789ABCDEF.jpg":
// 14 digits of date and time, two more, then '-'. False for any other name.
bool captureDateFromName(const char *name, int64_t *seconds);
// True when the captures are scanned besides the library: not when the library
// already has them (it's in the Album, or the Album is in it; the card's top
// leaves the console's folder out, so it doesn't).
bool captureScanBeside(const char *library);
