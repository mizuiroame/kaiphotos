// Captures in the console's memory (capsmem.h), with a stand-in for the
// album service: their paths, which are kept, how the service is asked, and
// how they join the microSD's captures.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "album.h"
#include "capsmem.h"
#include "capture.h"
#include "check.h"
#include "civil.h"
#include "fileio.h"
#include "fixtures.h"
#include "photoscan.h"

#define LIB TMP_ROOT "/memlib"
#define ALBUM TMP_ROOT "/memalbum"
#define FAKE_MAX 8

// An id as the service lists one: title, date, storage, content.
static CapsMemEntry entry(uint64_t title, int day, int number, int storage, int content, uint64_t size)
{
    CapsMemEntry e = {.size = size};
    for (int i = 0; i < 8; i++)
        e.id[i] = (uint8_t)(title >> (8 * i));
    e.id[8] = 2025 & 0xFF;
    e.id[9] = 2025 >> 8;
    e.id[10] = 6;
    e.id[11] = (uint8_t)day;
    e.id[12] = 18;
    e.id[13] = 30;
    e.id[14] = 21;
    e.id[15] = (uint8_t)number;
    e.id[16] = (uint8_t)storage;
    e.id[17] = (uint8_t)content;
    e.id[18] = 0xAB;  // Bytes the service sets on newer systems: handed back as they came.
    e.id[19] = 0xCD;
    e.id[23] = 0x5A;
    return e;
}

static struct {
    CapsMemEntry entries[FAKE_MAX];
    uint64_t count, written;  // What count and list say.
    uint32_t open_result, count_result, list_result, load_result;
    int opens, closes, counts, lists, loads;
    uint64_t list_room, load_size;
    CapsMemEntry loaded;
    uint8_t *file;
    size_t file_size;
} g_fake;

static uint32_t fakeOpen(void)
{
    g_fake.opens++;
    return g_fake.open_result;
}

static uint32_t fakeCount(uint64_t *count)
{
    g_fake.counts++;
    *count = g_fake.count;
    return g_fake.count_result;
}

static uint32_t fakeList(CapsMemEntry *entries, uint64_t room, uint64_t *written)
{
    g_fake.lists++;
    g_fake.list_room = room;
    uint64_t n = g_fake.written < FAKE_MAX ? g_fake.written : FAKE_MAX;
    memcpy(entries, g_fake.entries, (size_t)(n < room ? n : room) * sizeof(CapsMemEntry));
    *written = g_fake.written;
    return g_fake.list_result;
}

static uint32_t fakeLoad(const CapsMemEntry *e, void *buffer, uint64_t size, uint64_t *got)
{
    g_fake.loads++;
    g_fake.load_size = size;
    g_fake.loaded = *e;
    if (g_fake.load_result)
        return g_fake.load_result;
    size_t n = g_fake.file_size < size ? g_fake.file_size : (size_t)size;
    memcpy(buffer, g_fake.file, n);
    *got = g_fake.file_size;
    return 0;
}

static void fakeClose(void)
{
    g_fake.closes++;
}

static const CapsMemBackend FAKE = {fakeOpen, fakeCount, fakeList, fakeLoad, fakeClose};

static void fakeReset(void)
{
    capsMemClose();
    free(g_fake.file);
    memset(&g_fake, 0, sizeof(g_fake));
    g_fake.file = fixtureRead("exif6.jpg", &g_fake.file_size);
    capsMemSetBackend(&FAKE);
}

