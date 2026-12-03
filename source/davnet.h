// The network folder's server (dav.h): its account, kept for every thread,
// and what's asked of it. KaiVideo's (MIT, same author), for photos and read
// only: WebDAV (a NAS, Nextcloud) and SMB (a Windows shared folder, Samba).
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "dav.h"

// The account in use (copied). An empty address: no network folder.
void davUseAccount(const DavAccount *a);
void davGetAccount(DavAccount *out);
bool davConfigured(void);

// The account's file in the config folder: read at start, written on a change.
void davLoadAccount(const char *path);
bool davSaveAccount(const char *path);

// True when the folder has a user whose password isn't remembered and hasn't been
// typed since KaiPhotos started: listing and reading fail at once, without the server.
bool davPasswordMissing(void);

// Drops the connections kept for listing (the account changed, or KaiPhotos ends).
void davForget(void);

// Lists a folder ("dav:/" or "dav:/Trips"). *out is malloc'd. False with why
// (for the person) if it can't be.
bool davList(const char *location, DavEntry **out, size_t *count, char *why, size_t why_size);

// A photo's first max bytes, or all of it if it's smaller (free it); total is its
// whole size. With whole, a file larger than max fails instead. NULL with why if
// it can't be read.
uint8_t *davReadStart(const char *location, size_t max, bool whole, size_t *size, uint64_t *total, char *why,
                      size_t why_size);

// Writing, only when the person sends photos (transfer.h, transfernet.c).
typedef enum { DAV_WRITE_OK, DAV_WRITE_EXISTS, DAV_WRITE_FAILED } DavWrite;
// Makes a folder ("dav:/KaiPhotos"; its parent must be there). True if it's there after: made, or already.
bool davMakeFolder(const char *location, char *why, size_t why_size);
// Writes a new file at location; never over one: EXISTS, with nothing written,
// if the name is taken (WebDAV's If-None-Match: *, SMB's create-only open).
DavWrite davWriteNew(const char *location, const uint8_t *data, size_t size, char *why, size_t why_size);

// Asks the server for its top folder: what it says, as a sentence. True if it answered with a listing.
bool davTest(char *out, size_t size);
