// Albums: the library's folders that have photos. And the folders one inside
// another, as the Folders tab goes through them. From the index alone: the
// card isn't read.
#pragma once

#include "photoindex.h"

typedef struct {
    char path[PHOTO_PATH_MAX];
    const char *name;   // In path.
    size_t count;       // Photos in it (Folders: in the folders inside it too).
    uint32_t cover;     // The index's place of its newest photo (that can be shown, if any can).
    int64_t cover_taken;
    bool cover_shown;
    int64_t newest;     // The newest photo's date.
} Album;

typedef struct {
    Album *items;
    size_t count;
} AlbumList;

// Every folder with photos of its own, the newest first. The console's captures
// (capture.h) aren't in their folders: with captures, they are one album first
// of all (its path CAPTURE_ROOT), if there are any.
bool albumListBuild(AlbumList *list, const PhotoIndex *index, bool captures);
// The folders right inside folder that have photos, at any depth, by name.
bool albumListInside(AlbumList *list, const PhotoIndex *index, const char *folder);
void albumListFree(AlbumList *list);
// For photoListBuild: the photos right in the folder arg (a path); for
// CAPTURE_ROOT, every capture.
bool albumHas(const Photo *p, const void *folder);
// folder is root or inside it.
bool folderInside(const char *folder, const char *root);
// The folder that folder is in, not above root. False at root.
bool folderUp(char *folder, const char *root);