static void testPaths(void)
{
    CapsMemEntry e = entry(0x0100ABCD12345678ull, 15, 0, 0, 0, 300000), back;
    char path[256], name[64];
    CHECK(capsMemPath(&e, path, sizeof(path)) && capsMemIsPath(path));
    CHECK(strncmp(path, CAPS_MEM_ROOT "/2025061518302100-", strlen(CAPS_MEM_ROOT) + 18) == 0);
    CHECK(captureIsPath(path));  // One of the console's captures: in their album.
    CHECK(capsMemParse(path, &back) && memcmp(back.id, e.id, sizeof(e.id)) == 0 && back.size == 300000);
    CHECK(capsMemShownName(path, name, sizeof(name)) && strcmp(name, "2025061518302100.jpg") == 0);
    int64_t when;
    Civil c = {2025, 6, 15, 18, 30, 21};
    CHECK(captureDateFromName(photoName(path), &when) && when == civilSeconds(&c));
    CHECK(!capsMemPath(&e, path, 40));

    // Anything else is no capture of the memory.
    CHECK(!capsMemIsPath("sdmc:/Nintendo/Album/x.jpg") && !capsMemIsPath(NULL) && !capsMemIsPath(CAPS_MEM_ROOT));
    char bad[256];
    CHECK(capsMemPath(&e, path, sizeof(path)));
    snprintf(bad, sizeof(bad), "%s", path);
    bad[strlen(CAPS_MEM_ROOT) + 3] = '9';  // The date no longer the id's.
    CHECK(!capsMemParse(bad, &back));
    snprintf(bad, sizeof(bad), "%s", path);
    bad[strlen(bad) - 6] = 'x';  // The size isn't a number.
    CHECK(!capsMemParse(bad, &back));
    CHECK(!capsMemParse(CAPS_MEM_ROOT "/2025061518302100-00-1.jpg", &back) && !capsMemParse("", &back) &&
          !capsMemParse(CAPS_MEM_ROOT "/../x.jpg", &back));

    char text[32];
    capsMemResultText(0x2CE, text, sizeof(text));  // Module 206, description 1.
    CHECK(strcmp(text, "2206-0001") == 0);
}

static void testWhichKept(void)
{
    CHECK(capsMemIsPhoto(&(CapsMemEntry){0}) == false);
    for (int content = 0; content < 8; content++) {
        CapsMemEntry e = entry(1, 15, 0, 0, content, 1000);
        CHECK(capsMemIsPhoto(&e) == (content == 0 || content == 2 || content == 4));  // Videos aren't photos.
    }
    CapsMemEntry sd = entry(1, 15, 0, 1, 0, 1000), empty = entry(1, 15, 0, 0, 0, 0),
                 huge = entry(1, 15, 0, 0, 0, CAPS_MEM_FILE_MAX + 1ull), odd = entry(1, 31, 0, 0, 0, 1000);
    CHECK(!capsMemIsPhoto(&sd) && !capsMemIsPhoto(&empty) && !capsMemIsPhoto(&huge) && !capsMemIsPhoto(&odd));
    CapsMemFields f;
    capsMemFields(&sd, &f);
    CHECK(f.title == 1 && f.year == 2025 && f.month == 6 && f.day == 15 && f.storage == 1 && f.content == 0);
}

