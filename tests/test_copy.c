// Copies' names (copyname.h) and copying photos to a folder or a stand-in
// network folder (transfer.h), never over a file that's there.
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

#include "capsmem.h"
#include "check.h"
#include "copyname.h"
#include "fileio.h"
#include "transfer.h"

#define SRC TMP_ROOT "/copysrc"
#define DEST TMP_ROOT "/copydest/sub/KaiPhotos"

static void testPlain(void)
{
    char out[COPY_NAME_MAX];
    copyNamePlain("IMG_0001.jpg", out, sizeof(out));
    CHECK(strcmp(out, "IMG_0001.jpg") == 0);
    copyNamePlain("Caf\xC3\xA9 en Espa\xC3\xB1" "a \xC3\x9C" "ber.JPG", out, sizeof(out));
    CHECK(strcmp(out, "Cafe en Espana Uber.JPG") == 0);
    copyNamePlain("\xE6\x9D\xB1\xE4\xBA\xAC.png", out, sizeof(out));  // Japanese: nothing to keep.
    CHECK(strcmp(out, "_.png") == 0);
    copyNamePlain("a\xE2\x80\x99s: \"b\"*?<>|\\x.jpg", out, sizeof(out));
    CHECK(strcmp(out, "a_s_ _b_x.jpg") == 0);
    copyNamePlain("...hidden.jpg", out, sizeof(out));
    CHECK(strcmp(out, "hidden.jpg") == 0);
    copyNamePlain("", out, sizeof(out));
    CHECK(strcmp(out, "photo") == 0);
    copyNamePlain("dots and spaces . .", out, sizeof(out));
    CHECK(strcmp(out, "dots and spaces") == 0);
    copyNamePlain("\xFF\xFE\x01x.gif", out, sizeof(out));  // Not UTF-8, and a control character.
    CHECK(strcmp(out, "_x.gif") == 0);
    char lng[400];
    memset(lng, 'a', sizeof(lng));
    snprintf(lng + 380, sizeof(lng) - 380, ".jpeg");
    copyNamePlain(lng, out, sizeof(out));
    CHECK(strlen(out) < COPY_NAME_MAX - 8 && strlen(out) > 60 && strcmp(out + strlen(out) - 5, ".jpeg") == 0);
    char tiny[4];
    copyNamePlain("abcdef.jpg", tiny, sizeof(tiny));
    CHECK(strlen(tiny) == 3);
}

static void testTries(void)
{
    char out[COPY_NAME_MAX];
    CHECK(copyNameTry("a.jpg", 1, out, sizeof(out)) && strcmp(out, "a.jpg") == 0);
    CHECK(copyNameTry("a.jpg", 2, out, sizeof(out)) && strcmp(out, "a-2.jpg") == 0);
    CHECK(copyNameTry("a.b.png", 12, out, sizeof(out)) && strcmp(out, "a.b-12.png") == 0);
    CHECK(copyNameTry("noext", 3, out, sizeof(out)) && strcmp(out, "noext-3") == 0);
    CHECK(copyNameTry(".jpg", 2, out, sizeof(out)) && strcmp(out, ".jpg-2") == 0);
    char small[6];
    CHECK(!copyNameTry("abcd.jpg", 2, small, sizeof(small)));
    CHECK(!copyNameTry("a.jpg", 0, out, sizeof(out)));
}

static void testFor(void)
{
    char out[COPY_NAME_MAX], path[PHOTO_PATH_MAX];
    CHECK(copyNameFor("sdmc:/photos/Trip/IMG 1.jpg", out, sizeof(out)) && strcmp(out, "IMG 1.jpg") == 0);
    CHECK(copyNameFor("dav:/Fotos/Ni\xC3\xB1o.jpg", out, sizeof(out)) && strcmp(out, "Nino.jpg") == 0);
    CHECK(copyNameFor("dav:/plain", out, sizeof(out)) && strcmp(out, "plain") == 0);
    CapsMemEntry e = {.size = 400000};
    const uint8_t id[18] = {0xEF, 0xCD, 0xAB, 0x89, 0x67, 0x45, 0x23, 0x01, 0xE9, 0x07, 6, 15, 18, 30, 21, 0, 0, 4};
    memcpy(e.id, id, sizeof(id));
    CHECK(capsMemPath(&e, path, sizeof(path)));
    CHECK(copyNameFor(path, out, sizeof(out)) && strcmp(out, "2025061518302100-0123456789ABCDEF.jpg") == 0);
    CHECK(!copyNameFor("sdmc:/photos/", out, sizeof(out)));
}

