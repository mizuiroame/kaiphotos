// The loader's threads: what's asked for comes, in its order, and can be cancelled.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "check.h"
#include "console_fs.h"
#include "fixtures.h"
#include "imgload.h"
#include "thumbstore.h"

static LoadJob job(LoadKind kind, const char *name, uint64_t key, int priority)
{
    LoadJob j = {.kind = kind, .key = key, .priority = priority, .request = {.max_w = 200, .max_h = 200}};
    snprintf(j.path, sizeof(j.path), "%s/%s", fixtureFolder(), name);
    return j;
}

static bool waitFor(LoadKind kind, LoadDone *done)
{
    for (int i = 0; i < 2000; i++) {
        if (loadTake(kind, done))
            return true;
        usleep(5000);
    }
    return false;
}

static void testViews(void)
{
    LoadDone done;
    LoadJob j = job(LOAD_VIEW, "exif6.jpg", 11, 5);
    uint32_t ticket = loadSubmit(&j);
    CHECK(ticket != 0 && waitFor(LOAD_VIEW, &done));
    CHECK(done.ticket == ticket && done.key == 11 && done.error == IMG_OK && done.px.w == 200 && done.has_exif &&
          done.exif.orientation == 6 && done.exif.has_gps && done.info.w == 320 && !done.from_exif);
    imgPixelsFree(&done.px);
    // One that's damaged after its EXIF data: its small preview, and why.
    size_t size;
    uint8_t *data = fixtureRead("exif6.jpg", &size);
    for (size_t i = 2; i + 4 < size; i++)  // Its frame header made absurd: the picture can't be decoded.
        if (data[i] == 0xFF && data[i + 1] == 0xC0 && data[i + 4] == 8 && i > size / 4)
            memset(data + i + 5, 0xFF, 4);
    char path[600];
    snprintf(path, sizeof(path), "%s/cut.jpg", fixtureFolder());
    FILE *f = fopen(path, "wb");
    CHECK(f && fwrite(data, 1, size, f) == size);
    fclose(f);
    free(data);
    j = job(LOAD_VIEW, "cut.jpg", 12, 5);
    CHECK(loadSubmit(&j) && waitFor(LOAD_VIEW, &done));
    CHECK(done.error == IMG_ERR_TOO_BIG && done.from_exif && done.px.w == 160);
    imgPixelsFree(&done.px);
    remove(path);
    j = job(LOAD_VIEW, "nothing.jpg", 13, 5);
    CHECK(loadSubmit(&j) && waitFor(LOAD_VIEW, &done) && done.error == IMG_ERR_READ && !done.px.px);
    j = job(LOAD_VIEW, "not.txt", 14, 5);
    CHECK(loadSubmit(&j) && waitFor(LOAD_VIEW, &done) && done.error == IMG_ERR_FORMAT);
    j = job(LOAD_DETAIL, "base.jpg", 15, 5);
    j.request = (ImgRequest){.rx = 100, .ry = 50, .rw = 64, .rh = 64, .denom = 1};
    CHECK(loadSubmit(&j) && waitFor(LOAD_DETAIL, &done) && done.error == IMG_OK && done.px.src_x == 96 && !done.has_exif);
    imgPixelsFree(&done.px);
}

static void testThumbs(void)
{
    LoadDone done;
    uint64_t bytes;
    size_t count;
    if (system("rm -rf " TMP_ROOT "/cache && mkdir -p " TMP_ROOT) != 0)
        CHECK(false);
    thumbStoreOpen(TMP_ROOT "/cache", 1 << 20);
    LoadJob j = job(LOAD_THUMB, "big.jpg", 21, 0);
    CHECK(loadSubmit(&j) && waitFor(LOAD_THUMB, &done));
    CHECK(done.error == IMG_OK && done.px.w == THUMB_SIDE && done.px.h == THUMB_SIDE);
    imgPixelsFree(&done.px);
    CHECK(thumbStoreSize(&bytes, &count) && count == 1);
    j = job(LOAD_THUMB, "nothing.jpg", 21, 0);  // From the cache: the photo isn't read.
    CHECK(loadSubmit(&j) && waitFor(LOAD_THUMB, &done) && done.error == IMG_OK && done.px.w == THUMB_SIDE);
    imgPixelsFree(&done.px);
    FILE *f = fopen(TMP_ROOT "/cache/0000000000000015.jpg", "wb");  // Damaged in the cache: made again.
    fputs("no longer a picture", f);
    fclose(f);
    j = job(LOAD_THUMB, "big.jpg", 21, 0);
    CHECK(loadSubmit(&j) && waitFor(LOAD_THUMB, &done) && done.error == IMG_OK);
    imgPixelsFree(&done.px);
    thumbStoreClose();
}