static void testList(void)
{
    CapsMemEntry *list = NULL;
    size_t count = 0;
    uint32_t result = 0;

    // Nothing is asked until the album is read.
    fakeReset();
    CHECK(g_fake.opens == 0);
    g_fake.open_result = 0x1234;
    CHECK(capsMemList(&list, &count, &result) == CAPS_MEM_OPEN_FAILED && result == 0x1234 && !list && !count);
    CHECK(g_fake.counts == 0);
    capsMemClose();
    CHECK(g_fake.closes == 0);  // Never opened: nothing to close.

    fakeReset();
    g_fake.count_result = 0x2ACE;  // A storage without an album answers so.
    CHECK(capsMemList(&list, &count, &result) == CAPS_MEM_COUNT_FAILED && result == 0x2ACE && g_fake.lists == 0);

    fakeReset();  // None, or more than is believed: not listed.
    CHECK(capsMemList(&list, &count, &result) == CAPS_MEM_OK && count == 0 && g_fake.lists == 0);
    g_fake.count = CAPS_MEM_COUNT_MAX + 1;
    CHECK(capsMemList(&list, &count, &result) == CAPS_MEM_OK && count == 0 && g_fake.lists == 0);
    CHECK(g_fake.opens == 1);  // Opened once.

    fakeReset();
    g_fake.count = 4;
    g_fake.written = 5;  // One more came in between.
    g_fake.entries[0] = entry(1, 15, 0, 0, 0, 1000);
    g_fake.entries[1] = entry(1, 15, 1, 0, 1, 1000);  // A video.
    g_fake.entries[2] = entry(1, 15, 2, 1, 0, 1000);  // On the microSD.
    g_fake.entries[3] = entry(1, 15, 3, 0, 4, 1000);
    g_fake.entries[4] = entry(1, 15, 4, 0, 9, 1000);  // Unknown content.
    CHECK(capsMemList(&list, &count, &result) == CAPS_MEM_OK && count == 2);
    CHECK(g_fake.list_room == 4 + CAPS_MEM_SPARE);
    CHECK(list && list[0].id[15] == 0 && list[1].id[15] == 3);
    free(list);
    list = NULL;

    g_fake.written = 1000;  // Says more than there is room for: only the room is read.
    CHECK(capsMemList(&list, &count, &result) == CAPS_MEM_OK && count == 2);
    free(list);
    list = NULL;

    g_fake.list_result = 0x99;
    CHECK(capsMemList(&list, &count, &result) == CAPS_MEM_LIST_FAILED && result == 0x99 && !list && !count);
    capsMemClose();
    CHECK(g_fake.closes == 1);
}

static void testRead(void)
{
    fakeReset();
    CapsMemEntry e = entry(7, 15, 0, 0, 0, g_fake.file_size);
    char path[256];
    size_t size;
    uint64_t total;
    uint32_t result = 0;
    CHECK(capsMemPath(&e, path, sizeof(path)));
    uint8_t *data = capsMemRead(path, 1 << 20, &size, &total, &result);
    CHECK(data && size == g_fake.file_size && total == size && memcmp(data, g_fake.file, size) == 0);
    CHECK(memcmp(g_fake.loaded.id, e.id, sizeof(e.id)) == 0);  // The id unchanged.
    CHECK(g_fake.load_size == CAPS_MEM_BUFFER_MIN);             // Small: the least buffer.
    free(data);

    data = capsMemRead(path, 100, &size, &total, &result);  // Only its start.
    CHECK(data && size == 100 && total == g_fake.file_size && memcmp(data, g_fake.file, 100) == 0);
    free(data);

    CapsMemEntry big = entry(7, 15, 1, 0, 0, CAPS_MEM_BUFFER_MIN * 3ull);
    CHECK(capsMemPath(&big, path, sizeof(path)));
    data = capsMemRead(path, 1 << 20, &size, &total, &result);
    CHECK(data && g_fake.load_size == CAPS_MEM_BUFFER_MIN * 3ull);  // Its listed size.
    free(data);

    g_fake.load_result = 0x55;
    CHECK(!capsMemRead(path, 1 << 20, &size, &total, &result) && result == 0x55 && size == 0);
    CHECK(!capsMemRead("sdmc:/photos/a.jpg", 1 << 20, &size, &total, &result));
    CapsMemEntry video = entry(7, 15, 2, 0, 1, 1000);
    CHECK(capsMemPath(&video, path, sizeof(path)));
    int loads = g_fake.loads;
    CHECK(!capsMemRead(path, 1 << 20, &size, &total, &result) && g_fake.loads == loads);  // Never asked.

    // Through fileio, as the loader and the scanner read.
    g_fake.load_result = 0;
    CHECK(capsMemPath(&e, path, sizeof(path)));
    FileError error;
    data = fileRead(path, 1 << 20, &size, &error);
    CHECK(data && error == FILE_OK && size == g_fake.file_size);
    free(data);
    CHECK(!fileRead(path, 10, &size, &error) && error == FILE_TOO_BIG);
    data = fileReadStart(path, 10, &size, &total);
    CHECK(data && size == 10 && total == g_fake.file_size);
    free(data);
}

