// Share on the local network's requests and answers, without sockets (httpserve.h).
#include "httpserve.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

#define NUMBER_DIGITS_MAX 9

static HttpRequest answer(HttpRoute route)
{
    return (HttpRequest){.route = route};
}

// The photo number in target after prefix ("/p/"), digits only, no leading zero.
static bool photoNumber(const char *target, size_t len, size_t count, size_t *out)
{
    if (len < 4 || len > 3 + NUMBER_DIGITS_MAX || (len > 4 && target[3] == '0'))
        return false;
    size_t n = 0;
    for (size_t i = 3; i < len; i++) {
        if (target[i] < '0' || target[i] > '9')
            return false;
        n = n * 10 + (size_t)(target[i] - '0');
    }
    *out = n;
    return n < count;
}

static HttpRequest route(const char *target, size_t len, size_t count)
{
    if (len == 1 && target[0] == '/')
        return answer(HTTP_INDEX);
    HttpRequest r = answer(HTTP_NOT_FOUND);
    if (len >= 3 && (!memcmp(target, "/p/", 3) || !memcmp(target, "/d/", 3)) &&
        photoNumber(target, len, count, &r.photo))
        r.route = target[1] == 'p' ? HTTP_PHOTO : HTTP_DOWNLOAD;
    return r;
}

// Its request line: "METHOD SP TARGET SP HTTP/1.x", ending at line_end.
static HttpRequest requestLine(const char *buf, size_t line_end, size_t count)
{
    const char *sp1 = memchr(buf, ' ', line_end);
    if (!sp1)
        return answer(HTTP_BAD);
    size_t method = (size_t)(sp1 - buf), start = method + 1;
    const char *sp2 = memchr(buf + start, ' ', line_end - start);
    if (!sp2 || sp2 == buf + start)
        return answer(HTTP_BAD);
    size_t target = (size_t)(sp2 - buf) - start, version = line_end - (size_t)(sp2 - buf) - 1;
    if (version != 8 || memcmp(sp2 + 1, "HTTP/1.", 7) || (sp2[8] != '0' && sp2[8] != '1'))
        return answer(HTTP_BAD);
    bool get = method == 3 && !memcmp(buf, "GET", 3), head = method == 4 && !memcmp(buf, "HEAD", 4);
    if (!get && !head)
        return answer(HTTP_NOT_ALLOWED);
    for (size_t i = 0; i < target; i++)
        if ((unsigned char)buf[start + i] <= ' ' || (unsigned char)buf[start + i] >= 0x7F)
            return answer(HTTP_BAD);
    HttpRequest r = route(buf + start, target, count);
    r.head = head;
    return r;
}

HttpRequest httpParse(const char *buf, size_t len, size_t count)
{
    size_t scan = len < HTTP_REQUEST_MAX ? len : HTTP_REQUEST_MAX;
    for (size_t i = 0; i < scan; i++)
        if (buf[i] == '\0')
            return answer(HTTP_BAD);
    const char *end = NULL;
    for (size_t i = 0; i + 3 < scan && !end; i++)
        if (!memcmp(buf + i, "\r\n\r\n", 4))
            end = buf + i;
    if (!end)
        return answer(len >= HTTP_REQUEST_MAX ? HTTP_TOO_LARGE : HTTP_WAIT);
    const char *line = memchr(buf, '\r', (size_t)(end - buf) + 1);
    return requestLine(buf, (size_t)(line - buf), count);
}

static const char *statusLine(HttpRoute route)
{
    switch (route) {
    case HTTP_INDEX:
    case HTTP_PHOTO:
    case HTTP_DOWNLOAD: return "200 OK";
    case HTTP_NOT_FOUND: return "404 Not Found";
    case HTTP_NOT_ALLOWED: return "405 Method Not Allowed";
    case HTTP_TOO_LARGE: return "431 Request Header Fields Too Large";
    default: return "400 Bad Request";
    }
}

const char *httpErrorBody(HttpRoute route)
{
    switch (route) {
    case HTTP_NOT_FOUND: return "<!DOCTYPE html><title>KaiPhotos</title><p>Not here. <a href=\"/\">The photos</a></p>\n";
    case HTTP_NOT_ALLOWED: return "<!DOCTYPE html><title>KaiPhotos</title><p>Photos can only be looked at here.</p>\n";
    default: return "<!DOCTYPE html><title>KaiPhotos</title><p>That isn't a request KaiPhotos understands.</p>\n";
    }
}

size_t httpHead(HttpRoute route, const char *type, size_t length, const char *name, char *out, size_t size)
{
    bool ok = route == HTTP_INDEX || route == HTTP_PHOTO || route == HTTP_DOWNLOAD;
    if (!ok) {
        type = "text/html; charset=utf-8";
        length = strlen(httpErrorBody(route));
    }
    int n = snprintf(out, size,
                     "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nConnection: close\r\n"
                     "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
                     "Content-Security-Policy: default-src 'none'; img-src 'self'; style-src 'unsafe-inline'\r\n"
                     "Referrer-Policy: no-referrer\r\n%s%s%s%s\r\n",
                     statusLine(route), type, length, route == HTTP_NOT_ALLOWED ? "Allow: GET, HEAD\r\n" : "",
                     name ? "Content-Disposition: attachment; filename=\"" : "", name ? name : "",
                     name ? "\"\r\n" : "");
    return n > 0 && (size_t)n < size ? (size_t)n : 0;
}

const char *httpPhotoType(const char *name)
{
    const char *dot = strrchr(name, '.');
    if (dot && !strcasecmp(dot, ".png"))
        return "image/png";
    if (dot && !strcasecmp(dot, ".webp"))
        return "image/webp";
    if (dot && !strcasecmp(dot, ".gif"))
        return "image/gif";
    return "image/jpeg";
}

bool httpEscape(const char *text, char *out, size_t size, size_t *at)
{
    for (; *text; text++) {
        const char *put = NULL;
        switch (*text) {
        case '&': put = "&amp;"; break;
        case '<': put = "&lt;"; break;
        case '>': put = "&gt;"; break;
        case '"': put = "&quot;"; break;
        case '\'': put = "&#39;"; break;
        default: break;
        }
        size_t n = put ? strlen(put) : 1;
        if (*at + n >= size)
            return false;
        memcpy(out + *at, put ? put : text, n);
        *at += n;
    }
    out[*at] = '\0';
    return true;
}
