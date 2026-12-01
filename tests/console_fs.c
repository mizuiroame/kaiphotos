#include "console_fs.h"

#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define OPEN_MAX_FILES 32

FILE *__real_fopen(const char *path, const char *mode);
int __real_fclose(FILE *f);
struct dirent *__real_readdir(DIR *dir);
int __real_rename(const char *from, const char *to);
FILE *__wrap_fopen(const char *path, const char *mode);
int __wrap_fclose(FILE *f);
struct dirent *__wrap_readdir(DIR *dir);
int __wrap_rename(const char *from, const char *to);

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static bool g_on = true;
static int g_refused;
static struct {
    FILE *file;
    char path[512];
} g_writing[OPEN_MAX_FILES];

void consoleFsOn(bool on)
{
    g_on = on;
}

int consoleFsRefused(void)
{
    return g_refused;
}

FILE *__wrap_fopen(const char *path, const char *mode)
{
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < OPEN_MAX_FILES && g_on; i++)
        if (g_writing[i].file && strcmp(g_writing[i].path, path) == 0) {
            g_refused++;
            pthread_mutex_unlock(&g_lock);
            errno = EBUSY;
            return NULL;
        }
    FILE *f = __real_fopen(path, mode);
    for (int i = 0; f && strpbrk(mode, "wa+") && i < OPEN_MAX_FILES; i++)
        if (!g_writing[i].file) {
            g_writing[i].file = f;
            snprintf(g_writing[i].path, sizeof(g_writing[i].path), "%s", path);
            break;
        }
    pthread_mutex_unlock(&g_lock);
    return f;
}

int __wrap_fclose(FILE *f)
{
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < OPEN_MAX_FILES; i++)
        if (g_writing[i].file == f)
            g_writing[i].file = NULL;
    pthread_mutex_unlock(&g_lock);
    return __real_fclose(f);
}

struct dirent *__wrap_readdir(DIR *dir)
{
    for (;;) {
        struct dirent *e = __real_readdir(dir);
        bool ascii = true;
        for (const char *p = e ? e->d_name : ""; *p; p++)
            ascii = ascii && (unsigned char)*p < 0x80;
        if (!e || ascii || !g_on)
            return e;
    }
}

int __wrap_rename(const char *from, const char *to)
{
    struct stat st;
    if (g_on && stat(to, &st) == 0) {
        errno = EEXIST;
        return -1;
    }
    return __real_rename(from, to);
}
