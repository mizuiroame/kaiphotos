// The index and looking for photos, over a folder of the fixtures.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utime.h>

#include "check.h"
#include "civil.h"
#include "console_fs.h"
#include "fileio.h"
#include "fixtures.h"
#include "photoindex.h"
#include "photoscan.h"

#define ROOT TMP_ROOT "/lib"

static int run(const char *command)
{
    return system(command);
}

static void copyFixture(const char *name, const char *to)
{
    size_t size;
    uint8_t *data = fixtureRead(name, &size);
    FILE *f = fopen(to, "wb");
    CHECK(f && fwrite(data, 1, size, f) == size);
    fclose(f);
    free(data);
}

static PhotoIndex sample(int count)
{
    PhotoIndex index = {0};
    snprintf(index.root, sizeof(index.root), "sdmc:/photos");
    for (int i = 0; i < count; i++) {
        char path[64];
        snprintf(path, sizeof(path), "sdmc:/photos/%03d.jpg", (i * 37) % 1000);
        Photo p = {.path = path, .size = i, .mtime = 100 + i, .taken = i % 5 ? i * 1000 : PHOTO_NO_DATE, .w = 4000 + i,
                   .h = 3000, .orientation = (uint8_t)(i % 8 + 1), .type = IMG_JPEG, .date_source = DATE_EXIF};
        CHECK(photoIndexAdd(&index, &p));
    }
    photoIndexSort(&index);
    return index;
}

static void testFile(void)
{
    const char *path = TMP_ROOT "/index.bin";
    PhotoIndex a = sample(100), b;
    CHECK(photoIndexFind(&a, "sdmc:/photos/037.jpg") >= 0 && photoIndexFind(&a, "sdmc:/photos/nope.jpg") < 0);
    CHECK(photoIndexSave(&a, path) && photoIndexLoad(&b, path));
    CHECK(b.count == 100 && strcmp(b.root, a.root) == 0);
    for (size_t i = 0; i < b.count; i++) {
        const Photo *p = &a.items[i], *q = &b.items[i];
        CHECK(strcmp(p->path, q->path) == 0 && p->size == q->size && p->mtime == q->mtime && p->taken == q->taken &&
              p->w == q->w && p->h == q->h && p->orientation == q->orientation && p->date_source == q->date_source);
    }
    photoIndexFree(&b);
    size_t size;
    uint8_t *data = photoIndexWrite(&a, &size);
    for (size_t cut = 0; cut < size; cut += 7)  // Cut short anywhere, or a bit wrong: dropped.
        CHECK(!photoIndexParse(&b, data, cut) && b.count == 0);
    for (size_t at = 0; at < size; at += 11) {
        data[at] ^= 0x40;
        CHECK(!photoIndexParse(&b, data, size) && !b.items);
        data[at] ^= 0x40;
    }
    CHECK(photoIndexParse(&b, data, size));
    photoIndexFree(&b);
    // Right sums, but another version, or more photos than there's room for.
    static const size_t PLACES[] = {4, 8};
    for (int i = 0; i < 2; i++) {
        uint8_t kept = data[PLACES[i]];
        data[PLACES[i]] = 0xFE;
        uint32_t sum = photoIndexSum(data, size - 4);
        for (int k = 0; k < 4; k++)
            data[size - 4 + (size_t)k] = (uint8_t)(sum >> (8 * k));
        CHECK(!photoIndexParse(&b, data, size));
        data[PLACES[i]] = kept;
    }
    free(data);
    photoIndexFree(&a);
    CHECK(!photoIndexLoad(&b, TMP_ROOT "/none.bin"));
    PhotoIndex empty = {0};
    CHECK(photoIndexSave(&empty, path) && photoIndexLoad(&b, path) && b.count == 0);
    Photo no_folder = {.path = (char *)"loose.jpg"};
    CHECK(!photoIndexAdd(&empty, &no_folder));
}

static void testAbout(void)
{
    Photo p = {.path = (char *)"sdmc:/photos/x/a.jpg", .size = 5, .mtime = 6, .w = 400, .h = 300, .orientation = 6};
    int w, h;
    photoUprightSize(&p, &w, &h);
    CHECK(w == 300 && h == 400);
    uint64_t key = photoKey(&p);
    p.mtime = 7;
    CHECK(photoKey(&p) != key);
    char folder[64];
    photoFolder(p.path, folder, sizeof(folder));
    CHECK(strcmp(folder, "sdmc:/photos/x") == 0 && strcmp(photoName(p.path), "a.jpg") == 0);
    CHECK(photoScanName("a.JPG") && photoScanName("b.heic") && !photoScanName("a.txt") && !photoScanName(".hidden.jpg") &&
          !photoScanName("jpg") && !photoScanName("Thumbs.db"));
}

static void makeLibrary(void)
{
    CHECK(run("rm -rf " ROOT " && mkdir -p " ROOT "/trip/day2 " ROOT "/.trash " ROOT "/Nintendo") == 0);
    copyFixture("exif6.jpg", ROOT "/trip/exif6.jpg");
    copyFixture("rgb.png", ROOT "/trip/IMG_20230405_060708.png");
    copyFixture("lossy.webp", ROOT "/trip/day2/plain.webp");
    copyFixture("huge.jpg", ROOT "/trip/day2/huge.jpg");
    copyFixture("brand.heic", ROOT "/phone.heic");
    copyFixture("not.txt", ROOT "/fake.jpg");
    copyFixture("base.jpg", ROOT "/.trash/gone.jpg");
    copyFixture("not.txt", ROOT "/notes.txt");
    copyFixture("base.jpg", ROOT "/Nintendo/own.jpg");
    copyFixture("base.jpg", ROOT "/ni\xC3\xB1o.jpg");  // The console doesn't list it.
    struct utimbuf t = {1700000000, 1700000000};
    utime(ROOT "/trip/day2/plain.webp", &t);
    t.modtime = 100;
    utime(ROOT "/fake.jpg", &t);
}

