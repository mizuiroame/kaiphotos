// HTTP(S) with libcurl: the update check (updatefetch.c), the network folder
// over WebDAV (davnet.c) and Nextcloud's sign-in (nclogin.c). On the console
// curl uses the system's TLS service and its certificates, always checked.
// One thread uses a client at a time.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NET_USER_AGENT "KaiPhotos/" KAIPHOTOS_VERSION " (+https://github.com/mizuiroame/kaiphotos)"
#define NET_ERROR_MAX 128

// Starts sockets and curl. False if the network can't be used. Each user
// starts it; it stops after the last one's netExit. Main thread only: nothing
// touches the network before this.
bool netInit(void);
void netExit(void);

typedef struct NetClient NetClient;

NetClient *netClientOpen(void);
void netClientClose(NetClient *c);

typedef struct {
    const char *url;
    const volatile bool *cancel;  // Stops the transfer when it becomes true; may be NULL.
    long timeout_s;               // For the whole transfer; 0: as long as data keeps coming.
    long stall_s;                 // Gives up with no data after this; 0: the usual.
    bool accept_json;
    bool plain_http;              // http:// may be used too (a folder on the home network); else https only.
    const char *authorization;    // The Authorization header, or NULL.
    const char *custom_method;    // "PROPFIND" and the like, instead of GET or POST.
    const char *depth;            // WebDAV's Depth header ("1"), or NULL.
    const char *range;            // "0-262143"; NULL for everything.
    const char *post_form;        // POSTs this, form-encoded ("" for an empty POST); NULL for a GET.
    long long *total_size;        // If not NULL, gets the whole file's size from a range's answer (-1 if none).
    const uint8_t *upload;        // PUTs these upload_size bytes (with custom_method NULL); NULL for none.
    size_t upload_size;
    bool only_new;                // "If-None-Match: *": the server refuses (412) to write over a file.
} NetRequest;

// What went wrong with a request, in the steps a connection takes.
typedef enum {
    NET_OK,           // An answer came (see the status for what it says).
    NET_NO_NAME,      // The address's name couldn't be looked up.
    NET_NO_CONNECT,   // Nothing took the connection at that address and port.
    NET_TIMEOUT,      // No answer in time.
    NET_SECURE,       // The https handshake failed.
    NET_CERTIFICATE,  // The server's certificate isn't trusted.
    NET_STATUS,       // It answered, with a status other than 2xx.
    NET_OTHER,
} NetProblem;

// Takes a piece of the answer. False stops the transfer, which then counts as fine.
typedef bool (*NetSink)(const void *data, size_t size, void *user);

// True for a 2xx answer. status is the HTTP status, 0 without an answer.
bool netFetch(NetClient *c, const NetRequest *request, NetSink sink, void *user, long *status, char *error,
              size_t error_size);

typedef struct {
    char *data;  // NUL-terminated; free with netResponseFree.
    size_t size;
    long status;
    NetProblem problem;
    char error[NET_ERROR_MAX];
} NetResponse;

// The whole answer, up to max_bytes (more fails).
bool netFetchText(NetClient *c, const NetRequest *request, size_t max_bytes, NetResponse *out);
void netResponseFree(NetResponse *r);
