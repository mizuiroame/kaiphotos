#include "thumbstore.h"

#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "fileio.h"

#define FOLDER_MAX 512
#define THUMB_BYTES_MAX (1u << 20)
#define KEEP_OF_LIMIT 9 / 10   // Over the limit, thumbnails go until this much of it is left.

typedef struct {
    uint64_t key;
    uint32_t size;
    uint64_t used;  // Its last use, as a count; what was on the card, by its date.
} Entry;

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static char g_folder[FOLDER_MAX];
static uint64_t g_limit, g_total, g_clock;
static Entry *g_entries;  // By key.
static size_t g_count, g_capacity;
static bool g_counted;

static bool entryPath(char *out, size_t size, uint64_t key)
{
    int n = snprintf(out, size, "%s/%016llx.jpg", g_folder, (unsigned long long)key);
    return n > 0 && (size_t)n < size;
}

static size_t place(uint64_t key)
{
    size_t lo = 0, hi = g_count;
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if (g_entries[mid].key < key)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

static Entry *find(uint64_t key)
{
    size_t at = place(key);
    return at < g_count && g_entries[at].key == key ? &g_entries[at] : NULL;
}

static bool room(void)
{
    if (g_count < g_capacity)
        return true;
    size_t capacity = g_capacity ? g_capacity * 2 : 256;
    Entry *entries = realloc(g_entries, capacity * sizeof(*entries));
    if (!entries)
        return false;
    g_entries = entries;
    g_capacity = capacity;
    return true;
}

static void insert(uint64_t key, uint32_t size, uint64_t used)
{
    Entry *e = find(key);
    if (e) {
        g_total = g_total - e->size + size;
        e->size = size;
        e->used = used;
        return;
    }
    if (!room())
        return;
    size_t at = place(key);
    memmove(&g_entries[at + 1], &g_entries[at], (g_count - at) * sizeof(*g_entries));
    g_entries[at] = (Entry){key, size, used};
    g_count++;
    g_total += size;
}

static void take(size_t at)
{
    g_total -= g_entries[at].size;
    g_count--;
    memmove(&g_entries[at], &g_entries[at + 1], (g_count - at) * sizeof(*g_entries));
}

static int compareKeys(const void *a, const void *b)
{
    uint64_t x = ((const Entry *)a)->key, y = ((const Entry *)b)->key;
    return x < y ? -1 : x > y;
}

static int compareUse(const void *a, const void *b)
{
    uint64_t x = ((const Entry *)a)->used, y = ((const Entry *)b)->used;
    return x < y ? -1 : x > y;
}

// A cache file's key. False for another file's name.
static bool keyOf(const char *name, uint64_t *key)
{
    if (strlen(name) != 20 || strcmp(name + 16, ".jpg") != 0 || strspn(name, "0123456789abcdef") < 16)
        return false;
    *key = strtoull(name, NULL, 16);
    return true;
}

// What's on the card, once. Files that aren't thumbnails are left alone; unfinished ones go.
static void count(void)
{
    if (g_counted || !g_folder[0])
        return;
    g_counted = true;
    DIR *dir = opendir(g_folder);
    struct dirent *entry;
    while (dir && (entry = readdir(dir)) != NULL) {
        char path[FOLDER_MAX + 300];
        struct stat st;
        uint64_t key;
        snprintf(path, sizeof(path), "%s/%s", g_folder, entry->d_name);
        if (strlen(entry->d_name) == 25 && strcmp(entry->d_name + 20, ".part") == 0) {
            remove(path);
        } else if (keyOf(entry->d_name, &key) && stat(path, &st) == 0 && room()) {
            g_entries[g_count++] = (Entry){key, (uint32_t)st.st_size, (uint64_t)st.st_mtime};
            g_total += (uint64_t)st.st_size;
        }
    }
    if (dir)
        closedir(dir);
    if (!g_count)
        return;
    qsort(g_entries, g_count, sizeof(*g_entries), compareUse);
    for (size_t i = 0; i < g_count; i++)
        g_entries[i].used = ++g_clock;  // From dates to counts.
    qsort(g_entries, g_count, sizeof(*g_entries), compareKeys);
}

static void makeRoom(void)
{
    if (g_total <= g_limit)
        return;
    Entry *oldest = malloc(g_count * sizeof(*oldest));
    if (!oldest)
        return;
    memcpy(oldest, g_entries, g_count * sizeof(*oldest));
    size_t n = g_count;
    qsort(oldest, n, sizeof(*oldest), compareUse);
    for (size_t i = 0; i < n && g_total > g_limit * KEEP_OF_LIMIT; i++) {
        char path[FOLDER_MAX + 32];
        if (entryPath(path, sizeof(path), oldest[i].key))
            remove(path);
        take(place(oldest[i].key));
    }
    free(oldest);
}

void thumbStoreOpen(const char *folder, uint64_t limit)
{
    pthread_mutex_lock(&g_lock);
    snprintf(g_folder, sizeof(g_folder), "%s", folder);
    mkdir(folder, 0777);
    g_limit = limit;
    g_count = 0;
    g_total = g_clock = 0;
    g_counted = false;
    pthread_mutex_unlock(&g_lock);
}

void thumbStoreClose(void)
{
    pthread_mutex_lock(&g_lock);
    g_folder[0] = '\0';
    free(g_entries);
    g_entries = NULL;
    g_count = g_capacity = 0;
    g_total = 0;
    g_counted = false;
    pthread_mutex_unlock(&g_lock);
}

void thumbStoreSetLimit(uint64_t limit)
{
    pthread_mutex_lock(&g_lock);
    g_limit = limit;
    if (g_counted)
        makeRoom();
    pthread_mutex_unlock(&g_lock);
}

uint8_t *thumbStoreLoad(uint64_t key, size_t *size)
{
    char path[FOLDER_MAX + 32];
    *size = 0;
    pthread_mutex_lock(&g_lock);
    count();
    Entry *e = find(key);
    bool there = e && entryPath(path, sizeof(path), key);
    if (e)
        e->used = ++g_clock;
    pthread_mutex_unlock(&g_lock);
    FileError error;
    return there ? fileRead(path, THUMB_BYTES_MAX, size, &error) : NULL;
}

void thumbStoreSave(uint64_t key, const uint8_t *jpeg, size_t size)
{
    char path[FOLDER_MAX + 32];
    pthread_mutex_lock(&g_lock);
    count();
    if (g_folder[0] && g_limit && size <= g_limit && size <= THUMB_BYTES_MAX && entryPath(path, sizeof(path), key) &&
        fileWriteSafe(path, jpeg, size)) {
        insert(key, (uint32_t)size, ++g_clock);
        makeRoom();
    }
    pthread_mutex_unlock(&g_lock);
}

void thumbStoreDrop(uint64_t key)
{
    char path[FOLDER_MAX + 32];
    pthread_mutex_lock(&g_lock);
    if (find(key)) {
        if (entryPath(path, sizeof(path), key))
            remove(path);
        take(place(key));
    }
    pthread_mutex_unlock(&g_lock);
}

void thumbStoreClear(void)
{
    pthread_mutex_lock(&g_lock);
    count();
    while (g_count) {
        char path[FOLDER_MAX + 32];
        if (entryPath(path, sizeof(path), g_entries[g_count - 1].key))
            remove(path);
        g_count--;
    }
    g_total = 0;
    pthread_mutex_unlock(&g_lock);
}

bool thumbStoreSize(uint64_t *bytes, size_t *entries)
{
    if (pthread_mutex_trylock(&g_lock) != 0)
        return false;  // At work: the screen doesn't wait for it.
    *bytes = g_total;
    *entries = g_count;
    bool known = g_counted;
    pthread_mutex_unlock(&g_lock);
    return known;
}
