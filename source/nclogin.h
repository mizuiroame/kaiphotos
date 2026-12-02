// Signing in to Nextcloud with its Login Flow v2: KaiPhotos asks the server
// for a sign-in page, the person opens it on a phone (a QR code) and allows
// KaiPhotos there; the server then hands an app password, which is all
// KaiPhotos keeps (never the account's own password). The folder is then
// read over WebDAV (dav.h) at the user's files.
// https://docs.nextcloud.com/server/latest/developer_manual/client_apis/LoginFlow/
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "dav.h"

#define NC_URL_MAX 1024
#define NC_TOKEN_MAX 256

typedef struct {
    char login[NC_URL_MAX];     // The page to open on the phone.
    char endpoint[NC_URL_MAX];  // Polled with the token.
    char token[NC_TOKEN_MAX];
} NcFlow;

// --- Pure ---

// The flow's start address for what was typed ("cloud.example.com" ->
// "https://cloud.example.com/index.php/login/v2"; http:// is kept if typed).
// False if it isn't an address.
bool ncStartUrl(const char *typed, char *out, size_t size);
// The server's answer to the start. False if it isn't one, or its addresses aren't http(s).
bool ncParseStart(const char *json, NcFlow *out);
// The poll's answer once allowed: the account to use (address at the user's
// files, user, app password as dav.h keeps it). False if it isn't one.
bool ncParseDone(const char *json, DavAccount *out);
// The poll's body: "token=" and the token, form-encoded. False if it doesn't fit.
bool ncPollBody(const NcFlow *flow, char *out, size_t size);

// --- The server (davnet.c; blocking: call off the screen's thread) ---

typedef enum { NC_WAITING, NC_DONE, NC_FAILED } NcPoll;

// Starts a flow. False with why if the server didn't answer as Nextcloud does.
bool ncStart(const char *typed, NcFlow *out, char *why, size_t why_size);
// Asks once whether the person allowed it; with NC_DONE, out is the account.
NcPoll ncPoll(const NcFlow *flow, DavAccount *out, char *why, size_t why_size);
