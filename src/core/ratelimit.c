#include "core/ratelimit.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

bool fs_http_header(const char *headers, const char *name, char *out, size_t n)
{
    size_t nlen = strlen(name);
    const char *line = headers;
    while (line != NULL && *line != '\0') {
        const char *end = strchr(line, '\n');
        size_t len = end ? (size_t)(end - line) : strlen(line);
        if (len > nlen && line[nlen] == ':') {
            size_t i = 0;
            while (i < nlen && lower(line[i]) == lower(name[i])) {
                i++;
            }
            if (i == nlen) {
                const char *v = line + nlen + 1;
                const char *ve = line + len;
                while (v < ve && (*v == ' ' || *v == '\t')) {
                    v++;
                }
                while (ve > v && (ve[-1] == '\r' || ve[-1] == ' ' || ve[-1] == '\t')) {
                    ve--;
                }
                size_t vlen = (size_t)(ve - v);
                if (vlen >= n) {
                    return false;
                }
                memcpy(out, v, vlen);
                out[vlen] = '\0';
                return true;
            }
        }
        line = end ? end + 1 : NULL;
    }
    return false;
}

static int digits(const char *s, int count)
{
    int v = 0;
    for (int i = 0; i < count; i++) {
        if (s[i] < '0' || s[i] > '9') {
            return -1;
        }
        v = v * 10 + (s[i] - '0');
    }
    return v;
}

static bool leap(int y)
{
    return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}

/* Days since 1970-01-01 of a civil date (H. Hinnant's algorithm). */
static int64_t days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    int64_t era = (y >= 0 ? y : y - 399) / 400;
    int64_t yoe = y - era * 400;
    int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

bool fs_http_parse_date(const char *s, int64_t *epoch)
{
    /* "Www, DD Mon YYYY HH:MM:SS GMT" */
    static const char *const MONTHS[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                           "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    static const int MDAYS[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (s == NULL || strlen(s) != 29 || s[3] != ',' || s[4] != ' ' || s[7] != ' ' || s[11] != ' ' ||
        s[16] != ' ' || s[19] != ':' || s[22] != ':' || s[25] != ' ' || strcmp(s + 26, "GMT") != 0) {
        return false;
    }
    int day = digits(s + 5, 2), year = digits(s + 12, 4);
    int hh = digits(s + 17, 2), mm = digits(s + 20, 2), ss = digits(s + 23, 2);
    int month = -1;
    for (int i = 0; i < 12; i++) {
        if (memcmp(s + 8, MONTHS[i], 3) == 0) {
            month = i + 1;
        }
    }
    if (month < 0 || year < 1970 || hh < 0 || hh > 23 || mm < 0 || mm > 59 || ss < 0 || ss > 60 || day < 1) {
        return false;
    }
    int mdays = MDAYS[month - 1] + (month == 2 && leap(year));
    if (day > mdays) {
        return false;
    }
    *epoch = days_from_civil(year, month, day) * 86400 + hh * 3600 + mm * 60 + ss;
    return true;
}

int64_t fs_rate_limit_wait(int64_t reset_epoch, int64_t server_epoch)
{
    return reset_epoch > server_epoch ? reset_epoch - server_epoch : 0;
}

void fs_rate_limit_message(int64_t wait_s, int local_hour, int local_min, fs_lang lang, char *buf, size_t n)
{
    fs_rate_limit_message_for("GitHub", wait_s, local_hour, local_min, lang, buf, n);
}

void fs_rate_limit_message_for(const char *site, int64_t wait_s, int local_hour, int local_min, fs_lang lang, char *buf,
                               size_t n)
{
    char head[120];
    snprintf(head, sizeof(head), FS_TR(lang, "%s request limit reached. Try again in", "Límite de consultas a %s alcanzado. Vuelve a intentarlo en"), site);
    if (wait_s < 60) {
        snprintf(buf, n, "%s %s", head, FS_TR(lang, "less than a minute.", "menos de un minuto."));
        return;
    }
    long minutes = (long)((wait_s + 59) / 60);
    if (local_hour < 0 || local_min < 0) {
        snprintf(buf, n, "%s %ld min.", head, minutes);
        return;
    }
    long at = ((long)local_hour * 60 + local_min + minutes) % (24 * 60);
    snprintf(buf, n, "%s %ld min (%s %02ld:%02ld).", head, minutes, FS_TR(lang, "around", "hacia las"), at / 60,
             at % 60);
}

bool fs_rate_limit_hit(long status, const char *remaining, bool has_retry_after)
{
    if (status == 429) {
        return true;
    }
    if (status != 403) {
        return false;
    }
    return has_retry_after || (remaining != NULL && strcmp(remaining, "0") == 0);
}