static void copyFixture(const char *name, const char *to)
{
    size_t size;
    uint8_t *data = fixtureRead(name, &size);
    FILE *f = fopen(to, "wb");
    CHECK(f && fwrite(data, 1, size, f) == size);
    if (f)
        fclose(f);
    free(data);
}

static size_t countMemory(const PhotoIndex *index)
{
    size_t n = 0;
    for (size_t i = 0; i < index->count; i++)
        n += capsMemIsPath(index->items[i].path);
    return n;
}

static void testScan(void)
{
    CHECK(system("rm -rf " LIB " " ALBUM " && mkdir -p " LIB " " ALBUM "/2025/06/15") == 0);
    copyFixture("base.jpg", LIB "/mine.jpg");
    copyFixture("base.jpg", ALBUM "/2025/06/15/2025061518302100-0123456789ABCDEF0123456789ABCDEF.jpg");
    fakeReset();
    g_fake.count = g_fake.written = 3;
    g_fake.entries[0] = entry(1, 15, 0, 0, 0, g_fake.file_size);  // Also on the microSD: shown once.
    g_fake.entries[1] = entry(1, 16, 0, 0, 0, g_fake.file_size);
    g_fake.entries[2] = entry(1, 16, 1, 0, 2, g_fake.file_size);

    PhotoIndex none = {0}, index;
    volatile bool cancel = false;
    volatile size_t found;
    ScanMemory report;
    CHECK(photoScanRunWith(LIB, ALBUM, true, false, &none, &index, &cancel, &found, &report, NULL));
    CHECK(report.status == CAPS_MEM_OK && report.listed == 3 && report.added == 2);
    CHECK(index.count == 4 && countMemory(&index) == 2);
    Civil c = {2025, 6, 16, 18, 30, 21};
    for (size_t i = 0; i < index.count; i++)
        if (capsMemIsPath(index.items[i].path))
            CHECK(index.items[i].taken == civilSeconds(&c) && index.items[i].date_source == DATE_NAME &&
                  index.items[i].error == IMG_OK && index.items[i].w > 0);
    AlbumList albums;
    // In the Captures album (the microSD's here are in a test folder, not the console's Album).
    CHECK(albumListBuild(&albums, &index, true) && captureIsRoot(albums.items[0].path) && albums.items[0].count == 2);
    albumListFree(&albums);

    // Known and unchanged: not read again.
    int loads = g_fake.loads;
    PhotoIndex again;
    CHECK(photoScanRunWith(LIB, ALBUM, true, false, &index, &again, &cancel, &found, &report, NULL) && again.count == 4);
    CHECK(g_fake.loads == loads);
    photoIndexFree(&again);

    // The service fails: the microSD's, and why.
    fakeReset();
    g_fake.open_result = 0x2CE;
    CHECK(photoScanRunWith(LIB, ALBUM, true, false, &index, &again, &cancel, &found, &report, NULL));
    CHECK(report.status == CAPS_MEM_OPEN_FAILED && report.result == 0x2CE && again.count == 2 && !countMemory(&again));
    photoIndexFree(&again);

    // Off: never asked.
    fakeReset();
    CHECK(photoScanRunWith(LIB, ALBUM, false, false, &index, &again, &cancel, &found, &report, NULL));
    CHECK(g_fake.opens == 0 && again.count == 2 && report.status == CAPS_MEM_OK && report.listed == 0);
    photoIndexFree(&again);
    photoIndexFree(&index);
    capsMemSetBackend(NULL);
}

void testCapsMem(void)
{
    testPaths();
    testWhichKept();
    testList();
    testRead();
    testScan();
    fakeReset();
    capsMemSetBackend(NULL);
    free(g_fake.file);
    g_fake.file = NULL;
}