// --- Copying ---

static void writeFile(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    CHECK(f && fputs(text, f) >= 0);
    if (f)
        fclose(f);
}

static char *readText(const char *path)
{
    size_t size;
    FileError error;
    char *text = (char *)fileRead(path, 1 << 20, &size, &error);
    char *out = text ? strndup(text, size) : NULL;
    free(text);
    return out;
}

static bool hasText(const char *path, const char *text)
{
    char *got = readText(path);
    bool same = got && strcmp(got, text) == 0;
    free(got);
    return same;
}

static void waitDone(TransferStatus *s)
{
    for (int i = 0; i < 2000; i++) {
        transferStatus(s);
        if (!s->running)
            return;
        struct timespec t = {0, 2000000};
        nanosleep(&t, NULL);
    }
}

// A network folder in memory: names, and what each holds.
#define NET_MAX 16
static struct {
    char names[NET_MAX][COPY_NAME_MAX];
    char texts[NET_MAX][32];
    int count, writes, prepared;
    bool fail_prepare, fail_write, race;  // race: another writer takes the first name tried.
} g_net;

static bool netPrepare(void *ctx, char *why, size_t why_size)
{
    (void)ctx;
    g_net.prepared++;
    if (g_net.fail_prepare)
        snprintf(why, why_size, "no folder");
    return !g_net.fail_prepare;
}

static bool netTaken(void *ctx, const char *name)
{
    (void)ctx;
    for (int i = 0; i < g_net.count; i++)
        if (!strcasecmp(g_net.names[i], name))
            return true;
    return false;
}

static TransferWrite netWrite(void *ctx, const char *name, const uint8_t *data, size_t size, char *why,
                              size_t why_size)
{
    g_net.writes++;
    if (g_net.fail_write) {
        snprintf(why, why_size, "refused");
        return TRANSFER_FAILED;
    }
    if (g_net.race) {
        g_net.race = false;
        snprintf(g_net.names[g_net.count++], COPY_NAME_MAX, "%s", name);
        return TRANSFER_TAKEN;
    }
    if (netTaken(ctx, name) || g_net.count >= NET_MAX)
        return TRANSFER_TAKEN;
    snprintf(g_net.names[g_net.count], COPY_NAME_MAX, "%s", name);
    snprintf(g_net.texts[g_net.count++], 32, "%.*s", (int)size, (const char *)data);
    return TRANSFER_WROTE;
}

static void testWants(void)
{
    CHECK(transferWants(TRANSFER_TO_CARD, "dav:/a.jpg") && transferWants(TRANSFER_TO_CARD, CAPS_MEM_ROOT "/x.jpg"));
    CHECK(!transferWants(TRANSFER_TO_CARD, "sdmc:/photos/a.jpg"));
    CHECK(transferWants(TRANSFER_TO_NETWORK, "sdmc:/photos/a.jpg") &&
          transferWants(TRANSFER_TO_NETWORK, CAPS_MEM_ROOT "/x.jpg"));
    CHECK(!transferWants(TRANSFER_TO_NETWORK, "dav:/a.jpg"));
}

