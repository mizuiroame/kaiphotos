// Share on the local network's HTTP side, with no sockets: what a request
// asks for, and the headers that answer it. Only GET and HEAD of "/" (the
// page), its four files ("/app.css", "/app.js", "/icon.png", "/seal.png"),
// and "/p/N" (photo N, shown), "/d/N" (photo N, downloaded) and "/t/N" (photo
// N's thumbnail): there are no paths in a request, only numbers into the list
// shared, so nothing else on the console can be named. Tested and fuzzed on
// the computer (tests/test_http.c).
#pragma once

#include <stdbool.h>
#include <stddef.h>

#define HTTP_REQUEST_MAX 8192  // A request's line and headers, at most.
#define HTTP_HEAD_MAX 1024
#define HTTP_PORT 8080

typedef enum {
    HTTP_WAIT,         // Not all of it yet: read more.
    HTTP_INDEX,        // "/": the page listing them.
    HTTP_PHOTO,        // "/p/N": photo N, to show.
    HTTP_DOWNLOAD,     // "/d/N": photo N, to keep.
    HTTP_THUMB,        // "/t/N": photo N, small (a JPEG).
    HTTP_STYLE,        // "/app.css": the page's style,
    HTTP_SCRIPT,       // "/app.js": its script,
    HTTP_ICON,         // "/icon.png": KaiPhotos' icon,
    HTTP_SEAL,         // "/seal.png": Mizuiro's seal.
    HTTP_BAD,          // 400: not a request.
    HTTP_NOT_FOUND,    // 404: no such page or photo.
    HTTP_NOT_ALLOWED,  // 405: not GET or HEAD.
    HTTP_TOO_LARGE,    // 431: its headers are too long.
} HttpRoute;

typedef struct {
    HttpRoute route;
    bool head;     // HEAD: the headers only.
    size_t photo;  // HTTP_PHOTO, HTTP_DOWNLOAD and HTTP_THUMB: which.
} HttpRequest;

// What the request in buf (len bytes received so far) asks for, with count photos shared.
HttpRequest httpParse(const char *buf, size_t len, size_t count);

// The status line and headers of an answer: 200 with a body of length bytes
// of type (and, if name, a download called name), or an error's. Its length, or 0.
size_t httpHead(HttpRoute route, const char *type, size_t length, const char *name, char *out, size_t size);

// True for the routes answered with 200.
bool httpRouteOk(HttpRoute route);
// The type of a route's fixed files (the page's and its four), or NULL.
const char *httpFileType(HttpRoute route);

// A short page for an error's body.
const char *httpErrorBody(HttpRoute route);

// The type of a photo by its name: image/jpeg, image/png, image/webp, image/gif.
const char *httpPhotoType(const char *name);

// Appends text to out (of size, used *at) with &, <, >, " and ' escaped; false if it didn't fit.
bool httpEscape(const char *text, char *out, size_t size, size_t *at);
