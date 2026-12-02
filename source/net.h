// HTTP(S) with libcurl, for the update check only (updatefetch.c): the one
// thing KaiPhotos asks of the network. On the console curl uses the system's
// TLS service and its certificates. One thread uses a client at a time.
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
} NetRequest;

// Takes a piece of the answer. False stops the transfer, which then counts as fine.
typedef bool (*NetSink)(const void *data, size_t size, void *user);

// True for a 2xx answer. status is the HTTP status, 0 without an answer.
bool netFetch(NetClient *c, const NetRequest *request, NetSink sink, void *user, long *status, char *error,
              size_t error_size);

typedef struct {
    char *data;  // NUL-terminated; free with netResponseFree.
    size_t size;
    long status;
    char error[NET_ERROR_MAX];
} NetResponse;

// The whole answer, up to max_bytes (more fails).
bool netFetchText(NetClient *c, const NetRequest *request, size_t max_bytes, NetResponse *out);
void netResponseFree(NetResponse *r);
