// The thumbnails' cache on the card: small JPEGs named by photoKey, up to a
// limit, the least used going first. They are copies of the photos, not
// encrypted: Settings says so, and clears them. Any thread may use it.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The folder (made if it isn't there), and the limit in bytes; 0 keeps nothing new.
// What's in it is counted at the first use, on the thread that does it.
void thumbStoreOpen(const char *folder, uint64_t limit);
void thumbStoreClose(void);
void thumbStoreSetLimit(uint64_t limit);

// A thumbnail's JPEG, NULL if there's none; free it.
uint8_t *thumbStoreLoad(uint64_t key, size_t *size);
void thumbStoreSave(uint64_t key, const uint8_t *jpeg, size_t size);
// One that can't be decoded goes.
void thumbStoreDrop(uint64_t key);
// Removes them all.
void thumbStoreClear(void);
// How much they take. False while it isn't known yet.
bool thumbStoreSize(uint64_t *bytes, size_t *count);
