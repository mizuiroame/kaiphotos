// What's kept on the card: files, favorites and the thumbnails' cache.
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utime.h>

#include "check.h"
#include "console_fs.h"
#include "favorites.h"
#include "fileio.h"
#include "thumbstore.h"

static bool exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

static void put(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    fputs(text, f);
    fclose(f);
}

static void testFiles(void)
{
    const char *path = TMP_ROOT "/a.txt";
    FileError error;
    size_t size;
    uint64_t total;
    CHECK(!fileRead(path, 100, &size, &error) && error == FILE_MISSING);
    CHECK(fileWriteSafe(path, "hello", 5) && !exists(TMP_ROOT "/a.txt.part"));
    CHECK(fileWriteSafe(path, "goodbye", 7));  // Over it: the console's rename won't.
    uint8_t *data = fileRead(path, 100, &size, &error);
    CHECK(data && size == 7 && memcmp(data, "goodbye", 7) == 0);
    free(data);
    CHECK(!fileRead(path, 6, &size, &error) && error == FILE_TOO_BIG);
    data = fileReadStart(path, 4, &size, &total);
    CHECK(data && size == 4 && total == 7 && memcmp(data, "good", 4) == 0);
    free(data);
    data = fileReadStart(path, 400, &size, &total);
    CHECK(data && size == 7 && total == 7);
    free(data);
    CHECK(!fileReadStart(TMP_ROOT "/none", 4, &size, &total) && size == 0);
    CHECK(fileWriteSafe(path, "", 0));
    data = fileRead(path, 100, &size, &error);
    CHECK(data && size == 0);
    free(data);
    CHECK(!fileWriteSafe(TMP_ROOT "/no/folder.txt", "x", 1));

    // A write cut short: after the old one went, the new one takes its place; before, it's dropped.
    remove(path);
    put(TMP_ROOT "/a.txt.part", "new");
    fileRecover(path);
    data = fileRead(path, 100, &size, &error);
    CHECK(data && size == 3 && !exists(TMP_ROOT "/a.txt.part"));
    free(data);
    put(TMP_ROOT "/a.txt.part", "half");
    fileRecover(path);
    data = fileRead(path, 100, &size, &error);
    CHECK(data && size == 3 && !exists(TMP_ROOT "/a.txt.part"));
    free(data);
}

static void testFavorites(void)
{
    const char *path = TMP_ROOT "/favorites.txt";
    Favorites f = {0};
    favoritesLoad(&f, path);
    CHECK(f.count == 0);
    CHECK(favoritesSet(&f, "sdmc:/photos/b.jpg", true) && favoritesSet(&f, "sdmc:/photos/a.jpg", true));
    CHECK(favoritesSet(&f, "sdmc:/photos/b.jpg", true) && f.count == 2);
    CHECK(favoritesSet(&f, "sdmc:/photos/none.jpg", false));
    CHECK(!favoritesSet(&f, "bad\nname", true) && !favoritesSet(&f, "", true));
    CHECK(favoritesHas(&f, "sdmc:/photos/a.jpg") && !favoritesHas(&f, "sdmc:/photos/c.jpg"));
    CHECK(favoritesSave(&f, path));
    Favorites g;
    favoritesLoad(&g, path);
    CHECK(g.count == 2 && favoritesHas(&g, "sdmc:/photos/b.jpg"));
    CHECK(favoritesSet(&g, "sdmc:/photos/a.jpg", false) && g.count == 1 && !favoritesHas(&g, "sdmc:/photos/a.jpg"));
    favoritesFree(&g);
    favoritesFree(&f);
    put(path, "sdmc:/z.jpg\r\n\r\nsdmc:/y.jpg\nsdmc:/z.jpg\n\nlast");  // By hand: any ends, twice, unsorted.
    favoritesLoad(&f, path);
    CHECK(f.count == 3 && strcmp(f.paths[0], "last") == 0 && favoritesHas(&f, "sdmc:/z.jpg"));
    favoritesFree(&f);
    for (int i = 0; i < 300; i++) {
        char name[32];
        snprintf(name, sizeof(name), "p/%d.jpg", i * 7919 % 1000);
        CHECK(favoritesSet(&f, name, true));
    }
    for (size_t i = 1; i < f.count; i++)
        CHECK(strcmp(f.paths[i - 1], f.paths[i]) < 0);
    favoritesFree(&f);
}

