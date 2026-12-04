// Share on the local network's server (shareserver.h), on this computer's
// loopback: the page and its files, a photo shown, downloaded and as a
// thumbnail, HEAD, what it refuses, and that it stops listening when stopped.
// Also the page alone (sharepage.h) and the thumbnails turned (sharethumb.h).
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include "check.h"
#include "fixtures.h"
#include "httpserve.h"
#include "img.h"
#include "sharepage.h"
#include "shareserver.h"
#include "sharethumb.h"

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

static int g_thumbs_asked;

// The thumbnails as the server gets them: photo 0's only.
static uint8_t *fakeThumb(const char *path, uint64_t key, int orientation, size_t *size)
{
    g_thumbs_asked++;
    if (key != 100 || orientation != 6 || !strstr(path, "Caf"))
        return NULL;
    *size = 5;
    uint8_t *out = malloc(5);
    if (out)
        memcpy(out, "THUMB", 5);
    return out;
}

static void testServes(char *answer)
{
    CHECK(ask("GET / HTTP/1.1\r\nHost: x\r\n\r\n", answer, ANSWER_MAX) > 0);
    CHECK(strstr(answer, "200 OK") && strstr(answer, "href=\"/p/0\"") && strstr(answer, "href=\"/d/1\"") &&
          strstr(answer, "src=\"/t/2\"") && strstr(answer, "alt=\"Caf\xC3\xA9 &lt;1&gt;.jpg\"") &&
          strstr(answer, "<html lang=\"es\">") && !strstr(answer, DIR) && !strstr(answer, "<script>") &&
          !strstr(answer, "style=\""));
    CHECK(ask("GET /app.css HTTP/1.1\r\n\r\n", answer, ANSWER_MAX) > 0);
    CHECK(strstr(answer, "text/css") && strstr(answer, "\r\n\r\nCSS{}"));
    CHECK(ask("GET /app.js HTTP/1.1\r\n\r\n", answer, ANSWER_MAX) > 0 && strstr(answer, "\r\n\r\nJS;"));
    CHECK(ask("GET /icon.png HTTP/1.1\r\n\r\n", answer, ANSWER_MAX) > 0 && strstr(answer, "\r\n\r\nICON"));
    CHECK(ask("GET /seal.png HTTP/1.1\r\n\r\n", answer, ANSWER_MAX) > 0 && strstr(answer, "404"));  // None given.
    CHECK(ask("GET /t/0 HTTP/1.1\r\n\r\n", answer, ANSWER_MAX) > 0);
    CHECK(strstr(answer, "200 OK") && strstr(answer, "image/jpeg") && strstr(answer, "\r\n\r\nTHUMB"));
    CHECK(ask("GET /t/1 HTTP/1.1\r\n\r\n", answer, ANSWER_MAX) > 0 && strstr(answer, "404"));
    CHECK(ask("GET /t/3 HTTP/1.1\r\n\r\n", answer, ANSWER_MAX) > 0 && strstr(answer, "404"));
    CHECK(g_thumbs_asked == 2);  // /t/3 is past the last: never asked for.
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

static void testPage(void)
{
    const char *names[] = {"a\"b'.jpg", "<script>x</script>.png", ""};
    size_t size = 0;
    char *page = sharePageBuild(names, 3, "pt-BR", &size);
    CHECK(page && size == strlen(page));
    if (page) {
        CHECK(strstr(page, "lang=\"pt-BR\"") && strstr(page, "alt=\"a&quot;b&#39;.jpg\"") &&
              strstr(page, "&lt;script&gt;x&lt;/script&gt;.png") && !strstr(page, "<script>x") &&
              strstr(page, "href=\"/d/2\"") && !strstr(page, "/d/3") && strstr(page, "<em>3</em>") &&
              strstr(page, "src=\"/app.js\"") && strstr(page, "href=\"/app.css\""));
        free(page);
    }
    page = sharePageBuild(names, 0, "\"><x", &size);  // Not an id: English.
    CHECK(page && strstr(page, "lang=\"en\"") && !strstr(page, "<x") && !strstr(page, "<li>"));
    free(page);
    page = sharePageBuild(names, 1, "", &size);
    CHECK(page && strstr(page, "lang=\"en\""));
    free(page);
}

static void testTurn(void)
{
    const uint32_t in[6] = {1, 2, 3, 4, 5, 6};  // 3 x 2: 1 2 3 / 4 5 6.
    uint32_t out[6];
    shareTurnPixels(in, 3, 2, 6, out);  // A quarter clockwise: 2 x 3.
    CHECK(out[0] == 4 && out[1] == 1 && out[2] == 5 && out[3] == 2 && out[4] == 6 && out[5] == 3);
    shareTurnPixels(in, 3, 2, 3, out);  // Half a turn.
    CHECK(out[0] == 6 && out[1] == 5 && out[5] == 1);
    shareTurnPixels(in, 3, 2, 1, out);
    CHECK(!memcmp(in, out, sizeof(in)));
    char path[512];
    snprintf(path, sizeof(path), "%s/base.jpg", fixtureFolder());
    size_t size = 0;
    uint8_t *jpeg = shareThumbJpeg(path, 0x5EED, 6, &size);
    ImgInfo info;
    CHECK(jpeg && imgProbe(jpeg, size, &info) == IMG_OK && info.type == IMG_JPEG);
    free(jpeg);
    CHECK(!shareThumbJpeg(DIR "/missing.jpg", 0x5EEE, 1, &size));
}

void testShare(void)
{
    testPage();
    testTurn();
    mkdir(TMP_ROOT, 0755);
    mkdir(DIR, 0755);
    writeFile(DIR "/Caf\xC3\xA9 <1>.jpg", "JPEGDATA");
    writeFile(DIR "/b.png", "PNGDATA");
    ShareItem items[] = {{DIR "/Caf\xC3\xA9 <1>.jpg", "Caf\xC3\xA9 <1>.jpg", 100, 6},
                         {DIR "/b.png", "b.png", 101, 1},
                         {DIR "/nothing.jpg", NULL, 102, 1}};
    ShareFiles files = {.style = {"CSS{}", 5}, .script = {"JS;", 3}, .icon = {"ICON", 4}, .thumb = fakeThumb,
                        .lang = "es"};
    CHECK(shareStart(items, 3, &files));
    items[0].path = "changed";  // Copied: the server doesn't keep the caller's.
    ShareStatus s;
    shareStatus(&s);
    g_port = s.port;
    CHECK(s.running && s.port >= HTTP_PORT && s.count == 3 && !strncmp(s.address, "http://127.0.0.1:", 17));
    char *answer = malloc(ANSWER_MAX);
    if (answer)
        testServes(answer);
    shareStatus(&s);
    CHECK(s.served == 3);  // /p/1, /d/0 and HEAD /p/0: thumbnails and the page are not counted.
    shareStop();
    shareStatus(&s);
    CHECK(!s.running && (!answer || ask("GET / HTTP/1.1\r\n\r\n", answer, ANSWER_MAX) < 0));
    free(answer);
}
