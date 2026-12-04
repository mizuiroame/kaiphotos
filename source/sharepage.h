// Share on the local network's page (shareserver.h): the HTML listing the
// photos shared, by number, with the texts in KaiPhotos' language. Its style
// and script are files of their own (data/share.css, data/share.js), served
// by the console too: the page fetches nothing from anywhere else. Pure: tested
// on the computer (tests/test_sharepage.c).
#pragma once

#include <stddef.h>

// The page for count photos with these names (shown, escaped here), in the
// language lang ("es"; anything but letters and '-' is "en"). Free it; NULL if
// there's no memory. *size: its length.
char *sharePageBuild(const char *const *names, size_t count, const char *lang, size_t *size);
