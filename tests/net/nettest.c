// The network folder against real servers (tests/net/run.sh starts them):
//   nettest ADDRESS USER PASSWORD
// Lists the folder, reads a photo's start and all of it, scans it into an
// index as the app does, and checks a wrong password is told as one.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dav.h"
#include "davnet.h"
#include "fileio.h"
#include "net.h"
#include "photoscan.h"
#include "smbnet.h"

#define START 1000
#define WHOLE_MAX (8u << 20)
#define JPEG_SOI 0xFF

int g_failures, g_checks;

#define CHECK(cond)                                                                  \
    do {                                                                             \
        g_checks++;                                                                  \
        if (!(cond)) {                                                               \
            g_failures++;                                                            \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                            \
    } while (0)

static bool useAccount(const char *typed, const char *user, const char *password)
{
    DavAccount a = {0};
    if (!davNormalizeAddress(typed, a.address, sizeof(a.address)))
        return false;
    snprintf(a.user, sizeof(a.user), "%s", user);
    bool ok = davSetPassword(&a, password);
    davUseAccount(&a);
    davForget();
    return ok;
}

static void testListing(void)
{
    char text[256];
    CHECK(davTest(text, sizeof(text)));
    printf("test: %s\n", text);
    DavEntry *e;
    size_t n;
    char why[256] = "";
    CHECK(davList(DAV_ROOT, &e, &n, why, sizeof(why)));
    bool trips = false, top = false;
    for (size_t i = 0; i < n; i++) {
        trips |= e[i].is_dir && !strcmp(e[i].name, "Trips");
        top |= !e[i].is_dir && !strcmp(e[i].name, "top.jpg") && e[i].size > 0;
    }
    CHECK(trips && top);
    free(e);
    CHECK(davList("dav:/Trips/Snow day", &e, &n, why, sizeof(why)));
    CHECK(n == 2);
    free(e);
    CHECK(!davList("dav:/Nowhere", &e, &n, why, sizeof(why)));
    printf("missing folder: %s\n", why);
}

static void testRead(void)
{
    size_t size;
    uint64_t total;
    char why[256] = "";
    uint8_t *start = davReadStart("dav:/top.jpg", START, false, &size, &total, why, sizeof(why));
    CHECK(start && size == START && total > START && start[0] == JPEG_SOI);
    size_t whole_size;
    uint64_t whole_total;
    uint8_t *whole = davReadStart("dav:/top.jpg", WHOLE_MAX, true, &whole_size, &whole_total, why, sizeof(why));
    CHECK(whole && whole_size == total && whole_total == total);
    CHECK(start && whole && !memcmp(start, whole, START));
    free(start);
    free(whole);
    CHECK(!davReadStart("dav:/top.jpg", START, true, &size, &total, why, sizeof(why)));  // Larger than max.
    // Through fileio, as every reader of the app does.
    FileError error;
    uint8_t *data = fileRead("dav:/Trips/Snow day/b.jpg", WHOLE_MAX, &size, &error);
    CHECK(data && size > 0 && data[0] == JPEG_SOI);
    free(data);
    data = fileReadStart("dav:/Trips/Snow day/b.jpg", START, &size, &total);
    CHECK(data && size == START && total > START);
    free(data);
}

static void testScan(void)
{
    PhotoIndex none = {0}, index = {0};
    volatile bool cancel = false;
    volatile size_t found = 0;
    ScanNetwork report;
    CHECK(photoScanRunWith("/tmp/kaiphotos_net_sd", NULL, false, true, &none, &index, &cancel, &found, NULL,
                           &report));
    CHECK(report.ok && report.added == 4);
    size_t shown = 0;
    for (size_t i = 0; i < index.count; i++)
        shown += davIsLocation(index.items[i].path) && index.items[i].w > 0 && index.items[i].error == 0;
    CHECK(shown == 4);
    printf("scanned: %zu photos, %zu from the network folder\n", index.count, shown);
    photoIndexFree(&index);
}

static void testWrongPassword(const char *address, const char *user)
{
    CHECK(useAccount(address, user, "wrong"));
    char text[256];
    CHECK(!davTest(text, sizeof(text)));
    printf("wrong password: %s\n", text);
    CHECK(strstr(text, "password") != NULL);
}

int main(int argc, char **argv)
{
    if (argc < 4)
        return 2;
    setvbuf(stdout, NULL, _IOLBF, 0);
    CHECK(netInit());
    fileSetNetReader(davReadStart);  // As main.c does.
    photoScanSetLister(davList);
    CHECK(useAccount(argv[1], argv[2], argv[3]));
    testListing();
    testRead();
    testScan();
    testWrongPassword(argv[1], argv[2]);
    davForget();
    netExit();
    printf("%s: %d checks, %d failed\n", argv[1], g_checks, g_failures);
    return g_failures ? 1 : 0;
}
