#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "background.h"
#include "capture.h"
#include "fileio.h"
#include "gridlayout.h"
#include "slideshow.h"
#include "theme.h"
#include "timeline.h"

#define CONFIG_NAME "settings.txt"
#define PATH_LEN 600
#define FILE_MAX_BYTES (64u << 10)
#define GRID_SIZES 3

static const int SECONDS[] = {3, 5, 10, 30};
static const int CACHE_MB[] = {0, 128, 256, 512, 1024};
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

void configDefaults(Config *c)
{
    memset(c, 0, sizeof(*c));
    c->background_blur = BLUR_MEDIUM;
    c->clock_24h = true;
    c->grid_size = 1;
    c->show_seconds = 5;
    c->cache_mb = 512;
    c->captures = CAPTURES_EVERYWHERE;
    c->update_check = true;
}

// The whole numbers kept, their keys and the values they may have.
typedef struct {
    const char *key;
    int *value;
    int max;
} NumberKey;

static int numberKeys(Config *c, NumberKey out[16])
{
    const NumberKey keys[] = {
        {"accent", &c->accent, THEME_ACCENT_COUNT - 1},
        {"background_blur", &c->background_blur, BLUR_COUNT - 1},
        {"order", &c->order, ORDER_COUNT - 1},
        {"group", &c->group, GROUP_COUNT - 1},
        {"grid_size", &c->grid_size, GRID_SIZES - 1},
        {"show_seconds", &c->show_seconds, 600},
        {"show_order", &c->show_order, SHOW_ORDER_COUNT - 1},
        {"show_transition", &c->show_transition, SHOW_TRANSITION_COUNT - 1},
        {"quality", &c->quality, QUALITY_COUNT - 1},
        {"cache_mb", &c->cache_mb, 4096},
        {"captures", &c->captures, CAPTURES_COUNT - 1},
    };
    memcpy(out, keys, sizeof(keys));
    return COUNT(keys);
}

typedef struct {
    const char *key;
    bool *value;
} FlagKey;

static int flagKeys(Config *c, FlagKey out[8])
{
    const FlagKey keys[] = {
        {"clock24", &c->clock_24h},   {"show_landscape", &c->show_landscape}, {"show_gps", &c->show_gps},
        {"update_check", &c->update_check}, {"captures_memory", &c->captures_memory}};
    memcpy(out, keys, sizeof(keys));
    return COUNT(keys);
}

static void applyLine(Config *c, char *line)
{
    char *eq = strchr(line, '=');
    if (!eq)
        return;
    *eq = '\0';
    const char *key = line, *value = eq + 1;
    NumberKey numbers[16];
    FlagKey flags[8];
    for (int i = 0, n = numberKeys(c, numbers); i < n; i++)
        if (strcmp(key, numbers[i].key) == 0) {
            long v = strtol(value, NULL, 10);
            *numbers[i].value = v < 0 ? 0 : v > numbers[i].max ? numbers[i].max : (int)v;
        }
    for (int i = 0, n = flagKeys(c, flags); i < n; i++)
        if (strcmp(key, flags[i].key) == 0)
            *flags[i].value = strcmp(value, "0") != 0;
    if (strcmp(key, "library") == 0 && strlen(value) < sizeof(c->library))
        strcpy(c->library, value);
    else if (strcmp(key, "copy_folder") == 0 && strlen(value) < sizeof(c->copy_folder))
        strcpy(c->copy_folder, value);
    else if (strcmp(key, "background") == 0 && strlen(value) < sizeof(c->background) && !strchr(value, '/'))
        strcpy(c->background, value);
    else if (strcmp(key, "update_checked") == 0)
        c->update_checked = strtoll(value, NULL, 10) > 0 ? (int64_t)strtoll(value, NULL, 10) : 0;
    else if (strcmp(key, "update_tag") == 0 && strlen(value) < sizeof(c->update_tag) &&
             strspn(value, "vV0123456789.") == strlen(value))
        strcpy(c->update_tag, value);  // "v1.2.0": only what a version tag has.
    else if (strcmp(key, "language") == 0 && strlen(value) < sizeof(c->language) && !strpbrk(value, "/\\"))
        strcpy(c->language, value);  // An id, or a name in the lang folder: never a path.
}

