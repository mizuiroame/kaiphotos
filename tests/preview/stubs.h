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
extern ScanNetwork g_stub_network;  // What the network folder said in the last scan (stubs_net.c).
#define STUB_TYPED_MAX 4
extern const char *g_stub_typed[STUB_TYPED_MAX];  // What the system keyboard types next, in turn.
extern int g_stub_typed_count;
#include "nclogin.h"
extern NcPoll g_stub_nc_poll;      // What Nextcloud's poll answers.
extern int g_stub_thumbs_dropped;  // thumbStoreDrop calls.
#include "transfer.h"
extern TransferStatus g_stub_transfer;  // What copying or sending says (stubs_send.c).
extern int g_stub_transfer_starts;

#include "shareserver.h"
extern ShareStatus g_stub_share;
