// Stand-ins for copying and sending (transfer.h): a start only says it's at
// work, with what g_stub_transfer then holds; the preview ends it by hand.
#include <stdio.h>
#include <string.h>

#include "capsmem.h"
#include "dav.h"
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
