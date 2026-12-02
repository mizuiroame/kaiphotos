// What the preview sets in its stand-ins for the loader and the scanner.
#pragma once

#include <stdbool.h>

#include "photoindex.h"
#include "photoscan.h"
#include "updatefetch.h"

extern int g_stub_calls;      // Jobs asked for and other things done that nothing else shows.
extern bool g_stub_hold;      // Nothing asked for comes.
extern bool g_stub_exif;      // Photos come with EXIF data and a place.
extern bool g_stub_cut;       // A failing photo comes with its small preview.
extern PhotoIndex g_stub_scan;  // What the next scan finds (taken by it),
extern bool g_stub_scan_ready, g_stub_scan_ok;  // and whether it's done, and well.
extern ScanMemory g_stub_memory;    // What the album service said in the last scan.
extern UpdateStatus g_stub_update;  // The update check's state, as Settings > About shows it.
