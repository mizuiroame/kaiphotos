// The names copies get (transfer.h): plain ASCII, which the console's card
// lists (it hides names with other characters) and a Windows share takes, and
// never a name already taken: "a.jpg", then "a-2.jpg", "a-3.jpg"...
#pragma once

#include <stdbool.h>
#include <stddef.h>

#define COPY_NAME_MAX 128
#define COPY_PLAIN_MAX (COPY_NAME_MAX - 9)  // Room for "-999" before the extension.
#define COPY_TRIES_MAX 999

// name made plain: Latin letters lose their accents ("Café" -> "Cafe"), and
// what a card, a share or a web address can't take becomes '_' (one for a
// run of them); no dot or space at either end, never empty ("photo"); long
// names are cut, keeping the extension.
void copyNamePlain(const char *name, char *out, size_t size);

// The name a copy of the photo at path gets: a capture in the console's memory
// is named as the console names captures ("<16 digits>-<its game's id>.jpg"),
// so it's dated by its name and not shown twice; any other keeps its own name,
// made plain. False for a path without a name.
bool copyNameFor(const char *path, char *out, size_t size);

// Try n of a name: 1 is the name itself, then "stem-2.ext", "stem-3.ext"...
// False if n is under 1 or it doesn't fit.
bool copyNameTry(const char *name, int n, char *out, size_t size);
