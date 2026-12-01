// The pictures' core: what a file is, its limits, and every decoder against
// pictures with marked corners (make_fixtures.py).
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "check.h"
#include "fixtures.h"
#include "img.h"
#include "img_internal.h"
#include "imgscale.h"

#define FULL_W 320
#define FULL_H 200

static bool nearColor(uint32_t p, int r, int g, int b, int slack)
{
    return abs((int)(p & 255) - r) <= slack && abs((int)(p >> 8 & 255) - g) <= slack &&
           abs((int)(p >> 16 & 255) - b) <= slack && p >> 24 == 255;
}

static ImgError decodeFile(const char *name, const ImgRequest *r, ImgPixels *px)
{
    size_t size;
    uint8_t *data = fixtureRead(name, &size);
    ImgError e = imgDecode(data, size, r, px);
    free(data);
    return e;
}

static void checkCorners(const char *name, const ImgPixels *px, int slack)
{
    int failures = g_failures;
    int in = px->w / 20;
    CHECK(nearColor(px->px[in * px->w + in], 255, 0, 0, slack));
    CHECK(nearColor(px->px[in * px->w + px->w - 1 - in], 0, 255, 0, slack));
    CHECK(nearColor(px->px[(px->h - 1 - in) * px->w + in], 0, 0, 255, slack));
    CHECK(nearColor(px->px[(px->h - 1 - in) * px->w + px->w - 1 - in], 255, 255, 255, slack));
    if (g_failures != failures)
        fprintf(stderr, "  ... in %s\n", name);
}

static void testScaler(void)
{
    // Averages exactly: a 4 x 2 ramp to 2 x 1, and a flat color at any size.
    uint8_t rows[2][16];
    for (int y = 0; y < 2; y++)
        for (int x = 0; x < 4; x++)
            memset(&rows[y][x * 4], x * 40 + y * 10, 4);
    uint32_t out[2];
    ImgScaler s;
    CHECK(imgScalerInit(&s, 4, 2, out, 2, 1));
    imgScalerRow(&s, rows[0]);
    imgScalerRow(&s, rows[1]);
    imgScalerRow(&s, rows[1]);  // One too many: ignored.
    imgScalerFree(&s);
    CHECK(nearColor(out[0], 25, 25, 25, 0) && nearColor(out[1], 105, 105, 105, 0));
    static uint8_t flat[640 * 4];
    memset(flat, 200, sizeof(flat));
    for (int sw = 1; sw <= 640; sw += 71)
        for (int ow = 1; ow <= sw; ow += 37)
            for (int sh = 1; sh <= 40; sh += 13)
                for (int oh = 1; oh <= sh; oh += 5) {
                    uint32_t *px = calloc((size_t)ow * oh, 4);
                    CHECK(imgScalerInit(&s, sw, sh, px, ow, oh));
                    for (int y = 0; y < sh; y++)
                        imgScalerRow(&s, flat);
                    imgScalerFree(&s);
                    bool ok = true;
                    for (int i = 0; i < ow * oh; i++)
                        ok = ok && nearColor(px[i], 200, 200, 200, 1);
                    CHECK(ok);
                    free(px);
                }
    CHECK(!imgScalerInit(&s, 4, 4, out, 5, 4));  // Never bigger.
    CHECK(!imgScalerInit(&s, 4, 4, out, 0, 4));
}

