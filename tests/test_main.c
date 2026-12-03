// Host tests for KaiPhotos, with sanitizers: make -C tests run
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "check.h"
#include "fixtures.h"
#include "util.h"

int g_failures;
int g_checks;

void testAppRoot(void);
void testKinetic(void);
void testLang(void);
void testNotice(void);
void testMeta(void);
void testImg(void);
#ifndef TESTS_CORE_ONLY
void testStores(void);
void testIndex(void);
void testScan(void);
void testTimeline(void);
void testGrid(void);
void testViewer(void);
void testShow(void);
void testLoad(void);
void testTiles(void);
void testSettings(void);
void testCapture(void);
void testCapsMem(void);
void testNetScan(void);
void testDav(void);
void testNcLogin(void);
void testUpdate(void);
void testUpdateRelease(void);
void testCopy(void);
void testHttp(void);
void testShare(void);
#endif

const char *fixtureFolder(void)
{
    const char *folder = getenv("KAIPHOTOS_FIXTURES");
    return folder ? folder : "build/fixtures";
}

uint8_t *fixtureRead(const char *name, size_t *size)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", fixtureFolder(), name);
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "no fixture %s\n", path);
        exit(1);
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *data = malloc(n > 0 ? (size_t)n : 1);
    if (!data || fread(data, 1, (size_t)n, f) != (size_t)n)
        exit(1);
    fclose(f);
    *size = (size_t)n;
    return data;
}

static void testUtil(void)
{
    char out[16];
    utilFormatClock(out, sizeof(out), 21, 7, true);
    CHECK(strcmp(out, "21:07") == 0);
    utilFormatClock(out, sizeof(out), 0, 5, false);
    CHECK(strcmp(out, "12:05 AM") == 0);
    CHECK(utilCompareNames("abc", "ABD") < 0);
    const char *s = "\xC3\xA9x";
    CHECK(utilNextCodePoint(&s) == 0xE9 && *s == 'x');
}

static const struct {
    const char *name;
    void (*run)(void);
} TESTS[] = {
    {"util", testUtil}, {"approot", testAppRoot}, {"kinetic", testKinetic}, {"lang", testLang},
    {"notice", testNotice}, {"meta", testMeta}, {"img", testImg},
#ifndef TESTS_CORE_ONLY
    {"stores", testStores}, {"index", testIndex}, {"scan", testScan}, {"timeline", testTimeline}, {"grid", testGrid},
    {"viewer", testViewer}, {"show", testShow}, {"load", testLoad}, {"tiles", testTiles}, {"settings", testSettings},
    {"capture", testCapture}, {"capsmem", testCapsMem}, {"netscan", testNetScan}, {"dav", testDav}, {"nclogin", testNcLogin},
    {"update", testUpdate}, {"release", testUpdateRelease}, {"copy", testCopy}, {"http", testHttp}, {"share", testShare},
#endif
};

int main(int argc, char **argv)
{
    for (size_t i = 0; i < sizeof(TESTS) / sizeof(TESTS[0]); i++) {
        if (argc > 1 && strcmp(argv[1], TESTS[i].name) != 0)
            continue;
        int failures = g_failures, checks = g_checks;
        TESTS[i].run();
        printf("%-9s %6d checks, %d failed\n", TESTS[i].name, g_checks - checks, g_failures - failures);
    }
    printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
