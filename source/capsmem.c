// Captures in the console's memory (capsmem.h). The ways of asking the album
// service follow NXGallery's Switch 2 build (MIT, Copyright (c) 2020-2022
// Jonathan Verbeek; see docs/legal.md): ListStorage and ServicePhoto in
// app/source/core/albumfiles.cpp.
#include "capsmem.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "civil.h"

#ifdef __SWITCH__
#include <switch.h>
const CapsMemBackend *capsMemSwitchBackend(void);  // capsmem_switch.c
static Mutex g_lock;
#define LOCK() mutexLock(&g_lock)
#define UNLOCK() mutexUnlock(&g_lock)
#else
#include <pthread.h>
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
#define LOCK() pthread_mutex_lock(&g_lock)
#define UNLOCK() pthread_mutex_unlock(&g_lock)
#endif

#define ROOT_LENGTH (sizeof(CAPS_MEM_ROOT) - 1)
#define HEX_LENGTH (CAPS_MEM_ID_BYTES * 2)
#define SIZE_DIGITS_MAX 20
#define NO_SERVICE 1u  // On the PC there's no album service.

// --- What an id says, and its path ---

void capsMemFields(const CapsMemEntry *entry, CapsMemFields *out)
{
    const uint8_t *id = entry->id;
    out->title = 0;
    for (int i = 7; i >= 0; i--)
        out->title = out->title << 8 | id[i];
    out->year = id[8] | id[9] << 8;
    out->month = id[10];
    out->day = id[11];
    out->hour = id[12];
    out->minute = id[13];
    out->second = id[14];
    out->number = id[15];
    out->storage = id[16];
    out->content = id[17];
}

// A date the album's names can say, as capture.c reads them.
static bool stampValid(const CapsMemFields *f)
{
    Civil c = {f->year, f->month, f->day, f->hour, f->minute, f->second};
    return f->year >= 2000 && f->year <= 2100 && f->hour < 24 && f->minute < 60 && f->second < 60 &&
           f->number < 100 && civilValid(&c);
}

bool capsMemIsPhoto(const CapsMemEntry *entry)
{
    CapsMemFields f;
    capsMemFields(entry, &f);
    bool screenshot = f.content == 0 || f.content == 2 || f.content == 4;
    return f.storage == 0 && screenshot && stampValid(&f) && entry->size > 0 && entry->size <= CAPS_MEM_FILE_MAX;
}

void capsMemStamp(const CapsMemEntry *entry, char out[CAPS_MEM_STAMP])
{
    CapsMemFields f;
    capsMemFields(entry, &f);
    char text[40];  // Fields from the service fit in 16 digits once stampValid; any others are cut.
    snprintf(text, sizeof(text), "%04u%02u%02u%02u%02u%02u%02u", (unsigned)f.year % 10000u, (unsigned)f.month % 100u,
             (unsigned)f.day % 100u, (unsigned)f.hour % 100u, (unsigned)f.minute % 100u, (unsigned)f.second % 100u,
             (unsigned)f.number % 100u);
    memcpy(out, text, CAPS_MEM_STAMP - 1);
    out[CAPS_MEM_STAMP - 1] = '\0';
}

bool capsMemIsPath(const char *path)
{
    return path && strncmp(path, CAPS_MEM_ROOT "/", ROOT_LENGTH + 1) == 0 && path[ROOT_LENGTH + 1] != '\0';
}

bool capsMemPath(const CapsMemEntry *entry, char *out, size_t size)
{
    CapsMemFields f;
    capsMemFields(entry, &f);
    if (!stampValid(&f))
        return false;
    char stamp[CAPS_MEM_STAMP], hex[HEX_LENGTH + 1];
    capsMemStamp(entry, stamp);
    for (int i = 0; i < CAPS_MEM_ID_BYTES; i++)
        snprintf(hex + 2 * i, 3, "%02X", entry->id[i]);
    int n = snprintf(out, size, "%s/%s-%s-%llu.jpg", CAPS_MEM_ROOT, stamp, hex, (unsigned long long)entry->size);
    return n > 0 && (size_t)n < size;
}

