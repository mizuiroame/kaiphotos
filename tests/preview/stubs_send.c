// Stand-ins for copying and sending (transfer.h): a start only says it's at
// work, with what g_stub_transfer then holds; the preview ends it by hand.
#include <stdio.h>
#include <string.h>

#include "capsmem.h"
#include "dav.h"
#include "httpserve.h"
#include "shareserver.h"
#include "sharethumb.h"
#include "stubs.h"
#include "transfer.h"

TransferStatus g_stub_transfer;
int g_stub_transfer_starts;

bool transferWants(TransferTarget target, const char *path)
{
    bool network = davIsLocation(path);
    return target == TRANSFER_TO_CARD ? network || capsMemIsPath(path) : !network;
}

void transferCardSink(TransferSink *out, const char *folder)
{
    (void)folder;
    memset(out, 0, sizeof(*out));
}

void transferSetNetSink(const TransferSink *sink)
{
    (void)sink;
}

bool transferStart(TransferTarget target, const char *folder, char *const *paths, size_t count)
{
    if (g_stub_transfer.running || !count)
        return false;
    g_stub_transfer_starts++;
    g_stub_transfer = (TransferStatus){.target = target, .running = true, .total = count, .at = count / 3,
                                       .serial = g_stub_transfer.serial};
    snprintf(g_stub_transfer.folder, sizeof(g_stub_transfer.folder), "%s", folder);
    snprintf(g_stub_transfer.name, sizeof(g_stub_transfer.name), "%s", photoName(paths[0]));
    return true;
}

void transferStatus(TransferStatus *out)
{
    *out = g_stub_transfer;
}

void transferCancel(void)
{
    g_stub_transfer.stopping = g_stub_transfer.running;
}

void transferStop(void)
{
    transferCancel();
}

// Share on the local network: a start says it listens at a made-up address; nothing listens.
ShareStatus g_stub_share;

bool shareStart(const ShareItem *items, size_t count, const ShareFiles *files)
{
    (void)items;
    (void)files;
    g_stub_share = (ShareStatus){.running = true, .port = HTTP_PORT, .count = count, .served = 2};
    snprintf(g_stub_share.address, sizeof(g_stub_share.address), "http://192.168.0.42:%d/", HTTP_PORT);
    return true;
}

void shareStatus(ShareStatus *out)
{
    *out = g_stub_share;
}

void shareStop(void)
{
    g_stub_share.running = false;
}

uint8_t *shareThumbJpeg(const char *path, uint64_t key, int orientation, size_t *size)
{
    (void)path, (void)key, (void)orientation, (void)size;
    return NULL;
}
