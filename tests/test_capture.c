// The console's captures on the microSD (capture.h): their names and dates,
// looking for them beside the library, and their album.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <utime.h>

#include "album.h"
#include "capture.h"
#include "check.h"
#include "civil.h"
#include "fixtures.h"
#include "photoscan.h"
#include "timeline.h"

#define LIB TMP_ROOT "/caplib"
#define ALBUM TMP_ROOT "/capalbum"

static void testNames(void)
{
    CHECK(captureIsPath("sdmc:/Nintendo/Album/2025/06/15/x.jpg") && captureIsPath("SDMC:/nintendo/album/x.jpg"));
    CHECK(!captureIsPath("sdmc:/Nintendo/Album") && !captureIsPath("sdmc:/Nintendo/Album/") &&
          !captureIsPath("sdmc:/Nintendo/Albums/x.jpg") && !captureIsPath("sdmc:/photos/x.jpg") &&
          !captureIsPath(NULL));
    CHECK(captureIsRoot(CAPTURE_ROOT) && captureIsRoot("sdmc:/Nintendo/Album//") && !captureIsRoot("sdmc:/Nintendo") &&
          !captureIsRoot("sdmc:/Nintendo/Album/2025") && !captureIsRoot(NULL));

    int64_t when = 0;
    Civil c = {2025, 6, 15, 18, 30, 21};
    CHECK(captureDateFromName("2025061518302100-0123456789ABCDEF0123456789ABCDEF.jpg", &when) &&
          when == civilSeconds(&c));
    CHECK(captureDateFromName("2025061518302199-57B4628D2267231D57E0FC1078C0596D.jpg", &when));
    CHECK(!captureDateFromName("20250615183021-0123.jpg", &when));        // Too short.
    CHECK(!captureDateFromName("2025061518302100.jpg", &when));           // No title.
    CHECK(!captureDateFromName("2025133118302100-0123.jpg", &when));      // A month 13.
    CHECK(!captureDateFromName("2025063118302100-0123.jpg", &when));      // The 31st of June.
    CHECK(!captureDateFromName("2025061525302100-0123.jpg", &when));      // Hour 25.
    CHECK(!captureDateFromName("1985061518302100-0123.jpg", &when));      // Before the consoles.
    CHECK(!captureDateFromName("IMG_20250615_183021.jpg", &when) && !captureDateFromName("", &when) &&
          !captureDateFromName(NULL, &when));

    CHECK(captureScanBeside("sdmc:/photos") && captureScanBeside("sdmc:/") && captureScanBeside("sdmc:") &&
          captureScanBeside("") && captureScanBeside("sdmc:/Nintendo2"));
    CHECK(!captureScanBeside("sdmc:/Nintendo") && !captureScanBeside("sdmc:/nintendo/album/2025") &&
          !captureScanBeside("sdmc:/Nintendo/Album/"));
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

static const Photo *named(const PhotoIndex *index, const char *path)
{
    long i = photoIndexFind(index, path);
    return i >= 0 ? &index->items[i] : NULL;
}

static void makeFolders(void)
{
    CHECK(system("rm -rf " LIB " " ALBUM " && mkdir -p " LIB " " ALBUM "/2025/06/15 " ALBUM "/Extra") == 0);
    copyFixture("base.jpg", LIB "/mine.jpg");
    copyFixture("exif6.jpg", ALBUM "/2025/06/15/2025061518302100-0123456789ABCDEF0123456789ABCDEF.jpg");
    copyFixture("rgb.png", ALBUM "/2025/06/15/2025061518302200-0123456789ABCDEF0123456789ABCDEF.png");
    copyFixture("not.txt", ALBUM "/2025/06/15/2025061518302300-0123456789ABCDEF0123456789ABCDEF.mp4");
    copyFixture("base.jpg", ALBUM "/Extra/odd name (1).jpg");
    struct utimbuf t = {1750000000, 1750000000};
    utime(ALBUM "/Extra/odd name (1).jpg", &t);
}

static void testScan(void)
{
    makeFolders();
    PhotoIndex none = {0}, index;
    volatile bool cancel = false;
    volatile size_t found;
    CHECK(photoScanRun(LIB, ALBUM, &none, &index, &cancel, &found));
    CHECK(index.count == 4 && found == 4);  // The video isn't listed.
    Civil c = {2025, 6, 15, 18, 30, 21};
    const Photo *p = named(&index, ALBUM "/2025/06/15/2025061518302100-0123456789ABCDEF0123456789ABCDEF.jpg");
    CHECK(p && p->date_source == DATE_NAME && p->taken == civilSeconds(&c));  // Its name, before its EXIF.
    p = named(&index, ALBUM "/Extra/odd name (1).jpg");
    CHECK(p && p->date_source == DATE_FILE && p->taken == 1750000000);
    photoIndexFree(&index);

    // No Album, or the library in it: the library alone, once each.
    CHECK(photoScanRun(LIB, TMP_ROOT "/no_album", &none, &index, &cancel, &found) && index.count == 1);
    photoIndexFree(&index);
    CHECK(photoScanRun(ALBUM, ALBUM, &none, &index, &cancel, &found) && index.count == 3);
    for (size_t i = 1; i < index.count; i++)
        CHECK(strcmp(index.items[i - 1].path, index.items[i].path) < 0);
    photoIndexFree(&index);
    // No library: nothing, even with captures.
    CHECK(!photoScanRun(TMP_ROOT "/no_lib", ALBUM, &none, &index, &cancel, &found));
}

static void add(PhotoIndex *index, const char *path, int64_t taken)
{
    Photo p = {.path = (char *)path, .taken = taken, .orientation = 1};
    CHECK(photoIndexAdd(index, &p));
}

static void testAlbum(void)
{
    PhotoIndex index = {0};
    add(&index, "sdmc:/photos/a/one.jpg", 100);
    add(&index, "sdmc:/photos/two.jpg", 50);
    add(&index, "sdmc:/Nintendo/Album/2025/06/15/2025061518302100-0123.jpg", 10);
    add(&index, "sdmc:/Nintendo/Album/2025/06/16/2025061618302100-0123.jpg", 20);
    add(&index, "sdmc:/Nintendo/Album/loose.png", 5);
    photoIndexSort(&index);
    AlbumList list;
    CHECK(albumListBuild(&list, &index, true) && list.count == 3);
    CHECK(captureIsRoot(list.items[0].path) && list.items[0].count == 3 && list.items[0].newest == 20);
    CHECK(strcmp(list.items[1].path, "sdmc:/photos/a") == 0 && strcmp(list.items[2].path, "sdmc:/photos") == 0);
    albumListFree(&list);
    CHECK(albumListBuild(&list, &index, false) && list.count == 2 && !captureIsRoot(list.items[0].path));
    albumListFree(&list);
    CHECK(albumListInside(&list, &index, "sdmc:/") && list.count == 1 && strcmp(list.items[0].name, "photos") == 0);
    albumListFree(&list);
    PhotoList photos;
    CHECK(photoListBuild(&photos, &index, ORDER_NEWEST, GROUP_NONE, albumHas, CAPTURE_ROOT) && photos.count == 3);
    photoListFree(&photos);
    CHECK(photoListBuild(&photos, &index, ORDER_NEWEST, GROUP_NONE, albumHas, "sdmc:/") && photos.count == 0);
    photoListFree(&photos);

    PhotoIndex only = {0};  // Only captures: their album alone.
    add(&only, "sdmc:/Nintendo/Album/x.jpg", 1);
    CHECK(albumListBuild(&list, &only, true) && list.count == 1 && list.items[0].count == 1);
    albumListFree(&list);
    photoIndexFree(&only);
    photoIndexFree(&index);
}

void testCapture(void)
{
    testNames();
    testScan();
    testAlbum();
}