static void testProbe(void)
{
    static const struct {
        const char *name;
        ImgError error;
        ImgType type;
        bool progressive, interlaced, lossless, alpha, animated, exif;
    } FILES[] = {
        {"base.jpg", IMG_OK, IMG_JPEG, 0, 0, 0, 0, 0, 0},       {"exif6.jpg", IMG_OK, IMG_JPEG, 0, 0, 0, 0, 0, 1},
        {"progressive.jpg", IMG_OK, IMG_JPEG, 1, 0, 0, 0, 0, 0}, {"rgb.png", IMG_OK, IMG_PNG, 0, 0, 0, 0, 0, 0},
        {"alpha.png", IMG_OK, IMG_PNG, 0, 0, 0, 1, 0, 0},       {"interlaced.png", IMG_OK, IMG_PNG, 0, 1, 0, 0, 0, 0},
        {"exif.png", IMG_OK, IMG_PNG, 0, 0, 0, 0, 0, 1},        {"lossy.webp", IMG_OK, IMG_WEBP, 0, 0, 0, 0, 0, 0},
        {"lossless.webp", IMG_OK, IMG_WEBP, 0, 0, 1, 0, 0, 0},  {"alpha.webp", IMG_OK, IMG_WEBP, 0, 0, 0, 1, 0, 0},
        {"exif.webp", IMG_OK, IMG_WEBP, 0, 0, 0, 0, 0, 1},      {"anim.webp", IMG_OK, IMG_WEBP, 0, 0, 0, 0, 1, 0},
        {"still.gif", IMG_OK, IMG_GIF, 0, 0, 0, 1, 0, 0},       {"brand.heic", IMG_ERR_FORMAT, IMG_HEIC, 0, 0, 0, 0, 0, 0},
        {"brand.avif", IMG_ERR_FORMAT, IMG_AVIF, 0, 0, 0, 0, 0, 0}, {"not.txt", IMG_ERR_FORMAT, IMG_UNKNOWN, 0, 0, 0, 0, 0, 0},
    };
    for (size_t i = 0; i < sizeof(FILES) / sizeof(FILES[0]); i++) {
        size_t size;
        uint8_t *data = fixtureRead(FILES[i].name, &size);
        ImgInfo info;
        int failures = g_failures;
        CHECK(imgProbe(data, size, &info) == FILES[i].error && info.type == FILES[i].type);
        if (FILES[i].error == IMG_OK) {
            CHECK(info.w == FULL_W && info.h == FULL_H && info.progressive == FILES[i].progressive);
            CHECK(info.interlaced == FILES[i].interlaced && info.lossless == FILES[i].lossless);
            CHECK(info.alpha == FILES[i].alpha && info.animated == FILES[i].animated);
            CHECK((info.exif_size > 0) == FILES[i].exif);
            // Any cut of it: an answer, and never a read past the end (ASan).
            for (size_t cut = 0; cut < size && cut < 700; cut++) {
                uint8_t *part = malloc(cut ? cut : 1);
                memcpy(part, data, cut);
                imgProbe(part, cut, &info);
                CHECK(info.exif_size == 0 || info.exif_offset + info.exif_size <= cut);
                free(part);
            }
        }
        if (failures != g_failures)
            fprintf(stderr, "  ... in %s\n", FILES[i].name);
        free(data);
    }
    CHECK(imgTypeShown(IMG_GIF) && !imgTypeShown(IMG_HEIC) && strcmp(imgTypeName(IMG_WEBP), "WebP") == 0);
    CHECK(strcmp(imgTypeName((ImgType)99), "?") == 0);
}

