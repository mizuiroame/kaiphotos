// Share on the local network on this computer, for looking at its page in a
// browser (and taking its screenshots): the real server (shareserver.c), page
// and thumbnails, with the photos of a folder and the page's files from data/.
//   make -C tests sharedemo DEMO_PHOTOS=folder [DEMO_LANG=es] [DEMO_SECONDS=120]
// In Docker, publish its port to this computer only: -p 127.0.0.1:8080:8080.
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "exif.h"
#include "fileio.h"
#include "img.h"
#include "lang.h"
#include "photoindex.h"
#include "shareserver.h"
#include "sharethumb.h"

#define DEMO_MAX 200
#define DATA "../data/"

static ShareBlob blob(const char *path)
{
    FileError error;
    size_t size = 0;
    uint8_t *data = fileRead(path, 4u << 20, &size, &error);
    if (!data)
        fprintf(stderr, "can't read %s\n", path);
    return (ShareBlob){data, data ? size : 0};
}

static int byName(const void *a, const void *b)
{
    return strcmp(((const ShareItem *)a)->path, ((const ShareItem *)b)->path);
}

// Its EXIF orientation, 1 if it has none.
static int orientationOf(const char *path)
{
    FileError error;
    size_t size = 0;
    uint8_t *data = fileRead(path, IMG_FILE_MAX, &size, &error);
    ImgInfo info;
    ExifInfo exif;
    int orientation = 1;
    if (data && imgProbe(data, size, &info) == IMG_OK && info.exif_size &&
        exifParse(data + info.exif_offset, info.exif_size, &exif))
        orientation = exif.orientation;
    free(data);
    return orientation;
}

static size_t listPhotos(const char *folder, ShareItem *items)
{
    DIR *d = opendir(folder);
    size_t n = 0;
    for (struct dirent *e; d && n < DEMO_MAX && (e = readdir(d));) {
        if (e->d_name[0] == '.')
            continue;
        char *path = malloc(strlen(folder) + strlen(e->d_name) + 2);
        sprintf(path, "%s/%s", folder, e->d_name);
        items[n] = (ShareItem){.path = path, .name = strdup(e->d_name), .key = 0x5EED0000u + n,
                               .orientation = orientationOf(path)};
        n++;
    }
    if (d)
        closedir(d);
    qsort(items, n, sizeof(*items), byName);
    return n;
}

static void useLanguage(const char *lang)
{
    char path[64];
    snprintf(path, sizeof(path), DATA "lang_%s.txt", lang);
    ShareBlob text = blob(path);
    if (!text.data || !langLoadText(text.data, text.size))
        langUseEnglish();
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: sharedemo FOLDER [LANG] [SECONDS]\n");
        return 2;
    }
    const char *lang = argc > 2 ? argv[2] : "en";
    int seconds = argc > 3 ? atoi(argv[3]) : 120;
    if (strcmp(lang, "en"))
        useLanguage(lang);
    static ShareItem items[DEMO_MAX];
    size_t n = listPhotos(argv[1], items);
    ShareFiles files = {.style = blob(DATA "share.css"), .script = blob(DATA "share.js"),
                        .icon = blob(DATA "about_icon.png"), .seal = blob(DATA "brand_seal.png"),
                        .thumb = shareThumbJpeg, .lang = lang};
    if (!shareStart(items, n, &files)) {
        ShareStatus s;
        shareStatus(&s);
        fprintf(stderr, "couldn't share: %s\n", s.why);
        return 1;
    }
    ShareStatus s;
    shareStatus(&s);
    printf("sharing %zu photos on port %d for %d s\n", n, s.port, seconds);
    fflush(stdout);
    sleep((unsigned)seconds);
    shareStop();
    return 0;
}
