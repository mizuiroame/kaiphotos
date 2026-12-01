// EXIF, dates and orientations.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "civil.h"
#include "exif.h"
#include "fixtures.h"
#include "img.h"
#include "orient.h"

static int64_t at(int y, int mo, int d, int h, int mi, int s)
{
    Civil c = {y, mo, d, h, mi, s};
    return civilSeconds(&c);
}

static void testCivil(void)
{
    CHECK(at(1970, 1, 1, 0, 0, 0) == 0);
    CHECK(at(2024, 2, 29, 12, 0, 0) == 1709208000);
    CHECK(at(1969, 12, 31, 23, 59, 59) == -1);
    for (int64_t s = -2208988800; s < 7258118400; s += 86400 * 37 + 12345) {
        Civil c = civilFrom(s);
        CHECK(civilValid(&c) && civilSeconds(&c) == s);
    }
    Civil bad[] = {{2023, 2, 29, 0, 0, 0}, {2024, 13, 1, 0, 0, 0}, {2024, 0, 1, 0, 0, 0}, {2024, 6, 31, 0, 0, 0},
                   {1800, 1, 1, 0, 0, 0},  {2024, 1, 1, 24, 0, 0}, {2024, 1, 0, 0, 0, 0}, {1900, 2, 29, 0, 0, 0}};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
        CHECK(!civilValid(&bad[i]));
    Civil leap = {2000, 2, 29, 0, 0, 0};
    CHECK(civilValid(&leap));
}

static void testNames(void)
{
    static const struct {
        const char *name;
        int y, mo, d, h, mi, s;  // y 0: no date.
    } NAMES[] = {
        {"IMG_20240131_153000.jpg", 2024, 1, 31, 15, 30, 0}, {"PXL_20231105_081502123.jpg", 2023, 11, 5, 8, 15, 2},
        {"2024-01-31 15.30.07.jpg", 2024, 1, 31, 15, 30, 7}, {"IMG-20240131-WA0001.jpg", 2024, 1, 31, 0, 0, 0},
        {"Screenshot_2022-12-25-10-11-12.png", 2022, 12, 25, 10, 11, 12}, {"20200229.webp", 2020, 2, 29, 0, 0, 0},
        {"DSC_0042.JPG", 0, 0, 0, 0, 0, 0},   {"IMG_20241331_000000.jpg", 0, 0, 0, 0, 0, 0},
        {"123456789012.jpg", 0, 0, 0, 0, 0, 0}, {"", 0, 0, 0, 0, 0, 0}, {"2024-13-01.jpg", 0, 0, 0, 0, 0, 0},
        {"19700101.jpg", 0, 0, 0, 0, 0, 0},   {"IMG_20240131_996000.jpg", 2024, 1, 31, 0, 0, 0},
        {"IMG_20240131_15.jpg", 2024, 1, 31, 0, 0, 0},
    };
    for (size_t i = 0; i < sizeof(NAMES) / sizeof(NAMES[0]); i++) {
        int64_t s = -5;
        bool has = civilFromName(NAMES[i].name, &s);
        CHECK(has == (NAMES[i].y != 0));
        if (has)
            CHECK(s == at(NAMES[i].y, NAMES[i].mo, NAMES[i].d, NAMES[i].h, NAMES[i].mi, NAMES[i].s));
        else
            CHECK(s == -5);
    }
}

static void testOrient(void)
{
    for (int o = 1; o <= 8; o++) {
        float w = 300, h = 200, uw = orientSwaps(o) ? h : w, uh = orientSwaps(o) ? w : h;
        for (int i = 0; i < 20; i++) {
            float x = (float)(i * 37 % 300), y = (float)(i * 53 % 200), ux, uy, bx, by;
            orientToUpright(o, w, h, x, y, &ux, &uy);
            CHECK(ux >= 0 && uy >= 0 && ux <= uw && uy <= uh);
            orientToStored(o, w, h, ux, uy, &bx, &by);
            CHECK(fabsf(bx - x) < 0.01f && fabsf(by - y) < 0.01f);
            // A quarter turn more: what was at (ux, uy) is at (uh - uy, ux).
            float tx, ty;
            orientToUpright(orientTurned(o), w, h, x, y, &tx, &ty);
            CHECK(fabsf(tx - (uh - uy)) < 0.01f && fabsf(ty - ux) < 0.01f);
        }
        CHECK(orientTurned(orientTurned(orientTurned(orientTurned(o)))) == o);
    }
    CHECK(orientClean(0) == 1 && orientClean(9) == 1 && orientClean(-3) == 1 && orientClean(6) == 6);
    float ux, uy;
    orientToUpright(6, 300, 200, 0, 0, &ux, &uy);  // Turned right: the stored top left goes to the top right.
    CHECK(ux == 200 && uy == 0);
}