static void testLimits(void)
{
    ImgRequest fit = {.max_w = 1920, .max_h = 1080};
    uint64_t peak;
    ImgInfo i = {.type = IMG_JPEG, .w = 12000, .h = 9000};
    CHECK(imgCheckLimits(&i, &fit, &peak) == IMG_OK && peak < (40u << 20));  // 108 MP, baseline: little memory.
    i.w = 40000;
    CHECK(imgCheckLimits(&i, &fit, &peak) == IMG_ERR_TOO_BIG);
    i = (ImgInfo){.type = IMG_JPEG, .w = 30000, .h = 9000};
    CHECK(imgCheckLimits(&i, &fit, &peak) == IMG_ERR_TOO_BIG);  // 270 MP.
    i = (ImgInfo){.type = IMG_JPEG, .w = 8000, .h = 6000, .progressive = true, .coefficients = 144000000};
    CHECK(imgCheckLimits(&i, &fit, &peak) == IMG_OK && peak > 144000000);
    i.coefficients = 500000000;
    CHECK(imgCheckLimits(&i, &fit, &peak) == IMG_ERR_TOO_BIG);
    i = (ImgInfo){.type = IMG_PNG, .w = 9000, .h = 9000};
    CHECK(imgCheckLimits(&i, &fit, &peak) == IMG_OK && peak < (40u << 20));
    i.interlaced = true;
    CHECK(imgCheckLimits(&i, &fit, &peak) == IMG_ERR_TOO_BIG);
    i = (ImgInfo){.type = IMG_WEBP, .w = 9000, .h = 9000, .lossless = true};
    CHECK(imgCheckLimits(&i, &fit, &peak) == IMG_ERR_TOO_BIG);
    i = (ImgInfo){.type = IMG_GIF, .w = 5000, .h = 5000};
    CHECK(imgCheckLimits(&i, &fit, &peak) == IMG_ERR_TOO_BIG);
    i = (ImgInfo){.type = IMG_JPEG};
    CHECK(imgCheckLimits(&i, &fit, &peak) == IMG_ERR_DAMAGED);

    ImgPixels px;
    CHECK(decodeFile("huge.jpg", &fit, &px) == IMG_ERR_TOO_BIG);
    CHECK(decodeFile("huge_progressive.jpg", &fit, &px) == IMG_ERR_TOO_BIG);
    CHECK(decodeFile("not.txt", &fit, &px) == IMG_ERR_FORMAT);
    CHECK(decodeFile("brand.heic", &fit, &px) == IMG_ERR_FORMAT);
    CHECK(px.px == NULL);
    CHECK(imgDecode(NULL, (size_t)IMG_FILE_MAX + 1, &fit, &px) == IMG_ERR_TOO_BIG);
    ImgRequest nothing = {0};
    CHECK(decodeFile("base.jpg", &nothing, &px) == IMG_ERR_DAMAGED);
}

static const char *const SHOWN[] = {"base.jpg", "full.jpg", "progressive.jpg", "exif6.jpg", "cmyk.jpg", "rgb.png",
                                    "palette.png", "interlaced.png", "lossy.webp", "lossless.webp", "anim.webp",
                                    "still.gif", "anim.gif", "exif.webp", "exif.png"};
#define SHOWN_COUNT (sizeof(SHOWN) / sizeof(SHOWN[0]))

static void testWhole(void)
{
    for (size_t i = 0; i < SHOWN_COUNT; i++) {
        for (int max = FULL_W * 2; max >= 20; max = max * 2 / 3) {
            ImgRequest r = {.max_w = max, .max_h = max};
            ImgPixels px;
            ImgError e = decodeFile(SHOWN[i], &r, &px);
            CHECK(e == IMG_OK);
            if (e != IMG_OK) {
                fprintf(stderr, "  ... %s at %d: %d\n", SHOWN[i], max, e);
                continue;
            }
            int w = max < FULL_W ? max : FULL_W;
            CHECK(px.w == w && abs(px.h - FULL_H * w / FULL_W) <= 1 && px.src_w == FULL_W && px.src_h == FULL_H);
            if (max >= 80)
                checkCorners(SHOWN[i], &px, strstr(SHOWN[i], "cmyk") ? 60 : 24);
            imgPixelsFree(&px);
        }
    }
    ImgRequest r = {.max_w = 100, .max_h = 100};
    ImgPixels px;
    CHECK(decodeFile("gray.jpg", &r, &px) == IMG_OK && (px.px[0] & 255) == (px.px[0] >> 8 & 255));
    imgPixelsFree(&px);
    CHECK(decodeFile("gray16.png", &r, &px) == IMG_OK && (px.px[500] & 255) == (px.px[500] >> 16 & 255));
    imgPixelsFree(&px);
    CHECK(decodeFile("odd.jpg", &r, &px) == IMG_OK && px.w == 100 && px.h == 61);
    imgPixelsFree(&px);
    // Alpha lies over the gray: see-through at the top, solid at the bottom.
    static const char *const ALPHA[] = {"alpha.png", "alpha.webp"};
    for (int i = 0; i < 2; i++) {
        ImgRequest full = {.max_w = FULL_W, .max_h = FULL_H};
        CHECK(decodeFile(ALPHA[i], &full, &px) == IMG_OK);
        if (px.px) {
            CHECK(nearColor(px.px[160], 0x60, 0x60, 0x60, 6));
            CHECK(nearColor(px.px[198 * FULL_W + FULL_W - 3], 255, 255, 255, 8));
        }
        imgPixelsFree(&px);
    }
}

