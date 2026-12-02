// The network folder in the scan and in fileio (photoscan.h, fileio.h), with a
// fake server: a folder of this PC listed and read as davnet.c would. The real
// one is checked against Samba and WebDAV servers in tests/net.
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "check.h"
#include "fileio.h"
#include "fixtures.h"
#include "photoscan.h"

#define SERVER TMP_ROOT "/netserver"
#define SD TMP_ROOT "/netsd"

static struct {
    bool down;
    int lists, reads;
} g_server;

// "dav:/Trips" -> SERVER "/Trips".
static bool localPath(const char *location, char *out, size_t size)
{
    if (strncmp(location, DAV_PREFIX, sizeof(DAV_PREFIX) - 1) != 0)
        return false;
    int n = snprintf(out, size, "%s/%s", SERVER, location + sizeof(DAV_PREFIX) - 1);
    return n > 0 && (size_t)n < size;
}

static bool fakeList(const char *location, DavEntry **out, size_t *count, char *why, size_t why_size)
{
    char path[512], item[1024];
    g_server.lists++;
    *out = NULL;
    *count = 0;
    DIR *dir = g_server.down || !localPath(location, path, sizeof(path)) ? NULL : opendir(path);
    if (!dir) {
        snprintf(why, why_size, "%s", "Nothing answered at that address.");
        return false;
    }
    DavListing l = {0};
    struct dirent *d;
    while ((d = readdir(dir)) != NULL) {
        struct stat st;
        snprintf(item, sizeof(item), "%s/%s", path, d->d_name);
        if (!strcmp(d->d_name, ".") || !strcmp(d->d_name, "..") || stat(item, &st) != 0)
            continue;
        DavEntry e = {.is_dir = S_ISDIR(st.st_mode), .size = S_ISDIR(st.st_mode) ? -1 : st.st_size, .modified = 1700000000};
        snprintf(e.name, sizeof(e.name), "%s", d->d_name);
        davListingAdd(&l, &e);
    }
    closedir(dir);
    *out = l.items;
    *count = l.count;
    return true;
}

static uint8_t *fakeRead(const char *location, size_t max, bool whole, size_t *size, uint64_t *total, char *why,
                         size_t why_size)
{
    char path[512];
    g_server.reads++;
    if (g_server.down || !localPath(location, path, sizeof(path))) {
        snprintf(why, why_size, "%s", "down");
        return NULL;
    }
    uint8_t *data = fileReadStart(path, max, size, total);
    if (whole && data && *total > max) {  // As davnet.c: too large to read whole.
        free(data);
        *size = 0;
        return NULL;
    }
    return data;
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

static size_t countNet(const PhotoIndex *index, bool shown)
{
    size_t n = 0;
    for (size_t i = 0; i < index->count; i++)
        n += davIsLocation(index->items[i].path) && (!shown || (index->items[i].w > 0 && index->items[i].error == 0));
    return n;
}

static void testRead(void)
{
    size_t size;
    uint64_t total;
    FileError error;
    fileSetNetReader(NULL);
    CHECK(!fileRead("dav:/top.jpg", 1 << 20, &size, &error) && error == FILE_MISSING);
    fileSetNetReader(fakeRead);
    uint8_t *data = fileRead("dav:/top.jpg", 1 << 20, &size, &error);
    CHECK(data && size > 100 && data[0] == 0xFF);
    free(data);
    CHECK(!fileRead("dav:/top.jpg", 10, &size, &error) && error == FILE_TOO_BIG);
    data = fileReadStart("dav:/Trips/a.jpg", 50, &size, &total);
    CHECK(data && size == 50 && total > 50);
    free(data);
    g_server.down = true;
    CHECK(!fileRead("dav:/top.jpg", 1 << 20, &size, &error) && error == FILE_READ_FAILED);
    g_server.down = false;
}

static void testScan(void)
{
    PhotoIndex none = {0}, index, again;
    volatile bool cancel = false;
    volatile size_t found;
    ScanNetwork report;
    photoScanSetLister(fakeList);
    CHECK(photoScanRunWith(SD, NULL, false, true, &none, &index, &cancel, &found, NULL, &report));
    CHECK(report.asked && report.ok && report.added == 3 && !report.kept);
    CHECK(index.count == 4 && countNet(&index, true) == 3);
    CHECK(photoIndexFind(&index, "dav:/Trips/Snow day/b.png") >= 0 && photoIndexFind(&index, "dav:/.hidden.jpg") < 0);
    long top = photoIndexFind(&index, "dav:/top.jpg");
    CHECK(top >= 0 && index.items[top].mtime == 1700000000);

    // Unchanged: listed again, not read again.
    g_server.reads = 0;
    CHECK(photoScanRunWith(SD, NULL, false, true, &index, &again, &cancel, &found, NULL, &report));
    CHECK(again.count == 4 && g_server.reads == 0);
    photoIndexFree(&again);

    // The server doesn't answer: its photos stay as they were, and why says it.
    g_server.down = true;
    CHECK(photoScanRunWith(SD, NULL, false, true, &index, &again, &cancel, &found, NULL, &report));
    CHECK(!report.ok && report.kept == 3 && countNet(&again, true) == 3 && strstr(report.why, "Nothing answered"));
    photoIndexFree(&again);
    g_server.down = false;

    // Off: not asked, and none of them.
    g_server.lists = 0;
    CHECK(photoScanRunWith(SD, NULL, false, false, &index, &again, &cancel, &found, NULL, &report));
    CHECK(!report.asked && g_server.lists == 0 && again.count == 1);
    photoIndexFree(&again);

    // No lister set: nothing to ask.
    photoScanSetLister(NULL);
    CHECK(photoScanRunWith(SD, NULL, false, true, &none, &again, &cancel, &found, NULL, &report));
    CHECK(!report.ok && again.count == 1);
    photoIndexFree(&again);
    photoIndexFree(&index);
}

void testNetScan(void)
{
    CHECK(system("rm -rf " SERVER " " SD " && mkdir -p " SD " '" SERVER "/Trips/Snow day'") == 0);
    copyFixture("base.jpg", SERVER "/top.jpg");
    copyFixture("base.jpg", SERVER "/.hidden.jpg");
    copyFixture("exif6.jpg", SERVER "/Trips/a.jpg");
    copyFixture("alpha.png", SERVER "/Trips/Snow day/b.png");
    copyFixture("base.jpg", SD "/card.jpg");
    FILE *f = fopen(SERVER "/notes.txt", "w");
    if (f) {
        fputs("not a photo", f);
        fclose(f);
    }
    testRead();
    testScan();
    fileSetNetReader(NULL);
    photoScanSetLister(NULL);
}
