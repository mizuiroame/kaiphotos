// Checks a test copy with the app's own code: where approot.c puts its folder
// for the NRO's path, that the settings are there, and that the photos' folder
// they name is in the copy and has photos.
//   copycheck COPY NRO     COPY: what goes in sdmc:/switch; NRO: its path in it
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "approot.h"
#include "config.h"
#include "photoscan.h"

#define CARD "sdmc:/switch/"

// The card's path as it is in the copy on this PC. False if it isn't in it.
static bool inCopy(const char *copy, const char *path, char *out, size_t size)
{
    if (strncmp(path, CARD, strlen(CARD)) != 0)
        return false;
    int n = snprintf(out, size, "%s/%s", copy, path + strlen(CARD));
    return n > 0 && (size_t)n < size;
}

static int fail(const char *what, const char *path)
{
    printf("COPY: %s: %s\n", what, path);
    return 1;
}

int main(int argc, char **argv)
{
    if (argc < 3)
        return 2;
    char nro[APPROOT_PATH_MAX], folder[APPROOT_PATH_MAX], local[1024], settings[1100];
    struct stat st;
    snprintf(nro, sizeof(nro), CARD "%s", argv[2]);
    if (!inCopy(argv[1], nro, local, sizeof(local)) || stat(local, &st) != 0)
        return fail("no NRO", nro);
    appRootFolder(nro, "kaiphotos", folder, sizeof(folder));
    printf("the app's folder: %s\n", folder);
    if (!inCopy(argv[1], folder, local, sizeof(local)))
        return fail("outside the copy", folder);
    snprintf(settings, sizeof(settings), "%s/settings.txt", local);
    if (stat(settings, &st) != 0)
        return fail("no settings.txt in the app's folder", folder);
    Config config;
    configLoad(&config, local);
    printf("library: %s  language: %s  captures: %d  in the console's memory: %s\n", config.library,
           config.language[0] ? config.language : "en", config.captures, config.captures_memory ? "on" : "off");
    if (!inCopy(argv[1], config.library, local, sizeof(local)))
        return fail("the library isn't in the copy", config.library);
    PhotoIndex none = {0}, index;
    volatile bool cancel = false;
    volatile size_t found;
    if (!photoScanRun(local, NULL, &none, &index, &cancel, &found) || !index.count)
        return fail("no photos", config.library);
    printf("%d photos: OK\n", (int)index.count);
    photoIndexFree(&index);
    return 0;
}
