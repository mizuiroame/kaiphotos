// Share on the local network's server (shareserver.h), on this computer's
// loopback: the page, a photo shown and downloaded, HEAD, what it refuses,
// and that it stops listening when stopped.
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include "check.h"
#include "httpserve.h"
#include "shareserver.h"

#define DIR TMP_ROOT "/share"
#define ANSWER_MAX (64 * 1024)

static int g_port;

// Sends request and reads the whole answer (the server closes after it); its length, or -1.
static int ask(const char *request, char *out, size_t size)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons((uint16_t)g_port)};
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (fd < 0 || connect(fd, (struct sockaddr *)&a, sizeof(a)) != 0) {
        if (fd >= 0)
            close(fd);
        return -1;
    }
    send(fd, request, strlen(request), 0);
    size_t at = 0;
    ssize_t n;
    while (at + 1 < size && (n = recv(fd, out + at, size - at - 1, 0)) > 0)
        at += (size_t)n;
    out[at] = '\0';
    close(fd);
    return (int)at;
}

static void writeFile(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (f) {
        fputs(text, f);
        fclose(f);
    }
}

static void testServes(char *answer)
{
    CHECK(ask("GET / HTTP/1.1\r\nHost: x\r\n\r\n", answer, ANSWER_MAX) > 0);
    CHECK(strstr(answer, "200 OK") && strstr(answer, "href=\"/p/0\"") && strstr(answer, "href=\"/d/1\"") &&
          strstr(answer, ">Cafe _1_.jpg</a>") && !strstr(answer, DIR));
    CHECK(ask("GET /p/1 HTTP/1.1\r\n\r\n", answer, ANSWER_MAX) > 0);
    CHECK(strstr(answer, "image/png") && strstr(answer, "\r\n\r\nPNGDATA") && !strstr(answer, "attachment"));
    CHECK(ask("GET /d/0 HTTP/1.1\r\n\r\n", answer, ANSWER_MAX) > 0);
    CHECK(strstr(answer, "attachment; filename=\"Cafe _1_.jpg\"") && strstr(answer, "\r\n\r\nJPEGDATA"));
    CHECK(ask("HEAD /p/0 HTTP/1.1\r\n\r\n", answer, ANSWER_MAX) > 0);
    CHECK(strstr(answer, "Content-Length: 8\r\n") && !strstr(answer, "JPEGDATA"));
    CHECK(ask("POST /p/0 HTTP/1.1\r\nContent-Length: 3\r\n\r\nabc", answer, ANSWER_MAX) > 0 && strstr(answer, "405"));
    CHECK(ask("GET /../share/a.jpg HTTP/1.1\r\n\r\n", answer, ANSWER_MAX) > 0 && strstr(answer, "404"));
    CHECK(ask("GET /p/2 HTTP/1.1\r\n\r\n", answer, ANSWER_MAX) > 0 && strstr(answer, "404"));
    CHECK(ask("GET /p/3 HTTP/1.1\r\n\r\n", answer, ANSWER_MAX) > 0 && strstr(answer, "404"));  // Past the last.
    CHECK(ask("nonsense\r\n\r\n", answer, ANSWER_MAX) > 0 && strstr(answer, "400"));
}

void testShare(void)
{
    mkdir(TMP_ROOT, 0755);
    mkdir(DIR, 0755);
    writeFile(DIR "/Caf\xC3\xA9 <1>.jpg", "JPEGDATA");
    writeFile(DIR "/b.png", "PNGDATA");
    char *paths[] = {DIR "/Caf\xC3\xA9 <1>.jpg", DIR "/b.png", DIR "/nothing.jpg"};
    CHECK(shareStart(paths, 3));
    ShareStatus s;
    shareStatus(&s);
    g_port = s.port;
    CHECK(s.running && s.port >= HTTP_PORT && s.count == 3 && !strncmp(s.address, "http://127.0.0.1:", 17));
    char *answer = malloc(ANSWER_MAX);
    if (answer)
        testServes(answer);
    shareStatus(&s);
    CHECK(s.served == 3);  // /p/1, /d/0 and HEAD /p/0.
    shareStop();
    shareStatus(&s);
    CHECK(!s.running && (!answer || ask("GET / HTTP/1.1\r\n\r\n", answer, ANSWER_MAX) < 0));
    free(answer);
}