static int hexValue(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

static bool parseHex(const char *text, uint8_t *out)
{
    for (int i = 0; i < CAPS_MEM_ID_BYTES; i++) {
        int high = hexValue(text[2 * i]), low = hexValue(text[2 * i + 1]);
        if (high < 0 || low < 0)
            return false;
        out[i] = (uint8_t)(high << 4 | low);
    }
    return true;
}

static bool parseSize(const char *text, uint64_t *out)
{
    int n = 0;
    uint64_t value = 0;
    for (; isdigit((unsigned char)text[n]); n++) {
        if (n == SIZE_DIGITS_MAX || value > (UINT64_MAX - 9) / 10)
            return false;
        value = value * 10 + (uint64_t)(text[n] - '0');
    }
    *out = value;
    return n > 0 && strcmp(text + n, ".jpg") == 0;
}

bool capsMemParse(const char *path, CapsMemEntry *out)
{
    if (!capsMemIsPath(path))
        return false;
    const char *name = path + ROOT_LENGTH + 1;
    if (strlen(name) < CAPS_MEM_STAMP + HEX_LENGTH + 2 || name[16] != '-' || name[17 + HEX_LENGTH] != '-')
        return false;
    CapsMemEntry e;
    if (!parseHex(name + 17, e.id) || !parseSize(name + 18 + HEX_LENGTH, &e.size))
        return false;
    char stamp[CAPS_MEM_STAMP];
    CapsMemFields f;
    capsMemFields(&e, &f);
    capsMemStamp(&e, stamp);
    if (!stampValid(&f) || strncmp(name, stamp, 16) != 0)
        return false;
    *out = e;
    return true;
}

bool capsMemShownName(const char *path, char *out, size_t size)
{
    CapsMemEntry e;
    if (!capsMemParse(path, &e))
        return false;
    char stamp[CAPS_MEM_STAMP];
    capsMemStamp(&e, stamp);
    int n = snprintf(out, size, "%s.jpg", stamp);
    return n > 0 && (size_t)n < size;
}

void capsMemResultText(uint32_t result, char *out, size_t size)
{
    snprintf(out, size, "%04u-%04u", 2000 + (result & 0x1FF), (result >> 9) & 0x1FFF);
}

// --- The service ---

#ifndef __SWITCH__
static uint32_t noOpen(void) { return NO_SERVICE; }
static uint32_t noCount(uint64_t *count) { *count = 0; return NO_SERVICE; }
static uint32_t noList(CapsMemEntry *e, uint64_t room, uint64_t *written) { (void)e; (void)room; *written = 0; return NO_SERVICE; }
static uint32_t noLoad(const CapsMemEntry *e, void *b, uint64_t s, uint64_t *got) { (void)e; (void)b; (void)s; *got = 0; return NO_SERVICE; }
static void noClose(void) {}
static const CapsMemBackend NONE = {noOpen, noCount, noList, noLoad, noClose};
#endif

static struct {
    const CapsMemBackend *backend;
    bool opened, failed;  // Opened at most once; a failure stays until capsMemClose.
    uint32_t open_result;
} g_mem;

static const CapsMemBackend *backend(void)
{
    if (!g_mem.backend)
#ifdef __SWITCH__
        g_mem.backend = capsMemSwitchBackend();
#else
        g_mem.backend = &NONE;
#endif
    return g_mem.backend;
}

// Under the lock.
static uint32_t ensureOpen(void)
{
    if (g_mem.opened)
        return 0;
    if (!g_mem.failed) {
        g_mem.open_result = backend()->open();
        g_mem.opened = g_mem.open_result == 0;
        g_mem.failed = !g_mem.opened;
    }
    return g_mem.opened ? 0 : (g_mem.open_result ? g_mem.open_result : NO_SERVICE);
}

// The screenshots of list[0..n), kept in place.
static size_t keepPhotos(CapsMemEntry *list, size_t n)
{
    size_t kept = 0;
    for (size_t i = 0; i < n; i++)
        if (capsMemIsPhoto(&list[i]))
            list[kept++] = list[i];
    return kept;
}

// Under the lock, the service open: the count first, then the list into room for it.
static CapsMemStatus listLocked(CapsMemEntry **out, size_t *count, uint32_t *result)
{
    uint64_t total = 0, written = 0;
    *result = backend()->count(&total);
    if (*result)
        return CAPS_MEM_COUNT_FAILED;
    if (total == 0 || total > CAPS_MEM_COUNT_MAX)
        return CAPS_MEM_OK;
    uint64_t room = total + CAPS_MEM_SPARE;
    CapsMemEntry *list = calloc((size_t)room, sizeof(CapsMemEntry));
    if (!list)
        return CAPS_MEM_NO_MEMORY;
    *result = backend()->list(list, room, &written);
    if (*result) {
        free(list);
        return CAPS_MEM_LIST_FAILED;
    }
    *count = keepPhotos(list, (size_t)(written < room ? written : room));
    *out = list;
    return CAPS_MEM_OK;
}

CapsMemStatus capsMemList(CapsMemEntry **out, size_t *count, uint32_t *result)
{
    *out = NULL;
    *count = 0;
    *result = 0;
    LOCK();
    CapsMemStatus status = CAPS_MEM_OPEN_FAILED;
    *result = ensureOpen();
    if (!*result)
        status = listLocked(out, count, result);
    UNLOCK();
    if (status == CAPS_MEM_OK && *out && !*count) {
        free(*out);
        *out = NULL;
    }
    return status;
}

// Under the lock: the whole capture, into a buffer of its listed size.
static uint8_t *loadLocked(const CapsMemEntry *e, uint64_t *got, uint32_t *result)
{
    uint64_t room = e->size > CAPS_MEM_BUFFER_MIN ? e->size : CAPS_MEM_BUFFER_MIN;
    uint8_t *data = malloc((size_t)room);
    if (!data)
        return NULL;
    *got = 0;
    *result = backend()->load(e, data, room, got);
    if (*result || *got == 0 || *got > room) {
        free(data);
        return NULL;
    }
    return data;
}

uint8_t *capsMemRead(const char *path, size_t max, size_t *size, uint64_t *total, uint32_t *result)
{
    CapsMemEntry e;
    *size = 0;
    *total = 0;
    *result = 0;
    if (!capsMemParse(path, &e) || !capsMemIsPhoto(&e))
        return NULL;
    LOCK();
    uint8_t *data = NULL;
    *result = ensureOpen();
    if (!*result)
        data = loadLocked(&e, total, result);
    UNLOCK();
    if (!data)
        return NULL;
    *size = *total < max ? (size_t)*total : max;
    uint8_t *fit = realloc(data, *size ? *size : 1);
    return fit ? fit : data;
}

void capsMemClose(void)
{
    LOCK();
    if (g_mem.opened)
        backend()->close();
    g_mem.opened = g_mem.failed = false;
    g_mem.open_result = 0;
    UNLOCK();
}

void capsMemSetBackend(const CapsMemBackend *b)
{
    LOCK();
    g_mem.backend = b;
    UNLOCK();
}
