// The network folder as a place for copies (transfer.h): the folder KaiPhotos
// at its top, made if it isn't there, and its names learned once so a taken
// one is passed over before asking; the server still refuses to write over a
// file (davWriteNew), for one that came meanwhile.
#include "transfernet.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "davnet.h"
#include "transfer.h"

#define FOLDER DAV_PREFIX TRANSFER_FOLDER

static struct {
    char (*names)[DAV_NAME_MAX];  // In the folder: listed, then written.
    size_t count, capacity;
} g_names;  // Used by the transfer's thread only.

static bool addName(const char *name)
{
    if (g_names.count == g_names.capacity) {
        size_t grown = g_names.capacity ? g_names.capacity * 2 : 64;
        void *more = realloc(g_names.names, grown * sizeof(*g_names.names));
        if (!more)
            return false;
        g_names.names = more;
        g_names.capacity = grown;
    }
    snprintf(g_names.names[g_names.count++], DAV_NAME_MAX, "%s", name);
    return true;
}

static bool netPrepare(void *ctx, char *why, size_t why_size)
{
    (void)ctx;
    g_names.count = 0;
    if (!davMakeFolder(FOLDER, why, why_size))
        return false;
    DavEntry *entries;
    size_t count;
    if (!davList(FOLDER, &entries, &count, why, why_size))
        return false;
    for (size_t i = 0; i < count; i++)
        addName(entries[i].name);
    free(entries);
    return true;
}

// Any case: a Windows share takes "A.JPG" for "a.jpg".
static bool netTaken(void *ctx, const char *name)
{
    (void)ctx;
    for (size_t i = 0; i < g_names.count; i++)
        if (!strcasecmp(g_names.names[i], name))
            return true;
    return false;
}

static TransferWrite netWrite(void *ctx, const char *name, const uint8_t *data, size_t size, char *why,
                              size_t why_size)
{
    (void)ctx;
    char location[DAV_ADDRESS_MAX];
    int n = snprintf(location, sizeof(location), "%s/%s", FOLDER, name);
    if (n <= 0 || (size_t)n >= sizeof(location))
        return TRANSFER_TAKEN;  // Too long: another name won't do better, the tries run out.
    DavWrite w = davWriteNew(location, data, size, why, why_size);
    if (w != DAV_WRITE_FAILED)
        addName(name);  // Written, or there already: taken either way.
    return w == DAV_WRITE_OK ? TRANSFER_WROTE : w == DAV_WRITE_EXISTS ? TRANSFER_TAKEN : TRANSFER_FAILED;
}

void transferNetUse(void)
{
    static const TransferSink SINK = {netPrepare, netTaken, netWrite, NULL};
    transferSetNetSink(&SINK);
}

void transferNetExit(void)
{
    transferSetNetSink(NULL);
    free(g_names.names);
    memset(&g_names, 0, sizeof(g_names));
}
