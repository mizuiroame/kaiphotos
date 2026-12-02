// The album service's calls for capsmem.c, on the console. Only those
// NXGallery's Switch 2 build makes (MIT, Copyright (c) 2020-2022 Jonathan
// Verbeek; app/source/main.cpp and app/source/core/albumfiles.cpp):
// capsaInitialize, capsaGetAlbumFileCount and capsaGetAlbumFileList for the
// console's memory (CapsAlbumStorage_Nand), capsaLoadAlbumFile, capsaExit.
#ifdef __SWITCH__

#include <stdlib.h>
#include <string.h>
#include <switch.h>

#include "capsmem.h"

_Static_assert(sizeof(CapsAlbumFileId) == CAPS_MEM_ID_BYTES, "the album's ids are 24 bytes");

static uint32_t switchOpen(void)
{
    return capsaInitialize();
}

static uint32_t switchCount(uint64_t *count)
{
    u64 total = 0;
    Result r = capsaGetAlbumFileCount(CapsAlbumStorage_Nand, &total);
    *count = total;
    return r;
}

// Entries as the service writes them; only as many as it says it wrote and the room holds.
static uint32_t switchList(CapsMemEntry *entries, uint64_t room, uint64_t *written)
{
    CapsAlbumEntry *raw = calloc((size_t)room, sizeof(CapsAlbumEntry));
    if (!raw)
        return MAKERESULT(Module_Libnx, LibnxError_OutOfMemory);
    u64 count = 0;
    Result r = capsaGetAlbumFileList(CapsAlbumStorage_Nand, &count, raw, room);
    *written = R_SUCCEEDED(r) ? count : 0;
    uint64_t n = *written < room ? *written : room;
    for (uint64_t i = 0; i < n; i++) {
        memcpy(entries[i].id, &raw[i].file_id, CAPS_MEM_ID_BYTES);
        entries[i].size = raw[i].size;
    }
    free(raw);
    return r;
}

static uint32_t switchLoad(const CapsMemEntry *entry, void *buffer, uint64_t size, uint64_t *got)
{
    CapsAlbumFileId id;
    memcpy(&id, entry->id, CAPS_MEM_ID_BYTES);  // As it was listed.
    u64 out = 0;
    Result r = capsaLoadAlbumFile(&id, &out, buffer, size);
    *got = out;
    return r;
}

static void switchClose(void)
{
    capsaExit();
}

const CapsMemBackend *capsMemSwitchBackend(void)
{
    static const CapsMemBackend BACKEND = {switchOpen, switchCount, switchList, switchLoad, switchClose};
    return &BACKEND;
}

#endif
