// The console's file system, as far as the app could trip on it (with
// -Wl,--wrap=...): a file open for writing can't be opened again, a rename over
// a file fails, and names with other than ASCII aren't listed.
#pragma once

#include <stdbool.h>

// On in all tests; off makes the PC's own way back.
void consoleFsOn(bool on);
// Opens refused so far because the file was open for writing: the app must never do that.
int consoleFsRefused(void);
