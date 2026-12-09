/* GitHub's unauthenticated rate limit (60/h): read it from the response headers and explain it.
 * The wait is computed from the server's own Date header, so the console clock does not matter. */
#ifndef FIRMSYNC_CORE_RATELIMIT_H
#define FIRMSYNC_CORE_RATELIMIT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/i18n.h"

/* Value of header `name` (case-insensitive) in a raw header block ("Name: value\r\n" lines),
 * trimmed. False if absent or longer than n - 1. */
bool fs_http_header(const char *headers, const char *name, char *out, size_t n);

/* Does this HTTP answer mean "rate limited"? 429 always; 403 only with X-RateLimit-Remaining 0 or a
 * Retry-After header (`remaining` is the header value or NULL). Any other 403 is a plain refusal. */
bool fs_rate_limit_hit(long status, const char *remaining, bool has_retry_after);

/* IMF-fixdate, e.g. "Wed, 09 Dec 2026 10:43:46 GMT" -> seconds since 1970 (UTC). */
bool fs_http_parse_date(const char *s, int64_t *epoch);

/* Seconds until X-RateLimit-Reset, measured with the server's Date; never negative. */
int64_t fs_rate_limit_wait(int64_t reset_epoch, int64_t server_epoch);

/* Message for a 403/429 rate limit, in `lang`. local_hour/local_min = the console's clock now, or -1
 * to leave out the "hacia las HH:MM" part. */
void fs_rate_limit_message(int64_t wait_s, int local_hour, int local_min, fs_lang lang, char *buf, size_t n);

#endif