static void testCover(void)
{
    for (size_t i = 0; i < SHOWN_COUNT; i++) {
        ImgRequest r = {.max_w = 64, .max_h = 64, .cover = true};
        ImgPixels px;
        CHECK(decodeFile(SHOWN[i], &r, &px) == IMG_OK);
        CHECK(px.w == 64 && px.h == 64 && px.src_w == FULL_H && px.src_h == FULL_H);
        // The middle: no marks in its top corners' middle, and the gradient's red grows across.
        if (px.px)
            CHECK((px.px[32 * 64 + 60] & 255) > (px.px[32 * 64 + 4] & 255) + 60);
        imgPixelsFree(&px);
    }
    ImgRequest big = {.max_w = 1000, .max_h = 1000, .cover = true};
    ImgPixels px;
    CHECK(decodeFile("base.jpg", &big, &px) == IMG_OK && px.w == FULL_H && px.h == FULL_H);  // Never bigger.
    imgPixelsFree(&px);
}

// A region must show what the whole picture shows there.
static void compareRegion(const char *name, const ImgPixels *whole, const ImgRequest *r)
{
    ImgPixels px;
    ImgError e = decodeFile(name, r, &px);
    CHECK(e == IMG_OK);
    if (e != IMG_OK) {
        fprintf(stderr, "  ... %s region %d,%d %dx%d/%d: %d\n", name, r->rx, r->ry, r->rw, r->rh, r->denom, e);
        return;
    }
    CHECK(px.src_x % 8 == 0 && px.src_y % 8 == 0 && px.src_x <= r->rx && px.src_y <= r->ry);
    CHECK(px.w == (px.src_w + r->denom - 1) / r->denom && px.h == (px.src_h + r->denom - 1) / r->denom);
    double off = 0;
    for (int y = 2; y < px.h - 2; y++)
        for (int x = 2; x < px.w - 2; x++) {
            uint32_t a = px.px[y * px.w + x];
            uint32_t b = whole->px[(px.src_y + y * r->denom) * whole->w + px.src_x + x * r->denom];
            off += abs((int)(a & 255) - (int)(b & 255)) + abs((int)(a >> 8 & 255) - (int)(b >> 8 & 255));
        }
    int counted = px.w >= 16 && px.h >= 16 ? (px.w - 4) * (px.h - 4) : 0;  // Smaller, an edge says too much.
    CHECK(counted <= 0 || off / counted < (r->denom > 2 ? 14 : 7));
    if (counted > 0 && off / counted >= (r->denom > 2 ? 14 : 7))
        fprintf(stderr, "  ... %s region %d,%d %dx%d/%d: off by %.1f\n", name, r->rx, r->ry, r->rw, r->rh, r->denom,
                off / counted);
    imgPixelsFree(&px);
}

static void testRegions(void)
{
    static const int RECTS[][4] = {{0, 0, 64, 64}, {100, 50, 120, 80}, {300, 180, 100, 100}, {8, 0, 320, 8},
                                   {17, 33, 200, 160}, {0, 0, 320, 200}, {312, 192, 8, 8}};
    for (size_t i = 0; i < SHOWN_COUNT; i++) {
        ImgRequest all = {.max_w = FULL_W, .max_h = FULL_H};
        ImgPixels whole;
        if (decodeFile(SHOWN[i], &all, &whole) != IMG_OK)
            continue;
        for (size_t k = 0; k < sizeof(RECTS) / sizeof(RECTS[0]); k++)
            for (int denom = 1; denom <= 8; denom *= 2) {
                ImgRequest r = {.rx = RECTS[k][0], .ry = RECTS[k][1], .rw = RECTS[k][2], .rh = RECTS[k][3], .denom = denom};
                compareRegion(SHOWN[i], &whole, &r);
            }
        imgPixelsFree(&whole);
    }
    ImgRequest outside = {.rx = 5000, .ry = 5000, .rw = 10, .rh = 10, .denom = 1};
    ImgPixels px;
    CHECK(decodeFile("base.jpg", &outside, &px) == IMG_ERR_DAMAGED);
    ImgRequest wide = {.rx = 0, .ry = 0, .rw = 6000, .rh = 100, .denom = 1};
    ImgInfo info = {.w = 6000, .h = 100};
    ImgPlan plan;
    CHECK(!imgPlan(&info, &wide, &plan));  // Over an output's side.
}

