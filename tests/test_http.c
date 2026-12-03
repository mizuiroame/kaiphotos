// Share on the local network's request parser and answers (httpserve.h):
// only GET and HEAD of "/", "/p/N" and "/d/N", nothing that names a path,
// and random and broken requests never read past what was received.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "httpserve.h"

#define FUZZ_ROUNDS 20000
#define FUZZ_LEN_MAX 300

static HttpRequest parse(const char *text, size_t count)
{
    return httpParse(text, strlen(text), count);
}

static void testRoutes(void)
{
    HttpRequest r = parse("GET / HTTP/1.1\r\nHost: x\r\n\r\n", 3);
    CHECK(r.route == HTTP_INDEX && !r.head);
    r = parse("GET /p/2 HTTP/1.1\r\n\r\n", 3);
    CHECK(r.route == HTTP_PHOTO && r.photo == 2);
    r = parse("HEAD /d/0 HTTP/1.0\r\n\r\n", 3);
    CHECK(r.route == HTTP_DOWNLOAD && r.photo == 0 && r.head);
    CHECK(parse("GET /p/3 HTTP/1.1\r\n\r\n", 3).route == HTTP_NOT_FOUND);  // Past the last.
    CHECK(parse("GET /p/02 HTTP/1.1\r\n\r\n", 3).route == HTTP_NOT_FOUND);
    CHECK(parse("GET /p/ HTTP/1.1\r\n\r\n", 3).route == HTTP_NOT_FOUND);
    CHECK(parse("GET /p/-1 HTTP/1.1\r\n\r\n", 3).route == HTTP_NOT_FOUND);
    CHECK(parse("GET /p/1234567890 HTTP/1.1\r\n\r\n", 3).route == HTTP_NOT_FOUND);
    CHECK(parse("GET /p/99999999999999999999 HTTP/1.1\r\n\r\n", 3).route == HTTP_NOT_FOUND);
    CHECK(parse("GET /p/1/ HTTP/1.1\r\n\r\n", 3).route == HTTP_NOT_FOUND);
    CHECK(parse("GET /p/1?x HTTP/1.1\r\n\r\n", 3).route == HTTP_NOT_FOUND);
    CHECK(parse("GET /x/1 HTTP/1.1\r\n\r\n", 3).route == HTTP_NOT_FOUND);
    CHECK(parse("GET /p/0 HTTP/1.1\r\n\r\n", 0).route == HTTP_NOT_FOUND);
}

static void testNoPaths(void)
{
    static const char *const TRIES[] = {
        "GET /../config/network.txt HTTP/1.1\r\n\r\n", "GET /%2e%2e/ HTTP/1.1\r\n\r\n",
        "GET /p/../../x HTTP/1.1\r\n\r\n",               "GET //etc/passwd HTTP/1.1\r\n\r\n",
        "GET sdmc:/photos HTTP/1.1\r\n\r\n",             "GET http://host/ HTTP/1.1\r\n\r\n",
        "GET /index.html HTTP/1.1\r\n\r\n",              "GET * HTTP/1.1\r\n\r\n",
    };
    for (size_t i = 0; i < sizeof(TRIES) / sizeof(TRIES[0]); i++)
        CHECK(parse(TRIES[i], 5).route == HTTP_NOT_FOUND);
}

static void testBroken(void)
{
    CHECK(parse("GET / HTTP/1.1\r\n", 1).route == HTTP_WAIT);
    CHECK(parse("", 1).route == HTTP_WAIT);
    CHECK(parse("POST / HTTP/1.1\r\n\r\n", 1).route == HTTP_NOT_ALLOWED);
    CHECK(parse("PUT /p/0 HTTP/1.1\r\n\r\n", 1).route == HTTP_NOT_ALLOWED);
    CHECK(parse("DELETE /p/0 HTTP/1.1\r\n\r\n", 1).route == HTTP_NOT_ALLOWED);
    CHECK(parse("get / HTTP/1.1\r\n\r\n", 1).route == HTTP_NOT_ALLOWED);
    CHECK(parse("GET / HTTP/2.0\r\n\r\n", 1).route == HTTP_BAD);
    CHECK(parse("GET / HTTP/1.1 x\r\n\r\n", 1).route == HTTP_BAD);
    CHECK(parse("GET /\r\n\r\n", 1).route == HTTP_BAD);
    CHECK(parse("GET  / HTTP/1.1\r\n\r\n", 1).route == HTTP_BAD);
    CHECK(parse("GET /\x7F HTTP/1.1\r\n\r\n", 1).route == HTTP_BAD);
    CHECK(httpParse("GET /\0 HTTP/1.1\r\n\r\n", 19, 1).route == HTTP_BAD);
    char *big = malloc(HTTP_REQUEST_MAX + 10);
    memset(big, 'a', HTTP_REQUEST_MAX + 10);
    memcpy(big, "GET / HTTP/1.1\r\nX: ", 19);
    CHECK(httpParse(big, HTTP_REQUEST_MAX - 1, 1).route == HTTP_WAIT);
    CHECK(httpParse(big, HTTP_REQUEST_MAX, 1).route == HTTP_TOO_LARGE);
    CHECK(httpParse(big, HTTP_REQUEST_MAX + 10, 1).route == HTTP_TOO_LARGE);
    memcpy(big + HTTP_REQUEST_MAX - 4, "\r\n\r\n", 4);  // Just inside.
    CHECK(httpParse(big, HTTP_REQUEST_MAX, 1).route == HTTP_INDEX);
    free(big);
}

