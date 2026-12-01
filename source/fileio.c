#include "fileio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define PATH_LEN 768

// The open file's size, left at its start; -1 if it can't be told.
static long sizeOf(FILE *f)
{
    if (fseek(f, 0, SEEK_END) != 0)
        return -1;
    long n = ftell(f);
    return n >= 0 && fseek(f, 0, SEEK_SET) == 0 ? n : -1;
}

static uint8_t *readBytes(FILE *f, size_t n, FileError *error)
{
    uint8_t *data = malloc(n ? n : 1);
    *error = data ? FILE_OK : FILE_NO_MEMORY;
    if (data && n && fread(data, 1, n, f) != n) {
        free(data);
        data = NULL;
        *error = FILE_READ_FAILED;
    }
    return data;
}

uint8_t *fileRead(const char *path, size_t max, size_t *size, FileError *error)
{
    *size = 0;
    FILE *f = fopen(path, "rb");
    if (!f) {
        *error = FILE_MISSING;
        return NULL;
    }
    uint8_t *data = NULL;
    long n = sizeOf(f);
    if (n < 0)
        *error = FILE_READ_FAILED;
    else if ((unsigned long)n > max)
        *error = FILE_TOO_BIG;
    else
        data = readBytes(f, (size_t)n, error);
    fclose(f);
    if (data)
        *size = (size_t)n;
    return data;
}

uint8_t *fileReadStart(const char *path, size_t max, size_t *size, uint64_t *total)
{
    *size = 0;
    *total = 0;
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    uint8_t *data = NULL;
    long n = sizeOf(f);
    if (n >= 0) {
        FileError error;
        *total = (uint64_t)n;
        *size = (unsigned long)n < max ? (size_t)n : max;
        data = readBytes(f, *size, &error);
    }
    fclose(f);
    if (!data)
        *size = 0;
    return data;
}

static bool partPath(char *out, size_t size, const char *path)
{
    int n = snprintf(out, size, "%s.part", path);
    return n > 0 && (size_t)n < size;
}

bool fileWriteSafe(const char *path, const void *data, size_t size)
{
    char part[PATH_LEN];
    if (!partPath(part, sizeof(part), path))
        return false;
    FILE *f = fopen(part, "wb");
    if (!f)
        return false;
    bool ok = !size || fwrite(data, 1, size, f) == size;
    ok = fclose(f) == 0 && ok;
    if (!ok) {
        remove(part);
        return false;
    }
    remove(path);  // The console doesn't rename over a file.
    return rename(part, path) == 0;
}

void fileRecover(const char *path)
{
    char part[PATH_LEN];
    struct stat st;
    if (!partPath(part, sizeof(part), path) || stat(part, &st) != 0)
        return;
    if (stat(path, &st) == 0)
        remove(part);  // Not finished: what was there stays.
    else
        rename(part, path);
}
