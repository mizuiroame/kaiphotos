#include "favorites.h"

#include <stdlib.h>
#include <string.h>

#include "fileio.h"
#include "photoindex.h"

#define FILE_MAX_BYTES (16u << 20)

// Where path is, or would go.
static size_t place(const Favorites *f, const char *path, bool *there)
{
    size_t lo = 0, hi = f->count;
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        int c = strcmp(f->paths[mid], path);
        if (c == 0) {
            *there = true;
            return mid;
        }
        if (c < 0)
            lo = mid + 1;
        else
            hi = mid;
    }
    *there = false;
    return lo;
}

bool favoritesHas(const Favorites *f, const char *path)
{
    bool there;
    place(f, path, &there);
    return there;
}

static bool insert(Favorites *f, size_t at, const char *path)
{
    if (f->count >= PHOTO_COUNT_MAX || strlen(path) >= PHOTO_PATH_MAX || !path[0] || strpbrk(path, "\r\n"))
        return false;
    if (f->count == f->capacity) {
        size_t capacity = f->capacity ? f->capacity * 2 : 32;
        char **paths = realloc(f->paths, capacity * sizeof(*paths));
        if (!paths)
            return false;
        f->paths = paths;
        f->capacity = capacity;
    }
    char *copy = strdup(path);
    if (!copy)
        return false;
    memmove(&f->paths[at + 1], &f->paths[at], (f->count - at) * sizeof(*f->paths));
    f->paths[at] = copy;
    f->count++;
    return true;
}

bool favoritesSet(Favorites *f, const char *path, bool on)
{
    bool there;
    size_t at = place(f, path, &there);
    if (there == on)
        return true;
    if (on)
        return insert(f, at, path);
    free(f->paths[at]);
    f->count--;
    memmove(&f->paths[at], &f->paths[at + 1], (f->count - at) * sizeof(*f->paths));
    return true;
}

void favoritesFree(Favorites *f)
{
    for (size_t i = 0; i < f->count; i++)
        free(f->paths[i]);
    free(f->paths);
    memset(f, 0, sizeof(*f));
}

void favoritesLoad(Favorites *f, const char *file)
{
    memset(f, 0, sizeof(*f));
    fileRecover(file);
    size_t size;
    FileError error;
    char *text = (char *)fileRead(file, FILE_MAX_BYTES, &size, &error);
    for (size_t at = 0; text && at < size;) {
        size_t end = at;
        while (end < size && text[end] != '\n')
            end++;
        size_t n = end - at;
        if (n && text[at + n - 1] == '\r')
            n--;
        char line[PHOTO_PATH_MAX];
        if (n && n < sizeof(line) && !memchr(text + at, 0, n)) {
            memcpy(line, text + at, n);
            line[n] = '\0';
            favoritesSet(f, line, true);
        }
        at = end + 1;
    }
    free(text);
}

bool favoritesSave(const Favorites *f, const char *file)
{
    size_t size = 0;
    for (size_t i = 0; i < f->count; i++)
        size += strlen(f->paths[i]) + 1;
    char *text = malloc(size + 1), *p = text;
    if (!text)
        return false;
    for (size_t i = 0; i < f->count; i++) {
        size_t n = strlen(f->paths[i]);
        memcpy(p, f->paths[i], n);
        p[n] = '\n';
        p += n + 1;
    }
    bool ok = fileWriteSafe(file, text, size);
    free(text);
    return ok;
}