// To a folder of the card: made if missing, taken names kept, missing photos told.
static void testToCard(void)
{
    TransferStatus s;
    (void)!system("rm -rf " SRC " " TMP_ROOT "/copydest && mkdir -p " SRC " " DEST);
    writeFile(SRC "/a.jpg", "one");
    writeFile(SRC "/b.jpg", "two");
    writeFile(DEST "/a.jpg", "theirs");
    writeFile(DEST "/a-2.jpg", "theirs too");
    // The card's own photos are only left out; to test the copying, the sink takes any path.
    char *paths[] = {SRC "/a.jpg", SRC "/b.jpg", SRC "/missing.jpg", SRC "/a.jpg"};
    TransferSink sink;
    transferCardSink(&sink, DEST);
    CHECK(transferStartWith(TRANSFER_TO_CARD, &sink, DEST, paths, 4, true));
    waitDone(&s);
    CHECK(!s.running && s.total == 4 && s.at == 4 && s.copied == 3 && s.failed == 1 && s.skipped == 0);
    CHECK(s.why[0] && strcmp(s.folder, DEST) == 0 && s.serial > 0);
    CHECK(hasText(DEST "/a.jpg", "theirs") && hasText(DEST "/a-2.jpg", "theirs too"));
    CHECK(hasText(DEST "/a-3.jpg", "one") && hasText(DEST "/b.jpg", "two") && hasText(DEST "/a-4.jpg", "one"));
    struct stat st;
    CHECK(stat(DEST "/a-3.jpg" TRANSFER_PART, &st) != 0);  // No half-written file left.

    // A folder that can't be made: each says so, nothing written.
    writeFile(TMP_ROOT "/copydest/file", "x");
    transferCardSink(&sink, TMP_ROOT "/copydest/file/inside");
    CHECK(transferStartWith(TRANSFER_TO_CARD, &sink, "x", paths, 2, true));
    waitDone(&s);
    CHECK(s.copied == 0 && s.failed == 2 && s.why[0]);

    // Through the app's door: the card's own photos are left out, and no folder is made for nothing.
    (void)!system("rm -rf " TMP_ROOT "/copydest2");
    CHECK(transferStart(TRANSFER_TO_CARD, TMP_ROOT "/copydest2/KaiPhotos", paths, 2));
    waitDone(&s);
    CHECK(s.skipped == 2 && s.copied == 0 && s.failed == 0 && stat(TMP_ROOT "/copydest2", &st) != 0);
}

static void testToNetwork(void)
{
    TransferStatus s;
    memset(&g_net, 0, sizeof(g_net));
    snprintf(g_net.names[g_net.count++], COPY_NAME_MAX, "B.JPG");  // Already there (its case doesn't matter).
    TransferSink sink = {netPrepare, netTaken, netWrite, NULL};
    char *paths[] = {SRC "/a.jpg", SRC "/b.jpg", "dav:/c.jpg"};
    CHECK(!transferStart(TRANSFER_TO_NETWORK, "nas/KaiPhotos", paths, 3));  // No network folder set.
    transferSetNetSink(&sink);
    CHECK(transferStart(TRANSFER_TO_NETWORK, "nas/KaiPhotos", paths, 3));
    waitDone(&s);
    CHECK(s.copied == 2 && s.skipped == 1 && s.failed == 0 && g_net.prepared == 1);
    CHECK(netTaken(NULL, "a.jpg") && netTaken(NULL, "b-2.jpg") && !strcmp(g_net.texts[2], "two"));

    g_net.race = true;  // Taken between the look and the write: the next name.
    CHECK(transferStart(TRANSFER_TO_NETWORK, "nas/KaiPhotos", paths, 1));
    waitDone(&s);
    CHECK(s.copied == 1 && netTaken(NULL, "a-3.jpg"));

    g_net.fail_write = true;
    CHECK(transferStart(TRANSFER_TO_NETWORK, "nas/KaiPhotos", paths, 2));
    waitDone(&s);
    CHECK(s.failed == 2 && !strcmp(s.why, "refused"));
    g_net.fail_write = false;
    g_net.fail_prepare = true;
    int writes = g_net.writes;
    CHECK(transferStart(TRANSFER_TO_NETWORK, "nas/KaiPhotos", paths, 3));
    waitDone(&s);
    CHECK(s.failed == 2 && s.skipped == 1 && g_net.writes == writes && !strcmp(s.why, "no folder"));
    transferSetNetSink(NULL);
}

static void testCancel(void)
{
    TransferStatus s;
    enum { MANY = 300 };
    static char *paths[MANY];
    for (int i = 0; i < MANY; i++)
        paths[i] = SRC "/b.jpg";
    (void)!system("rm -rf " TMP_ROOT "/copycancel");
    TransferSink sink;
    transferCardSink(&sink, TMP_ROOT "/copycancel");
    CHECK(transferStartWith(TRANSFER_TO_CARD, &sink, "c", paths, MANY, true));
    transferCancel();
    waitDone(&s);
    CHECK(s.cancelled && s.at < MANY && s.copied + s.failed == s.at);
    CHECK(!transferStartWith(TRANSFER_TO_CARD, &sink, "c", paths, 0, true));  // Nothing to do.
    transferStop();
}

void testCopy(void)
{
    testPlain();
    testTries();
    testFor();
    testWants();
    testToCard();
    testToNetwork();
    testCancel();
}