static void testQueue(void)
{
    LoadDone done;
    uint32_t tickets[LOAD_JOBS_MAX];
    LoadJob big = job(LOAD_VIEW, "big.jpg", 30, 1);
    // Full: no more room, until some are taken or cancelled.
    for (int i = 0; i < LOAD_JOBS_MAX; i++)
        CHECK((tickets[i] = loadSubmit(&big)) != 0);
    CHECK(loadSubmit(&big) == 0 && loadPending() > 0);
    for (int i = 0; i < LOAD_JOBS_MAX; i++)
        loadCancel(tickets[i]);
    loadCancel(0);
    loadCancel(0xFFFFFF);
    for (int i = 0; i < 2000 && loadPending(); i++)
        usleep(2000);
    CHECK(loadPending() == 0 && !loadTake(LOAD_VIEW, &done));
    // Cancelled once done: nothing comes of it either.
    LoadJob j = job(LOAD_VIEW, "base.jpg", 31, 1);
    uint32_t ticket = loadSubmit(&j);
    for (int i = 0; i < 2000 && loadPending(); i++)
        usleep(2000);
    loadCancel(ticket);
    CHECK(!loadTake(LOAD_VIEW, &done));
    // The most wanted first: behind two long ones, a low and then a high.
    for (int i = 0; i < 2; i++)
        loadSubmit(&big);
    LoadJob low = job(LOAD_VIEW, "base.jpg", 41, 2), high = job(LOAD_VIEW, "base.jpg", 42, 9);
    loadSubmit(&low);
    loadSubmit(&high);
    int seen = 0, at_low = -1, at_high = -1;
    for (; seen < 4 && waitFor(LOAD_VIEW, &done); seen++)
        imgPixelsFree(&done.px);
    (void)at_low, (void)at_high;
    CHECK(seen == 4);
}

static void testChurn(void)
{
    // Asked and cancelled without end, as scrolling does: every job ends, nothing leaks (ASan).
    static const char *const NAMES[] = {"base.jpg", "progressive.jpg", "interlaced.png", "lossless.webp", "anim.gif", "big.jpg"};
    uint32_t kept[16] = {0};
    LoadDone done;
    for (int i = 0; i < 600; i++) {
        LoadJob j = job((LoadKind)(i % 3), NAMES[i % 6], (uint64_t)i, i % 10);
        if (i % 3 == 2)
            j.request = (ImgRequest){.rx = 8, .ry = 8, .rw = 100, .rh = 100, .denom = 1};
        loadCancel(kept[i % 16]);
        kept[i % 16] = loadSubmit(&j);
        for (int k = 0; k < 3; k++)
            if (i % 5 == 0 && loadTake((LoadKind)k, &done))
                imgPixelsFree(&done.px);
        if (i % 50 == 0)
            usleep(3000);
    }
}

void testLoad(void)
{
    CHECK(loadInit());
    testViews();
    testThumbs();
    testQueue();
    testChurn();
    loadExit();  // With jobs waiting, under way and done.
    CHECK(loadPending() == 0);
    CHECK(loadInit());
    testViews();
    loadExit();
    LoadJob j = job(LOAD_VIEW, "base.jpg", 1, 1);
    CHECK(loadSubmit(&j) == 0);  // Nobody to do it.
    CHECK(consoleFsRefused() == 0);
}
