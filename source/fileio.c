#include "fileio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "capsmem.h"
#include "dav.h"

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

// A capture in the console's memory, through the album service (capsmem.h).
static uint8_t *memoryRead(const char *path, size_t max, size_t *size, FileError *error)
{
    CapsMemEntry entry;
    uint64_t total;
    uint32_t result;
    if (!capsMemParse(path, &entry)) {
        *error = FILE_MISSING;
        return NULL;
    }
    if (entry.size > max) {
        *error = FILE_TOO_BIG;
        return NULL;
    }
    uint8_t *data = capsMemRead(path, max, size, &total, &result);
    if (data && total > max) {
        free(data);
        data = NULL;
        *size = 0;
        *error = FILE_TOO_BIG;
        return NULL;
    }
    *error = data ? FILE_OK : FILE_READ_FAILED;
    return data;
}

static FileNetReader g_net_reader;

void fileSetNetReader(FileNetReader reader)
{
    __atomic_store_n(&g_net_reader, reader, __ATOMIC_RELEASE);
}

static bool isNetPath(const char *path)
{
    return strncmp(path, DAV_PREFIX, sizeof(DAV_PREFIX) - 1) == 0;
}

// A network folder's photo, whole (fileRead) or its start (fileReadStart).
static uint8_t *netRead(const char *path, size_t max, bool whole, size_t *size, uint64_t *total, FileError *error)
{
    FileNetReader reader = __atomic_load_n(&g_net_reader, __ATOMIC_ACQUIRE);
    char why[160];
    uint8_t *data = reader ? reader(path, max, whole, size, total, why, sizeof(why)) : NULL;
    *error = data ? FILE_OK : !reader ? FILE_MISSING : whole && *total > max ? FILE_TOO_BIG : FILE_READ_FAILED;
    if (!data)
        *size = 0;
    return data;
}

uint8_t *fileRead(const char *path, size_t max, size_t *size, FileError *error)
{
    *size = 0;
    if (capsMemIsPath(path))
        return memoryRead(path, max, size, error);
    if (isNetPath(path)) {
        uint64_t total = 0;
        return netRead(path, max, true, size, &total, error);
    }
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
    if (capsMemIsPath(path)) {
        uint32_t result;
        return capsMemRead(path, max, size, total, &result);
    }
    if (isNetPath(path)) {
        FileError error;
        return netRead(path, max, false, size, total, &error);
    }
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