static void testThumbStore(void)
{
    const char *folder = TMP_ROOT "/thumbs";
    static uint8_t jpeg[2000];
    uint64_t bytes;
    size_t count, size;
    memset(jpeg, 7, sizeof(jpeg));
    thumbStoreOpen(folder, 10000);
    CHECK(!thumbStoreSize(&bytes, &count));  // Not counted yet.
    CHECK(!thumbStoreLoad(1, &size));
    for (uint64_t k = 1; k <= 4; k++)
        thumbStoreSave(k, jpeg, sizeof(jpeg));
    CHECK(thumbStoreSize(&bytes, &count) && count == 4 && bytes == 8000);
    uint8_t *data = thumbStoreLoad(1, &size);  // Used now: not the oldest.
    CHECK(data && size == sizeof(jpeg) && data[5] == 7);
    free(data);
    thumbStoreSave(5, jpeg, sizeof(jpeg));
    thumbStoreSave(6, jpeg, sizeof(jpeg));  // Over the limit: the least used go, to 9 tenths of it.
    CHECK(thumbStoreSize(&bytes, &count) && bytes <= 9000);
    data = thumbStoreLoad(1, &size);
    CHECK(data != NULL);
    free(data);
    CHECK(!thumbStoreLoad(2, &size) && !exists(TMP_ROOT "/thumbs/0000000000000002.jpg"));
    thumbStoreSave(6, jpeg, 500);  // The same one, smaller.
    CHECK(thumbStoreSize(&bytes, &count) && bytes == (count - 1) * 2000 + 500);
    thumbStoreDrop(6);
    CHECK(!thumbStoreLoad(6, &size));
    thumbStoreSave(9, jpeg, 0x200000);  // Too big for one.
    CHECK(!exists(TMP_ROOT "/thumbs/0000000000000009.jpg"));
    thumbStoreClose();
    CHECK(!thumbStoreLoad(1, &size));

    // Opened again: what's on the card counts, others' files stay, unfinished ones go.
    put(TMP_ROOT "/thumbs/notes.txt", "mine");
    put(TMP_ROOT "/thumbs/00000000000000aa.jpg.part", "half");
    struct utimbuf old = {1000, 1000};
    utime(TMP_ROOT "/thumbs/0000000000000005.jpg", &old);
    thumbStoreOpen(folder, 10000);
    data = thumbStoreLoad(1, &size);
    CHECK(data != NULL);
    free(data);
    CHECK(exists(TMP_ROOT "/thumbs/notes.txt") && !exists(TMP_ROOT "/thumbs/00000000000000aa.jpg.part"));
    thumbStoreSize(&bytes, &count);
    size_t before = count;
    thumbStoreSetLimit(bytes - 1);  // The oldest by its date goes first.
    CHECK(thumbStoreSize(&bytes, &count) && count < before && !exists(TMP_ROOT "/thumbs/0000000000000005.jpg"));
    thumbStoreClear();
    CHECK(thumbStoreSize(&bytes, &count) && count == 0 && bytes == 0 && exists(TMP_ROOT "/thumbs/notes.txt"));
    thumbStoreSetLimit(0);
    thumbStoreSave(1, jpeg, 100);
    CHECK(!exists(TMP_ROOT "/thumbs/0000000000000001.jpg"));  // None are kept.
    thumbStoreClose();
}

void testStores(void)
{
    if (system("rm -rf " TMP_ROOT " && mkdir -p " TMP_ROOT) != 0)
        CHECK(false);
    testFiles();
    testFavorites();
    testThumbStore();
    CHECK(consoleFsRefused() == 0);
}
