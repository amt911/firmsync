/* HTTPS on the 3DS: soc + libcurl (mbedTLS), TLS always verified against romfs:/cacert.pem. */
#ifndef FIRMSYNC_NET_H
#define FIRMSYNC_NET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/i18n.h"

typedef struct {
    long status;   /* HTTP status, 0 if the request never got one */
    uint8_t *body; /* malloc'd, NUL-terminated (len excludes it); free with fs_net_free */
    size_t len;
    char *headers; /* raw header block of the last response, malloc'd */
    bool cancelled; /* the request failed because its progress callback said so: not an error to report as one */
} fs_net_response;

/* The request runs on the worker (src/work.c); this is called on the main thread about once per frame, from the first moment
 * (name lookup and TLS included), and once more at the end with the final numbers. Returning false cancels: that sticks, and the
 * calls go on until curl has let go. The HOME button and sleep wait meanwhile (aptCheckHomePressRejected tells of a press). */
typedef bool (*fs_net_progress)(void *ctx, uint64_t done, uint64_t total);

/* Requests made since the last call, how many opened a connection, and the time those took to connect (name lookup, TCP and TLS). */
typedef struct {
    uint32_t requests, connections, connect_ms;
} fs_net_stats;
void fs_net_stats_take(fs_net_stats *out); /* returns the totals and zeroes them */

/* The user's GitHub token ("" or NULL for none), copied. It goes only with fs_net_get requests to https://api.github.com/
 * (fs_github_token_url_ok); a redirect to another host drops it. When GitHub answers 401 to it, it is not used again until the
 * next call of this, and that request is made once more without it. */
void fs_net_set_github_token(const char *token);
bool fs_net_github_token_refused(void); /* GitHub said 401 to it */

/* A body of 256 KiB or more leaves a "perf download" line in the log (core/perf.h). */
bool fs_net_init(fs_lang lang, char *err, size_t errlen);
void fs_net_exit(void);

/* The first request takes the Wi-Fi for this program alone (StreetPass and the background downloads wait), as other downloaders do;
 * this gives it back. For when nothing is running; leaving for the HOME Menu, sleep and fs_net_exit do it too. */
void fs_net_rest(void);

/* GET over https only (redirects too, at most 5). `accept` is the Accept header (NULL for none); `gzip`
 * asks for a compressed answer and unpacks it (when curl was built with zlib). The body, decoded, may
 * not exceed max_len; a Content-Length over it is refused before the transfer. On false, err says why
 * in `lang` (with the curl code). A non-2xx status is NOT a failure here: the caller reads resp->status
 * and resp->headers (rate limits). */
bool fs_net_get(const char *url, const char *accept, bool gzip, size_t max_len, fs_net_progress progress, void *ctx,
                fs_net_response *resp, fs_lang lang, char *err, size_t errlen);
void fs_net_free(fs_net_response *resp);

/* Receives a download piece by piece; return false to stop it (the transfer then fails). Called on the worker: it may touch only
 * what its own ctx holds. */
typedef bool (*fs_net_chunk)(void *ctx, const uint8_t *data, size_t n);

/* GET over https only, the body passed to `chunk` as it arrives (never more than a few KiB in memory here), at
 * most max_len bytes, an HTTP error status is a failure. `received` gets the bytes passed on. */
bool fs_net_download(const char *url, size_t max_len, fs_net_progress progress, void *ctx, fs_net_chunk chunk, void *chunk_ctx,
                     size_t *received, fs_lang lang, char *err, size_t errlen);

#endif