static void checkExif(const char *name)
{
    size_t size;
    uint8_t *data = fixtureRead(name, &size);
    ExifInfo e;
    CHECK(exifParse(data, size, &e));
    CHECK(e.orientation == 6 && e.has_taken && e.taken == at(2024, 1, 31, 15, 30, 0));
    CHECK(e.has_offset && e.offset_minutes == 330);
    CHECK(strcmp(e.make, "Mizu Cams") == 0 && strcmp(e.model, "Pebble 7") == 0 && strcmp(e.lens, "Lens 24") == 0);
    CHECK(fabs(e.exposure - 0.004) < 1e-9 && fabs(e.f_number - 1.8) < 1e-9 && e.iso == 400 && fabs(e.focal_mm - 6.7) < 1e-9);
    CHECK(e.has_gps && fabs(e.latitude + 4.60833) < 1e-3 && fabs(e.longitude + 74.08166) < 1e-3);
    CHECK(e.thumb_size > 100 && e.thumb_offset + e.thumb_size <= size && data[e.thumb_offset] == 0xFF);
    ImgRequest r = {.max_w = 400, .max_h = 400};
    ImgPixels px;
    CHECK(imgDecode(data + e.thumb_offset, e.thumb_size, &r, &px) == IMG_OK && px.w == 160);
    imgPixelsFree(&px);
    for (size_t cut = 0; cut < size && cut < 1200; cut++) {  // Any cut: no read past it (ASan).
        uint8_t *part = malloc(cut ? cut : 1);
        memcpy(part, data, cut);
        exifParse(part, cut, &e);
        CHECK(e.orientation >= 1 && e.orientation <= 8 && (!e.thumb_size || e.thumb_offset + e.thumb_size <= cut));
        free(part);
    }
    free(data);
}

static void testExifOdd(void)
{
    ExifInfo e;
    size_t size;
    uint8_t *data = fixtureRead("exif_nodate.bin", &size);
    CHECK(exifParse(data, size, &e) && !e.has_taken && !e.has_offset && !e.has_gps && !e.thumb_size);
    free(data);
    // Lists that point at each other and at themselves: read once each, and done.
    uint8_t loop[64] = "II*\0\x08\0\0\0\x02\0";
    static const uint8_t ENTRIES[] = {0x69, 0x87, 4, 0, 1, 0, 0, 0, 8, 0, 0, 0, 0x25, 0x88, 4, 0, 1, 0, 0, 0, 8, 0, 0, 0, 8, 0, 0, 0};
    memcpy(loop + 10, ENTRIES, sizeof(ENTRIES));
    CHECK(exifParse(loop, sizeof(loop), &e) && e.orientation == 1);
    // An orientation of 9, a count that overflows, an unknown type.
    uint8_t odd[64] = "II*\0\x08\0\0\0\x03\0\x12\x01\x03\0\x01\0\0\0\x09";
    memcpy(odd + 22, "\x0F\x01\x05\0\xFF\xFF\xFF\xFF\x08\0\0\0", 12);
    memcpy(odd + 34, "\x10\x01\x63\0\x01\0\0\0\x08\0\0\0", 12);
    CHECK(exifParse(odd, sizeof(odd), &e) && e.orientation == 1 && !e.make[0] && !e.model[0]);
    CHECK(!exifParse((const uint8_t *)"not exif at all", 15, &e) && e.orientation == 1);
    CHECK(!exifParse(NULL, 0, &e));
}

static void testOrientationsInFiles(void)
{
    for (int o = 1; o <= 8; o++) {
        char name[32];
        snprintf(name, sizeof(name), "exif%d.jpg", o);
        size_t size;
        uint8_t *data = fixtureRead(name, &size);
        ImgInfo info;
        ExifInfo e;
        CHECK(imgProbe(data, size, &info) == IMG_OK && info.exif_size > 0);
        CHECK(exifParse(data + info.exif_offset, info.exif_size, &e) && e.orientation == o);
        free(data);
    }
    static const struct {
        const char *name;
        int orientation;
    } OTHERS[] = {{"exif.png", 3}, {"exif.webp", 8}};
    for (int i = 0; i < 2; i++) {
        size_t size;
        uint8_t *data = fixtureRead(OTHERS[i].name, &size);
        ImgInfo info;
        ExifInfo e;
        CHECK(imgProbe(data, size, &info) == IMG_OK);
        CHECK(exifParse(data + info.exif_offset, info.exif_size, &e) && e.orientation == OTHERS[i].orientation);
        free(data);
    }
}

void testMeta(void)
{
    testCivil();
    testNames();
    testOrient();
    checkExif("exif.bin");
    checkExif("exif_big.bin");
    testExifOdd();
    testOrientationsInFiles();
}
