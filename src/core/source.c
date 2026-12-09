#include "core/source.h"

#include <stdio.h>
#include <string.h>

#include "core/github.h"

#define GITHUB_HOST "https://github.com/"
#define CODEBERG_HOST "https://codeberg.org/"
#define GITLAB_HOST "https://gitlab.com/"
#define UDB_PREFIX "https://db.universal-team.net/3ds/"

static bool starts_with(const char *s, const char *prefix)
{
    return strncmp(s, prefix, strlen(prefix)) == 0;
}

static char lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

static bool starts_with_nocase(const char *s, const char *prefix)
{
    for (; *prefix != '\0'; s++, prefix++) {
        if (*s == '\0' || lower(*s) != lower(*prefix)) {
            return false;
        }
    }
    return true;
}

/* One path part: 1-100 of A-Z a-z 0-9 . _ -, not "." or "..", not starting with '-' (GitLab's "-" separator). */
static bool segment_ok(const char *s, size_t n)
{
    if (n < 1 || n > 100 || s[0] == '-' || (n == 1 && s[0] == '.') || (n == 2 && s[0] == '.' && s[1] == '.')) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' ||
                  c == '-';
        if (!ok) {
            return false;
        }
    }
    return true;
}

/* "a/b/c" with `min`..`max` parts, each a segment_ok. */
static bool path_ok(const char *p, int min, int max)
{
    int parts = 0;
    for (;;) {
        const char *slash = strchr(p, '/');
        size_t n = slash != NULL ? (size_t)(slash - p) : strlen(p);
        if (!segment_ok(p, n)) {
            return false;
        }
        parts++;
        if (slash == NULL) {
            break;
        }
        p = slash + 1;
    }
    return parts >= min && parts <= max;
}

static bool fail(char *err, size_t errlen, fs_lang lang, const char *repo)
{
    if (err != NULL && errlen > 0) {
        snprintf(err, errlen,
                 FS_TR(lang,
                       "%.60s is not a supported address. Use owner/name or https://github.com/owner/name (GitHub), "
                       "https://codeberg.org/owner/name, https://gitlab.com/group/name or "
                       "https://db.universal-team.net/3ds/<name>",
                       "%.60s no es una dirección admitida. Usa propietario/nombre o https://github.com/propietario/nombre (GitHub), "
                       "https://codeberg.org/propietario/nombre, https://gitlab.com/grupo/nombre o "
                       "https://db.universal-team.net/3ds/<nombre>"),
                 repo != NULL ? repo : "");
    }
    return false;
}

static bool set(fs_source_t *out, fs_source_kind kind, const char *path)
{
    if (strlen(path) >= sizeof(out->path)) {
        return false;
    }
    out->kind = kind;
    strcpy(out->path, path);
    return true;
}

bool fs_source_parse(const char *repo, fs_lang lang, fs_source_t *out, char *err, size_t errlen)
{
    if (repo == NULL || repo[0] == '\0') {
        return fail(err, errlen, lang, repo);
    }
    memset(out, 0, sizeof(*out));
    if (starts_with(repo, GITHUB_HOST)) {
        const char *p = repo + strlen(GITHUB_HOST);
        if (fs_github_repo_valid(p) && set(out, FS_SRC_GITHUB, p)) {
            return true;
        }
    } else if (starts_with(repo, CODEBERG_HOST)) {
        const char *p = repo + strlen(CODEBERG_HOST);
        if (path_ok(p, 2, 2) && set(out, FS_SRC_CODEBERG, p)) {
            return true;
        }
    } else if (starts_with(repo, GITLAB_HOST)) {
        const char *p = repo + strlen(GITLAB_HOST);
        if (path_ok(p, 2, 10) && set(out, FS_SRC_GITLAB, p)) {
            return true;
        }
    } else if (starts_with(repo, UDB_PREFIX)) {
        const char *p = repo + strlen(UDB_PREFIX);
        if (strchr(p, '/') == NULL && path_ok(p, 1, 1) && strlen(p) <= 64 && set(out, FS_SRC_UDB, p)) {
            return true;
        }
    } else if (strstr(repo, "://") == NULL && fs_github_repo_valid(repo) && set(out, FS_SRC_GITHUB, repo)) {
        return true;
    }
    return fail(err, errlen, lang, repo);
}

void fs_source_canonical(const fs_source_t *s, char *buf, size_t n)
{
    switch (s->kind) {
    case FS_SRC_GITHUB:
        snprintf(buf, n, "%s", s->path);
        break;
    case FS_SRC_CODEBERG:
        snprintf(buf, n, CODEBERG_HOST "%s", s->path);
        break;
    case FS_SRC_GITLAB:
        snprintf(buf, n, GITLAB_HOST "%s", s->path);
        break;
    case FS_SRC_UDB:
        snprintf(buf, n, UDB_PREFIX "%s", s->path);
        break;
    }
}

