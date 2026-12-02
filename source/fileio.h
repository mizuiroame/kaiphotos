// Files read whole, and written without ever leaving half of one. As the
// console's card asks: nothing is read past a file's end, and a file open for
// writing is never opened again.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    FILE_OK,
    FILE_MISSING,
    FILE_TOO_BIG,
    FILE_READ_FAILED,
    FILE_NO_MEMORY,
} FileError;

// The whole file, which is at most max bytes. NULL on failure (error says why); free it.
uint8_t *fileRead(const char *path, size_t max, size_t *size, FileError *error);
// Its first max bytes, or all of it if it's smaller; total is its whole size.
uint8_t *fileReadStart(const char *path, size_t max, size_t *size, uint64_t *total);

// The network folder's photos ("dav:/...", dav.h) are read by the function set
// here (davnet.c's davReadStart in the app): max bytes at most, all of them
// with whole. Without one, they are missing.
typedef uint8_t *(*FileNetReader)(const char *location, size_t max, bool whole, size_t *size, uint64_t *total,
                                  char *why, size_t why_size);
void fileSetNetReader(FileNetReader reader);

// Writes path.part, then puts it in path's place.
bool fileWriteSafe(const char *path, const void *data, size_t size);
// A write cut short between the two steps of fileWriteSafe is finished. Before reading path.
void fileRecover(const char *path);