static bool number(const char *s, long *out)
{
    char *end = NULL;
    if (s == NULL || *s < '0' || *s > '9') {
        return false;
    }
    long v = strtol(s, &end, 10);
    if (end == s || *end != '\0' || v < 0) {
        return false;
    }
    *out = v;
    return true;
}

static bool param(const char *item, size_t len, const char *key, long *out)
{
    char pat[8], num[24];
    snprintf(pat, sizeof(pat), ";%s=", key);
    const char *p = strstr(item, pat);
    if (p == NULL || (size_t)(p - item) >= len) {
        return false;
    }
    p += strlen(pat);
    size_t n = strcspn(p, ";,");
    if (n == 0 || n >= sizeof(num)) {
        return false;
    }
    memcpy(num, p, n);
    num[n] = '\0';
    return number(num, out);
}

/* Is the quoted name that starts item in `policy` (the ratelimit-policy header)? */
static bool name_in(const char *item, const char *policy)
{
    if (policy == NULL || item[0] != '"') {
        return false;
    }
    const char *end = strchr(item + 1, '"');
    if (end == NULL) {
        return false;
    }
    char quoted[64];
    size_t n = (size_t)(end - item) + 1;
    if (n >= sizeof(quoted)) {
        return false;
    }
    memcpy(quoted, item, n);
    quoted[n] = '\0';
    return strstr(policy, quoted) != NULL;
}

/* `ratelimit: "baseline";r=1999;t=600` (several policies may be listed, comma-separated) -> r and t (t
 * optional) of the policy whose name `ratelimit-policy` also lists; else of the one with the fewest left. */
static bool read_ietf(const char *value, const char *policy, fs_rate_info *out)
{
    bool found = false, found_named = false;
    long best_r = 0, best_t = -1;
    const char *item = value;
    while (item != NULL && *item != '\0') {
        while (*item == ' ') {
            item++;
        }
        const char *next = strchr(item, ',');
        size_t len = next ? (size_t)(next - item) : strlen(item);
        long r, t;
        if (param(item, len, "r", &r)) {
            if (!param(item, len, "t", &t)) {
                t = -1;
            }
            bool named = name_in(item, policy);
            bool better = !found || (named && !found_named) || (named == found_named && r < best_r);
            if (better) {
                best_r = r;
                best_t = t;
                found_named = named;
            }
            found = true;
        }
        item = next ? next + 1 : NULL;
    }
    if (found) {
        out->remaining = best_r;
        out->wait_s = best_t;
    }
    return found;
}

bool fs_rate_limit_read(const char *headers, fs_source_kind kind, fs_rate_info *out)
{
    char left[24], reset[24], date[48], retry[16], ietf[256], policy[128];
    long remaining = 0;
    out->remaining = -1; /* unknown */
    out->wait_s = -1;
    out->retry_after = false;
    if (headers == NULL || kind == FS_SRC_UDB) {
        return false;
    }
    out->retry_after = fs_http_header(headers, "retry-after", retry, sizeof(retry));
    long secs = 0;
    bool retry_secs = out->retry_after && number(retry, &secs); /* seconds; an HTTP date is not read */
    bool ok = false;
    if (kind == FS_SRC_CODEBERG) {
        ok = fs_http_header(headers, "ratelimit", ietf, sizeof(ietf)) &&
             read_ietf(ietf, fs_http_header(headers, "ratelimit-policy", policy, sizeof(policy)) ? policy : NULL, out);
    } else {
        bool github = kind == FS_SRC_GITHUB;
        if (fs_http_header(headers, github ? "x-ratelimit-remaining" : "ratelimit-remaining", left, sizeof(left)) &&
            number(left, &remaining)) {
            ok = true;
            out->remaining = remaining;
            int64_t server = 0;
            if (fs_http_header(headers, github ? "x-ratelimit-reset" : "ratelimit-reset", reset, sizeof(reset)) &&
                fs_http_header(headers, "date", date, sizeof(date)) && fs_http_parse_date(date, &server)) {
                out->wait_s = fs_rate_limit_wait(strtoll(reset, NULL, 10), server);
            }
        }
    }
    if (retry_secs) {
        out->wait_s = secs; /* the server's own word on when to come back */
        ok = true;
    }
    return ok;
}

bool fs_rate_info_limited(long status, const fs_rate_info *info)
{
    return fs_rate_limit_hit(status, info->remaining == 0 ? "0" : NULL,
                             info->retry_after);
}
