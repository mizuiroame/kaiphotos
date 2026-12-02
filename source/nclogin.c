#include "nclogin.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "cJSON.h"

#define START_PATH "/index.php/login/v2"
#define FILES_PATH "/remote.php/dav/files/"

static bool isWebUrl(const char *s)
{
    return s && (!strncasecmp(s, "https://", 8) || !strncasecmp(s, "http://", 7)) && !strpbrk(s, " \t\r\n\"<>");
}

bool ncStartUrl(const char *typed, char *out, size_t size)
{
    while (*typed == ' ')
        typed++;
    if (!*typed || strpbrk(typed, " \t\r\n\"<>\\@"))
        return false;
    bool scheme = strstr(typed, "://") != NULL;
    if (scheme && !isWebUrl(typed))
        return false;
    size_t length = strlen(typed);
    while (length && typed[length - 1] == '/')
        length--;
    size_t host = scheme ? strstr(typed, "://") - typed + 3 : 0;
    if (length <= host)
        return false;
    int n = snprintf(out, size, "%s%.*s%s", scheme ? "" : "https://", (int)length, typed, START_PATH);
    return n > 0 && (size_t)n < size;
}

static bool copyString(const cJSON *item, char *out, size_t size)
{
    if (!cJSON_IsString(item) || !item->valuestring)
        return false;
    size_t n = strlen(item->valuestring);
    if (n == 0 || n >= size)
        return false;
    memcpy(out, item->valuestring, n + 1);
    return true;
}

bool ncParseStart(const char *json, NcFlow *out)
{
    memset(out, 0, sizeof(*out));
    cJSON *root = cJSON_Parse(json);
    const cJSON *poll = cJSON_GetObjectItemCaseSensitive(root, "poll");
    bool ok = copyString(cJSON_GetObjectItemCaseSensitive(poll, "token"), out->token, sizeof(out->token)) &&
              copyString(cJSON_GetObjectItemCaseSensitive(poll, "endpoint"), out->endpoint, sizeof(out->endpoint)) &&
              copyString(cJSON_GetObjectItemCaseSensitive(root, "login"), out->login, sizeof(out->login)) &&
              isWebUrl(out->endpoint) && isWebUrl(out->login);
    cJSON_Delete(root);
    if (!ok)
        memset(out, 0, sizeof(*out));
    return ok;
}

static bool unreserved(unsigned char c)
{
    return isalnum(c) || c == '-' || c == '.' || c == '_' || c == '~';
}

// Percent-encodes s after out's text. False if it doesn't fit.
static bool appendEncoded(char *out, size_t size, const char *s)
{
    size_t n = strlen(out);
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        int w = unreserved(*p) ? snprintf(out + n, size - n, "%c", *p) : snprintf(out + n, size - n, "%%%02X", *p);
        if (w < 0 || (size_t)w >= size - n)
            return false;
        n += (size_t)w;
    }
    return true;
}

bool ncParseDone(const char *json, DavAccount *out)
{
    memset(out, 0, sizeof(*out));
    char server[DAV_ADDRESS_MAX], password[DAV_TEXT_MAX], address[DAV_ADDRESS_MAX];
    cJSON *root = cJSON_Parse(json);
    bool ok = copyString(cJSON_GetObjectItemCaseSensitive(root, "server"), server, sizeof(server)) &&
              copyString(cJSON_GetObjectItemCaseSensitive(root, "loginName"), out->user, sizeof(out->user)) &&
              copyString(cJSON_GetObjectItemCaseSensitive(root, "appPassword"), password, sizeof(password)) &&
              isWebUrl(server);
    cJSON_Delete(root);
    if (ok) {
        size_t length = strlen(server);
        while (length && server[length - 1] == '/')
            server[--length] = '\0';
        int n = snprintf(address, sizeof(address), "%s%s", server, FILES_PATH);
        ok = n > 0 && (size_t)n < sizeof(address) && appendEncoded(address, sizeof(address), out->user) &&
             davNormalizeAddress(address, out->address, sizeof(out->address)) && davSetPassword(out, password);
    }
    memset(password, 0, sizeof(password));
    if (!ok)
        memset(out, 0, sizeof(*out));
    return ok;
}

bool ncPollBody(const NcFlow *flow, char *out, size_t size)
{
    if (size < sizeof("token="))
        return false;
    snprintf(out, size, "token=");
    return appendEncoded(out, size, flow->token);
}