static void testAnswers(void)
{
    char head[HTTP_HEAD_MAX];
    size_t n = httpHead(HTTP_DOWNLOAD, "image/jpeg", 1234, "Cafe.jpg", head, sizeof(head));
    CHECK(n == strlen(head) && !strncmp(head, "HTTP/1.1 200 OK\r\n", 17));
    CHECK(strstr(head, "Content-Length: 1234\r\n") && strstr(head, "filename=\"Cafe.jpg\"") &&
          strstr(head, "Connection: close") && !strcmp(head + n - 4, "\r\n\r\n"));
    n = httpHead(HTTP_PHOTO, "image/png", 5, NULL, head, sizeof(head));
    CHECK(n && !strstr(head, "Content-Disposition") && strstr(head, "image/png"));
    n = httpHead(HTTP_NOT_ALLOWED, NULL, 0, NULL, head, sizeof(head));
    CHECK(n && strstr(head, "405") && strstr(head, "Allow: GET, HEAD"));
    char len[64];
    snprintf(len, sizeof(len), "Content-Length: %zu\r\n", strlen(httpErrorBody(HTTP_NOT_FOUND)));
    CHECK(httpHead(HTTP_NOT_FOUND, NULL, 0, NULL, head, sizeof(head)) && strstr(head, "404") && strstr(head, len));
    CHECK(httpHead(HTTP_INDEX, "text/html", 1, NULL, head, 20) == 0);  // Doesn't fit.
    CHECK(!strcmp(httpPhotoType("a.PNG"), "image/png") && !strcmp(httpPhotoType("a.webp"), "image/webp") &&
          !strcmp(httpPhotoType("a.gif"), "image/gif") && !strcmp(httpPhotoType("a"), "image/jpeg"));
    char out[64];
    size_t at = 0;
    CHECK(httpEscape("<a href=\"x\">&'", out, sizeof(out), &at) &&
          !strcmp(out, "&lt;a href=&quot;x&quot;&gt;&amp;&#39;"));
    at = 0;
    CHECK(!httpEscape("<<<<<<<<<<", out, 20, &at) && at < 20);
}

// Random bytes, and requests cut short or changed: an answer, never a read past len.
static void testFuzz(void)
{
    static const char SEED[] = "GET /p/12 HTTP/1.1\r\nHost: 192.168.1.5:8080\r\n\r\n";
    unsigned seed = 7;
    int answered = 0;
    for (int round = 0; round < FUZZ_ROUNDS; round++) {
        size_t len = (size_t)(rand_r(&seed) % FUZZ_LEN_MAX);
        char *buf = malloc(len ? len : 1);  // Exactly len: ASan sees a read past it.
        if (round % 2) {
            for (size_t i = 0; i < len; i++)
                buf[i] = (char)(rand_r(&seed) % 256);
        } else {
            for (size_t i = 0; i < len; i++)
                buf[i] = SEED[i % (sizeof(SEED) - 1)];
            if (len)
                buf[rand_r(&seed) % len] = (char)(rand_r(&seed) % 256);
        }
        HttpRequest r = httpParse(buf, len, 20);
        answered += r.route >= HTTP_WAIT && r.route <= HTTP_TOO_LARGE &&
                    ((r.route != HTTP_PHOTO && r.route != HTTP_DOWNLOAD) || r.photo < 20);
        free(buf);
    }
    CHECK(answered == FUZZ_ROUNDS);
}

void testHttp(void)
{
    testRoutes();
    testNoPaths();
    testBroken();
    testAnswers();
    testFuzz();
}