const char *fs_source_label(fs_source_kind kind)
{
    switch (kind) {
    case FS_SRC_GITHUB:
        return "GitHub";
    case FS_SRC_CODEBERG:
        return "Codeberg";
    case FS_SRC_GITLAB:
        return "GitLab";
    case FS_SRC_UDB:
        return "Universal-DB";
    }
    return "?";
}

bool fs_source_api_url(const fs_source_t *s, char *buf, size_t n)
{
    int len = 0;
    switch (s->kind) {
    case FS_SRC_GITHUB:
        len = snprintf(buf, n, "https://api.github.com/repos/%s/releases?per_page=5", s->path);
        break;
    case FS_SRC_CODEBERG:
        len = snprintf(buf, n, "https://codeberg.org/api/v1/repos/%s/releases?limit=5", s->path);
        break;
    case FS_SRC_GITLAB: {
        char enc[FS_SOURCE_PATH_MAX * 3];
        size_t j = 0;
        for (const char *p = s->path; *p != '\0'; p++) {
            if (*p == '/') {
                memcpy(enc + j, "%2F", 3);
                j += 3;
            } else {
                enc[j++] = *p;
            }
        }
        enc[j] = '\0';
        len = snprintf(buf, n, "https://gitlab.com/api/v4/projects/%s/releases?per_page=5", enc);
        break;
    }
    case FS_SRC_UDB:
        len = snprintf(buf, n, "https://db.universal-team.net/data/full.json");
        break;
    }
    return len > 0 && (size_t)len < n;
}

static bool hex_is(const char *p, char hi, char lo)
{
    return p[0] != '\0' && p[1] != '\0' && lower(p[0]) == hi && lower(p[1]) == lo;
}

/* https://host[:port]/path[?query]: a host of dotted letters, digits and '-' that is not an IP address and
 * has a dot (no "localhost", no "nas"), an optional numeric port of 1-5 digits, no user name, nothing a
 * shell or URL parser could read twice: no spaces, control or non-ASCII bytes, no backslash or '#', no
 * percent-encoded '.', '/' or '\' anywhere, and no ".." path segment (the query is not a path). */
static bool any_https_ok(const char *url)
{
    if (!starts_with(url, "https://")) {
        return false;
    }
    const char *host = url + strlen("https://");
    size_t i = 0;
    bool dot = false, only_digits_dots = true;
    while (host[i] != '\0' && host[i] != '/' && host[i] != ':' && host[i] != '?') {
        char c = host[i];
        bool digit = c >= '0' && c <= '9';
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || digit || c == '.' || c == '-';
        if (!ok) {
            return false;
        }
        if (c == '.' && i > 0 && host[i - 1] == '.') {
            return false; /* an empty label */
        }
        dot = dot || c == '.';
        only_digits_dots = only_digits_dots && (digit || c == '.');
        i++;
    }
    if (i == 0 || !dot || only_digits_dots || host[0] == '.' || host[i - 1] == '.') {
        return false;
    }
    if (host[i] == ':') {
        size_t d = 0;
        for (i++; host[i] >= '0' && host[i] <= '9'; i++) {
            d++;
        }
        if (d == 0 || d > 5) {
            return false;
        }
    }
    if (host[i] != '\0' && host[i] != '/' && host[i] != '?') {
        return false;
    }
    for (const char *p = url; *p != '\0'; p++) {
        unsigned char c = (unsigned char)*p;
        if (c <= 0x20 || c >= 0x7f || c == '\\' || c == '#') {
            return false;
        }
        if (c == '%' && (hex_is(p + 1, '2', 'e') || hex_is(p + 1, '2', 'f') || hex_is(p + 1, '5', 'c'))) {
            return false;
        }
    }
    const char *seg = host + i;
    while (*seg == '/') {
        seg++;
        size_t n = strcspn(seg, "/?");
        if (n == 2 && seg[0] == '.' && seg[1] == '.') {
            return false;
        }
        seg += n;
    }
    return strlen(url) < FS_URL_MAX;
}

bool fs_source_download_url_ok(const fs_source_t *s, const char *url)
{
    if (url == NULL || !any_https_ok(url)) {
        return false;
    }
    switch (s->kind) {
    case FS_SRC_GITHUB:
        return starts_with(url, GITHUB_HOST);
    case FS_SRC_CODEBERG: {
        char prefix[FS_SOURCE_PATH_MAX + 64];
        snprintf(prefix, sizeof(prefix), CODEBERG_HOST "%s/releases/download/", s->path);
        return starts_with_nocase(url, prefix);
    }
    case FS_SRC_GITLAB:
        return starts_with(url, GITLAB_HOST);
    case FS_SRC_UDB:
        return true;
    }
    return false;
}
