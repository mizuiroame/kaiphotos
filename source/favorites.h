// The favorites: photos' paths, kept in favorites.txt, one a line. They are
// KaiPhotos' own; nothing is written on the photos. A favorite whose photo is
// gone stays, in case the photo comes back.
#pragma once

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    char **paths;  // In order.
    size_t count, capacity;
} Favorites;

bool favoritesHas(const Favorites *f, const char *path);
// Adds or takes out. False if it can't be added.
bool favoritesSet(Favorites *f, const char *path, bool on);
void favoritesFree(Favorites *f);
void favoritesLoad(Favorites *f, const char *file);
bool favoritesSave(const Favorites *f, const char *file);