static void testDamage(void)
{
    static const char *const FILES[] = {"base.jpg", "progressive.jpg", "rgb.png", "interlaced.png", "lossy.webp",
                                        "lossless.webp", "anim.webp", "still.gif"};
    for (size_t i = 0; i < sizeof(FILES) / sizeof(FILES[0]); i++) {
        size_t size;
        uint8_t *data = fixtureRead(FILES[i], &size);
        for (size_t cut = 0; cut < size; cut += 1 + size / 40) {  // Cut short anywhere.
            uint8_t *part = malloc(cut ? cut : 1);
            memcpy(part, data, cut);
            ImgRequest r = {.max_w = 64, .max_h = 64};
            ImgPixels px;
            ImgError e = imgDecode(part, cut, &r, &px);
            CHECK(e == IMG_OK ? px.px != NULL : px.px == NULL);
            imgPixelsFree(&px);
            free(part);
        }
        free(data);
    }
}

// 1000 and more passes of nothing over a big picture: refused soon, not after minutes.
static void testScans(void)
{
    size_t size;
    uint8_t *data = fixtureRead("progressive.jpg", &size);
    size_t sos = 0;
    while (!(data[sos] == 0xFF && data[sos + 1] == 0xDA))
        sos++;
    static const uint8_t SCAN[] = {0xFF, 0xDA, 0, 8, 1, 1, 0, 1, 5, 0, 0};  // Coefficients 1 to 5 of component 1, no data.
    size_t total = sos + 2000 * sizeof(SCAN) + 2;
    uint8_t *bomb = malloc(total);
    memcpy(bomb, data, sos);
    for (int i = 0; i < 2000; i++)
        memcpy(bomb + sos + (size_t)i * sizeof(SCAN), SCAN, sizeof(SCAN));
    bomb[total - 2] = 0xFF, bomb[total - 1] = 0xD9;
    ImgRequest r = {.max_w = 64, .max_h = 64, .time_limit_ms = 60000};
    ImgPixels px;
    uint64_t start = imgNowMs();
    CHECK(imgDecode(bomb, total, &r, &px) == IMG_ERR_DAMAGED);
    CHECK(imgNowMs() - start < 20000);
    free(bomb);
    free(data);
}

static void testStopping(void)
{
    static const char *const FILES[] = {"big.jpg", "progressive.jpg", "rgb.png", "interlaced.png", "lossy.webp"};
    volatile bool cancel = true;
    for (size_t i = 0; i < sizeof(FILES) / sizeof(FILES[0]); i++) {
        ImgRequest r = {.max_w = 64, .max_h = 64, .cancel = &cancel};
        ImgPixels px;
        CHECK(decodeFile(FILES[i], &r, &px) == IMG_ERR_CANCELLED && !px.px);
    }
}

static void testEncode(void)
{
    ImgRequest r = {.max_w = 160, .max_h = 160};
    ImgPixels px, back;
    CHECK(decodeFile("base.jpg", &r, &px) == IMG_OK);
    uint8_t *jpeg;
    size_t size;
    CHECK(imgEncodeJpeg(px.px, px.w, px.h, 85, &jpeg, &size) && size > 500);
    CHECK(imgDecode(jpeg, size, &r, &back) == IMG_OK && back.w == px.w && back.h == px.h);
    checkCorners("encoded", &back, 30);
    imgPixelsFree(&back);
    imgPixelsFree(&px);
    free(jpeg);
    CHECK(!imgEncodeJpeg(NULL, 10, 10, 85, &jpeg, &size) && !jpeg);
}

void testImg(void)
{
    testScaler();
    testProbe();
    testLimits();
    testWhole();
    testCover();
    testRegions();
    testDamage();
    testScans();
    testStopping();
    testEncode();
}