static const Photo *at(const PhotoIndex *index, const char *path)
{
    long i = photoIndexFind(index, path);
    return i >= 0 ? &index->items[i] : NULL;
}

static void testRun(void)
{
    makeLibrary();
    PhotoIndex none = {0}, index, again;
    volatile bool cancel = false;
    volatile size_t found;
    CHECK(photoScanRun(ROOT "/", NULL, &none, &index, &cancel, &found));
    CHECK(index.count == 7 && found == 7);
    const Photo *p = at(&index, ROOT "/trip/exif6.jpg");
    Civil taken = {2024, 1, 31, 15, 30, 0};
    CHECK(p && p->orientation == 6 && p->date_source == DATE_EXIF && p->taken == civilSeconds(&taken) && p->w == 320);
    p = at(&index, ROOT "/trip/IMG_20230405_060708.png");
    Civil named = {2023, 4, 5, 6, 7, 8};
    CHECK(p && p->date_source == DATE_NAME && p->taken == civilSeconds(&named) && p->type == IMG_PNG);
    p = at(&index, ROOT "/trip/day2/plain.webp");
    CHECK(p && p->date_source == DATE_FILE && p->taken == 1700000000);
    p = at(&index, ROOT "/trip/day2/huge.jpg");
    CHECK(p && p->error == IMG_ERR_TOO_BIG && p->w == 65535);
    p = at(&index, ROOT "/phone.heic");
    CHECK(p && p->error == IMG_ERR_FORMAT && p->type == IMG_HEIC);
    p = at(&index, ROOT "/fake.jpg");
    CHECK(p && p->error == IMG_ERR_FORMAT && p->date_source == DATE_NONE && p->taken == PHOTO_NO_DATE);
    CHECK(!at(&index, ROOT "/.trash/gone.jpg") && !at(&index, ROOT "/notes.txt"));

    // Again: unchanged ones aren't read (a mark in the index stays), a changed one is, a removed one goes.
    index.items[photoIndexFind(&index, ROOT "/trip/exif6.jpg")].orientation = 3;
    index.items[photoIndexFind(&index, ROOT "/phone.heic")].orientation = 4;
    copyFixture("exif8.jpg", ROOT "/trip/exif6.jpg");
    remove(ROOT "/fake.jpg");
    struct utimbuf t = {1800000000, 1800000000};
    utime(ROOT "/trip/exif6.jpg", &t);
    CHECK(photoScanRun(ROOT "/", NULL, &index, &again, &cancel, &found));
    CHECK(again.count == 6 && at(&again, ROOT "/trip/exif6.jpg")->orientation == 8 &&
          at(&again, ROOT "/phone.heic")->orientation == 4);
    photoIndexFree(&again);
    cancel = true;
    CHECK(!photoScanRun(ROOT, NULL, &index, &again, &cancel, &found) && again.count == 0);
    cancel = false;
    CHECK(!photoScanRun(ROOT "/none", NULL, &index, &again, &cancel, &found));
    CHECK(!photoScanRun("", NULL, &index, &again, &cancel, &found));
    photoIndexFree(&index);
}

static void testDeep(void)
{
    char path[PHOTO_PATH_MAX + 200] = ROOT;
    for (int i = 0; i < SCAN_DEPTH_MAX + 4; i++) {
        snprintf(path + strlen(path), sizeof(path) - strlen(path), "/d%d", i);
        mkdir(path, 0777);
        if (i % 4 == 0) {
            char file[PHOTO_PATH_MAX + 260];
            snprintf(file, sizeof(file), "%s/p.jpg", path);
            copyFixture("base.jpg", file);
        }
    }
    PhotoIndex none = {0}, index;
    volatile bool cancel = false;
    volatile size_t found;
    CHECK(photoScanRun(ROOT, NULL, &none, &index, &cancel, &found));
    size_t deep = 0;
    for (size_t i = 0; i < index.count; i++)
        deep += strstr(index.items[i].path, "/d0") != NULL;
    CHECK(deep == 4);  // At 1, 5, 9 and 13: the one at 17 is past the limit.
    photoIndexFree(&index);
}

static void testThread(void)
{
    makeLibrary();
    PhotoIndex none = {0}, index;
    bool ok = false;
    size_t found;
    CHECK(!photoScanTake(&index, &ok));
    CHECK(photoScanStart(ROOT, NULL, false, false, &none) && !photoScanStart(ROOT, NULL, false, false, &none));
    for (int i = 0; i < 500 && photoScanBusy(&found); i++)
        usleep(10000);
    CHECK(photoScanTake(&index, &ok) && ok && index.count == 7);
    CHECK(photoScanStart(ROOT, NULL, false, false, &index));
    photoScanStop();
    CHECK(!photoScanTake(&none, &ok));
    photoIndexFree(&index);
}

void testIndex(void)
{
    CHECK(run("rm -rf " TMP_ROOT " && mkdir -p " TMP_ROOT) == 0);
    testFile();
    testAbout();
}

void testScan(void)
{
    testRun();
    testDeep();
    testThread();
    CHECK(consoleFsRefused() == 0);
}
