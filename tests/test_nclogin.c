// Nextcloud's Login Flow v2, its pure part (nclogin.h).
#include <string.h>

#include "check.h"
#include "nclogin.h"

static void testStartUrl(void)
{
    char url[NC_URL_MAX];
    CHECK(ncStartUrl("cloud.example.com", url, sizeof(url)));
    CHECK(!strcmp(url, "https://cloud.example.com/index.php/login/v2"));
    CHECK(ncStartUrl("http://192.168.0.5:8080/", url, sizeof(url)));
    CHECK(!strcmp(url, "http://192.168.0.5:8080/index.php/login/v2"));
    CHECK(ncStartUrl("https://example.com/nextcloud", url, sizeof(url)));
    CHECK(!strcmp(url, "https://example.com/nextcloud/index.php/login/v2"));
    CHECK(!ncStartUrl("", url, sizeof(url)));
    CHECK(!ncStartUrl("ftp://nas", url, sizeof(url)));
    CHECK(!ncStartUrl("user:pw@cloud", url, sizeof(url)));
    CHECK(!ncStartUrl("https://", url, sizeof(url)));
    CHECK(!ncStartUrl("cloud.example.com", url, 10));
}

static void testParseStart(void)
{
    NcFlow f;
    CHECK(ncParseStart("{\"poll\":{\"token\":\"abc+/=\",\"endpoint\":\"https://c.example/login/v2/poll\"},"
                       "\"login\":\"https://c.example/login/v2/flow/xyz\"}",
                       &f));
    CHECK(!strcmp(f.token, "abc+/=") && !strcmp(f.endpoint, "https://c.example/login/v2/poll"));
    CHECK(!strcmp(f.login, "https://c.example/login/v2/flow/xyz"));
    char body[64];
    CHECK(ncPollBody(&f, body, sizeof(body)) && !strcmp(body, "token=abc%2B%2F%3D"));
    CHECK(!ncPollBody(&f, body, 8));
    CHECK(!ncParseStart("{\"poll\":{\"token\":\"a\",\"endpoint\":\"file:///etc\"},\"login\":\"https://c/x\"}", &f));
    CHECK(!ncParseStart("{\"poll\":{\"token\":\"a\"},\"login\":\"https://c/x\"}", &f));
    CHECK(!ncParseStart("{\"poll\":{\"token\":1,\"endpoint\":\"https://c/p\"},\"login\":\"https://c/x\"}", &f));
    CHECK(!ncParseStart("not json", &f) && !f.token[0]);
    CHECK(!ncParseStart("", &f));
}

static void testParseDone(void)
{
    DavAccount a;
    CHECK(ncParseDone("{\"server\":\"https://c.example/\",\"loginName\":\"ana maria@x.org\",\"appPassword\":\"Ap-1\"}",
                      &a));
    CHECK(!strcmp(a.address, "https://c.example/remote.php/dav/files/ana%20maria%40x.org/"));
    CHECK(!strcmp(a.user, "ana maria@x.org") && !strcmp(a.password, "Ap-1"));
    CHECK(davProtocolOf(a.address) == DAV_WEBDAV);
    char text[1024];
    CHECK(davAccountWrite(&a, text, sizeof(text)) && !strstr(text, "Ap-1"));  // Encoded on the card, as WebDAV's.
    CHECK(!ncParseDone("{\"server\":\"javascript:x\",\"loginName\":\"u\",\"appPassword\":\"p\"}", &a));
    CHECK(!ncParseDone("{\"server\":\"https://c\",\"loginName\":\"\",\"appPassword\":\"p\"}", &a) && !a.address[0]);
    CHECK(!ncParseDone("{\"server\":\"https://c\",\"loginName\":\"u\"}", &a));
    CHECK(!ncParseDone("[]", &a));
}

void testNcLogin(void)
{
    testStartUrl();
    testParseStart();
    testParseDone();
}
