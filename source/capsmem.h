// Captures kept in the console's memory, read through the system's album
// service (capsa), as NXGallery's Switch 2 build reads them
// (github.com/wowilookgood/NXGallery, 2.0.0-switch2-1, albumfiles.cpp, MIT,
// Copyright (c) 2020-2022 Jonathan Verbeek). Only the calls it makes there,
// and fewer: the service is opened, the memory's list asked (its count first,
// then the list into room for that many and 64 more), a capture's file asked
// into a buffer of its listed size (512 KiB at least), and the service closed
// when the app ends. Nothing is asked at start: the service opens the first
// time the album is read, and only if Settings > Library says so.
//
// Each capture gets a path of its own, "memory:/Album/<date>-<id>-<size>.jpg":
// <date> is the 16 digits of the album's file names, <id> the 24 bytes the
// service listed it by, in hex, handed back to it unchanged, and <size> its
// listed size. So the index, favorites and thumbnails keep it as any photo.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CAPS_MEM_ROOT "memory:/Album"
#define CAPS_MEM_ID_BYTES 24              // CapsAlbumFileId.
#define CAPS_MEM_COUNT_MAX 100000         // A count past this is not listed (as NXGallery).
#define CAPS_MEM_SPARE 64                 // Room for captures taken between count and list.
#define CAPS_MEM_BUFFER_MIN (512u << 10)  // A file's buffer is at least this (as NXGallery's).
#define CAPS_MEM_FILE_MAX (64u << 20)     // A capture bigger than this is not read.
#define CAPS_MEM_STAMP 17                 // 16 digits and the end.

typedef struct {
    uint8_t id[CAPS_MEM_ID_BYTES];  // As the service listed it.
    uint64_t size;                  // The capture's, as listed.
} CapsMemEntry;

// What the id says.
typedef struct {
    uint64_t title;
    int year, month, day, hour, minute, second, number;
    int storage;  // 0 the console's memory, 1 the microSD.
    int content;  // 0, 2, 4 screenshots; 1, 3, 5 videos (4 and 5 made on a Switch 2).
} CapsMemFields;

typedef enum {
    CAPS_MEM_OK,
    CAPS_MEM_OPEN_FAILED,   // The service couldn't be opened.
    CAPS_MEM_COUNT_FAILED,  // It didn't say how many there are.
    CAPS_MEM_LIST_FAILED,   // It didn't list them.
    CAPS_MEM_NO_MEMORY,
} CapsMemStatus;

// The service's calls. Each returns 0 or the service's result.
typedef struct {
    uint32_t (*open)(void);
    uint32_t (*count)(uint64_t *count);  // The console's memory's.
    uint32_t (*list)(CapsMemEntry *entries, uint64_t room, uint64_t *written);
    uint32_t (*load)(const CapsMemEntry *entry, void *buffer, uint64_t size, uint64_t *got);
    void (*close)(void);
} CapsMemBackend;

void capsMemFields(const CapsMemEntry *entry, CapsMemFields *out);
// A screenshot in the console's memory, of a real date and a size that is read.
bool capsMemIsPhoto(const CapsMemEntry *entry);
// The 16 digits of the album's names: "2025061518302100".
void capsMemStamp(const CapsMemEntry *entry, char out[CAPS_MEM_STAMP]);

bool capsMemIsPath(const char *path);
bool capsMemPath(const CapsMemEntry *entry, char *out, size_t size);
// False for anything capsMemPath wouldn't have made.
bool capsMemParse(const char *path, CapsMemEntry *out);
// The name shown for it: "2025061518302100.jpg".
bool capsMemShownName(const char *path, char *out, size_t size);
// "2022-0001" for a result, as the console shows its errors.
void capsMemResultText(uint32_t result, char *out, size_t size);

// The service's screenshots in the console's memory, in its order, in *out
// (free it). result: the failing call's, when one fails.
CapsMemStatus capsMemList(CapsMemEntry **out, size_t *count, uint32_t *result);
// A capture's file, its first max bytes (total: its whole size). NULL if it
// can't be read; result says why when the service said.
uint8_t *capsMemRead(const char *path, size_t max, size_t *size, uint64_t *total, uint32_t *result);
// Closes the service, if it was opened. At the app's end.
void capsMemClose(void);
// The calls used, for the tests; NULL goes back to the console's (none on the PC).
void capsMemSetBackend(const CapsMemBackend *backend);