static bool configPath(char *out, size_t size, const char *folder)
{
    int n = snprintf(out, size, "%s/%s", folder, CONFIG_NAME);
    return n > 0 && (size_t)n < size;
}

void configLoad(Config *c, const char *folder)
{
    configDefaults(c);
    char path[PATH_LEN];
    if (!configPath(path, sizeof(path), folder))
        return;
    fileRecover(path);
    size_t size;
    FileError error;
    char *text = (char *)fileRead(path, FILE_MAX_BYTES, &size, &error);
    for (size_t at = 0; text && at < size;) {
        size_t end = at;
        while (end < size && text[end] != '\n')
            end++;
        char line[PHOTO_PATH_MAX + 32];
        size_t n = end - at;
        if (n < sizeof(line) && !memchr(text + at, 0, n)) {
            memcpy(line, text + at, n);
            line[n] = '\0';
            line[strcspn(line, "\r")] = '\0';
            applyLine(c, line);
        }
        at = end + 1;
    }
    free(text);
    c->show_seconds = configShowSecondsStep(c->show_seconds, 0);
    c->cache_mb = configCacheStep(c->cache_mb, 0);
}

bool configSave(const Config *config, const char *folder)
{
    Config copy = *config, *c = &copy;
    char path[PATH_LEN], text[4096];
    int at = 0;
    NumberKey numbers[16];
    FlagKey flags[8];
    for (int i = 0, n = numberKeys(c, numbers); i < n; i++)
        at += snprintf(text + at, sizeof(text) - (size_t)at, "%s=%d\n", numbers[i].key, *numbers[i].value);
    for (int i = 0, n = flagKeys(c, flags); i < n; i++)
        at += snprintf(text + at, sizeof(text) - (size_t)at, "%s=%d\n", flags[i].key, *flags[i].value ? 1 : 0);
    // A line break in a name would make another setting.
    if (c->library[0] && !strpbrk(c->library, "\r\n"))
        at += snprintf(text + at, sizeof(text) - (size_t)at, "library=%s\n", c->library);
    if (c->copy_folder[0] && !strpbrk(c->copy_folder, "\r\n"))
        at += snprintf(text + at, sizeof(text) - (size_t)at, "copy_folder=%s\n", c->copy_folder);
    if (c->language[0] && !strpbrk(c->language, "\r\n"))
        at += snprintf(text + at, sizeof(text) - (size_t)at, "language=%s\n", c->language);
    if (c->background[0] && !strpbrk(c->background, "\r\n/"))
        at += snprintf(text + at, sizeof(text) - (size_t)at, "background=%s\n", c->background);
    at += snprintf(text + at, sizeof(text) - (size_t)at, "update_checked=%lld\n", (long long)c->update_checked);
    if (c->update_tag[0] && strspn(c->update_tag, "vV0123456789.") == strlen(c->update_tag))
        at += snprintf(text + at, sizeof(text) - (size_t)at, "update_tag=%s\n", c->update_tag);
    mkdir(folder, 0777);
    return configPath(path, sizeof(path), folder) && fileWriteSafe(path, text, (size_t)at);
}

// The choice nearest to value from below, moved by delta, around.
static int step(const int *choices, int count, int value, int delta)
{
    int index = 0;
    for (int i = 0; i < count; i++)
        if (choices[i] <= value)
            index = i;
    return choices[((index + delta) % count + count) % count];
}

int configShowSecondsStep(int seconds, int delta)
{
    return step(SECONDS, COUNT(SECONDS), seconds, delta);
}

int configCacheStep(int mb, int delta)
{
    return step(CACHE_MB, COUNT(CACHE_MB), mb, delta);
}
