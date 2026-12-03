#include "copyname.h"

#include <stdio.h>
#include <string.h>

#include "capsmem.h"
#include "photoindex.h"
#include "util.h"

// U+00C0 to U+00FF without their accents; '_' for the two signs among them.
static const char LATIN1[] = "AAAAAAACEEEEIIIIDNOOOOO_OUUUUYTsaaaaaaaceeeeiiiidnooooo_ouuuuyty";

static char plainChar(unsigned cp)
{
    if ((cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') || (cp >= '0' && cp <= '9'))
        return (char)cp;
    if (cp && strchr(" -_.,()+=", (int)cp))
        return (char)cp;
    if (cp >= 0xC0 && cp <= 0xFF)
        return LATIN1[cp - 0xC0];
    return 0;  // Replaced.
}

// The characters made plain, in out (room for size - 1), without trimming.
static void plainChars(const char *name, char *out, size_t size)
{
    size_t n = 0;
    bool replaced = false;
    for (const char *p = name; *p && n + 1 < size;) {
        char c = plainChar(utilNextCodePoint(&p));
        if (!c && replaced)
            continue;
        replaced = !c;
        out[n++] = c ? c : '_';
    }
    out[n] = '\0';
}

// Cuts a name to max bytes, keeping its extension when it's short.
static void cut(char *name, size_t max)
{
    size_t length = strlen(name);
    if (length <= max)
        return;
    const char *dot = strrchr(name, '.');
    size_t ext = dot && dot != name ? strlen(dot) : 0;
    if (ext && ext < max / 2) {
        memmove(name + max - ext, dot, ext + 1);
    } else {
        name[max] = '\0';
    }
}

void copyNamePlain(const char *name, char *out, size_t size)
{
    char text[COPY_NAME_MAX * 4];
    if (!size)
        return;
    plainChars(name ? name : "", text, sizeof(text));
    char *start = text + strspn(text, ". ");
    size_t length = strlen(start);
    while (length && (start[length - 1] == '.' || start[length - 1] == ' '))
        start[--length] = '\0';
    if (!length)
        start = "photo";
    size_t max = size - 1 < COPY_PLAIN_MAX ? size - 1 : COPY_PLAIN_MAX;
    char kept[COPY_NAME_MAX * 4];
    snprintf(kept, sizeof(kept), "%s", start);
    cut(kept, max);
    snprintf(out, size, "%s", kept);
}

bool copyNameFor(const char *path, char *out, size_t size)
{
    CapsMemEntry entry;
    if (capsMemParse(path, &entry)) {
        CapsMemFields f;
        char stamp[CAPS_MEM_STAMP];
        capsMemFields(&entry, &f);
        capsMemStamp(&entry, stamp);
        int n = snprintf(out, size, "%s-%016llX.jpg", stamp, (unsigned long long)f.title);
        return n > 0 && (size_t)n < size;
    }
    const char *name = photoName(path);
    if (!name[0])
        return false;
    copyNamePlain(name, out, size);
    return true;
}

bool copyNameTry(const char *name, int n, char *out, size_t size)
{
    if (n < 1)
        return false;
    int w;
    if (n == 1) {
        w = snprintf(out, size, "%s", name);
    } else {
        const char *dot = strrchr(name, '.');
        if (!dot || dot == name)
            dot = name + strlen(name);
        w = snprintf(out, size, "%.*s-%d%s", (int)(dot - name), name, n, dot);
    }
    return w > 0 && (size_t)w < size;
}
