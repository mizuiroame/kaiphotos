#include "capture.h"

#include <ctype.h>
#include <string.h>
#include <strings.h>

#include "capsmem.h"
#include "civil.h"

#define ROOT_LENGTH (sizeof(CAPTURE_ROOT) - 1)
#define NAME_DIGITS 16  // YYYYMMDDHHMMSS and two more.

bool captureIsPath(const char *path)
{
    if (capsMemIsPath(path))
        return true;  // One in the console's memory.
    return path && strncasecmp(path, CAPTURE_ROOT, ROOT_LENGTH) == 0 && path[ROOT_LENGTH] == '/' &&
           path[ROOT_LENGTH + 1] != '\0';
}

bool captureIsRoot(const char *path)
{
    if (!path || strncasecmp(path, CAPTURE_ROOT, ROOT_LENGTH) != 0)
        return false;
    for (const char *p = path + ROOT_LENGTH; *p; p++)
        if (*p != '/')
            return false;
    return true;
}

static int number(const char *p, int count)
{
    int n = 0;
    for (int i = 0; i < count; i++)
        n = n * 10 + (p[i] - '0');
    return n;
}

bool captureDateFromName(const char *name, int64_t *seconds)
{
    if (!name)
        return false;
    for (int i = 0; i < NAME_DIGITS; i++)
        if (!isdigit((unsigned char)name[i]))
            return false;
    if (name[NAME_DIGITS] != '-')
        return false;
    Civil c = {number(name, 4),      number(name + 4, 2),  number(name + 6, 2),
               number(name + 8, 2),  number(name + 10, 2), number(name + 12, 2)};
    if (c.year < 2000 || c.year > 2100 || c.hour > 23 || c.minute > 59 || c.second > 59 || !civilValid(&c))
        return false;
    *seconds = civilSeconds(&c);
    return true;
}

// a is b, or inside it (any case).
static bool within(const char *a, const char *b)
{
    size_t n = strlen(b);
    while (n > 0 && b[n - 1] == '/')
        n--;
    return n > 0 && strncasecmp(a, b, n) == 0 && (a[n] == '\0' || a[n] == '/');
}

bool captureScanBeside(const char *library)
{
    if (!library || !library[0])
        return true;
    size_t n = strlen(library);
    while (n > 1 && library[n - 1] == '/')
        n--;
    if (library[n - 1] == ':')
        return true;  // The card's top: its scan leaves "Nintendo" out.
    return !within(library, CAPTURE_ROOT) && !within(CAPTURE_ROOT, library);
}
