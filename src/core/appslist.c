#include "core/appslist.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define UDB_BASE "https://db.universal-team.net/3ds/"

static bool name_char(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '.' || c == '_' ||
           c == '+' || c == '-';
}

static bool is_blank(char c)
{
    return c == ' ' || c == '\t';
}

void fs_appslist_base_name(const char *title, size_t suffix_room, char out[FS_APP_NAME_MAX])
{
    size_t max = FS_APP_NAME_MAX - 1;
    max = suffix_room < max ? max - suffix_room : 1;
    size_t n = 0;
    for (const char *p = title; *p != '\0' && n < max; p++) {
        if (!name_char(*p)) {
            continue;
        }
        if (n == 0 && (*p == ' ' || *p == '.')) {
            continue; /* no leading space or dot: a dot-file would be hidden */
        }
        out[n++] = *p;
    }
    while (n > 0 && (out[n - 1] == ' ' || out[n - 1] == '.')) {
        n--;
    }
    if (n == 0) {
        strcpy(out, "App");
        return;
    }
    out[n] = '\0';
}

/* One line of the file without its ending. */
typedef struct {
    const char *s;
    size_t n;
    size_t start, end; /* [start, end): the line with its ending */
} line_t;

static bool next_line(const char *text, size_t len, size_t *pos, line_t *l)
{
    if (*pos >= len) {
        return false;
    }
    l->start = *pos;
    l->s = text + *pos;
    const char *nl = memchr(l->s, '\n', len - *pos);
    l->n = nl ? (size_t)(nl - l->s) : len - *pos;
    *pos += l->n + (nl ? 1 : 0);
    l->end = *pos;
    if (l->n > 0 && l->s[l->n - 1] == '\r') {
        l->n--;
    }
    return true;
}

/* The section name of a header line, else false: the same reading as the parser (trimmed, not a comment). */
static bool header_name(const line_t *l, bool first, const char **name, size_t *nn)
{
    const char *s = l->s;
    size_t n = l->n;
    if (first && n >= 3 && memcmp(s, "\xEF\xBB\xBF", 3) == 0) {
        s += 3;
        n -= 3;
    }
    while (n > 0 && is_blank(*s)) {
        s++, n--;
    }
    while (n > 0 && is_blank(s[n - 1])) {
        n--;
    }
    if (n < 2 || s[0] != '[' || s[n - 1] != ']') {
        return false;
    }
    s++;
    n -= 2;
    while (n > 0 && is_blank(*s)) {
        s++, n--;
    }
    while (n > 0 && is_blank(s[n - 1])) {
        n--;
    }
    *name = s;
    *nn = n;
    return true;
}

static bool same_name(const char *a, size_t an, const char *b)
{
    if (strlen(b) != an) {
        return false;
    }
    for (size_t i = 0; i < an; i++) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') {
            x = (char)(x + 32);
        }
        if (y >= 'A' && y <= 'Z') {
            y = (char)(y + 32);
        }
        if (x != y) {
            return false;
        }
    }
    return true;
}

static bool has_section(const char *text, size_t len, const char *name)
{
    size_t pos = 0;
    line_t l;
    bool first = true;
    while (next_line(text, len, &pos, &l)) {
        const char *nm;
        size_t nn;
        if (header_name(&l, first, &nm, &nn) && same_name(nm, nn, name)) {
            return true;
        }
        first = false;
    }
    return false;
}

void fs_appslist_unique_name(const char *title, const char *apps_text, size_t len, char out[FS_APP_NAME_MAX])
{
    if (apps_text == NULL) {
        len = 0;
    }
    fs_appslist_base_name(title, 0, out);
    if (!has_section(apps_text, len, out)) {
        return;
    }
    for (unsigned k = 2; k < 1000; k++) {
        char suffix[8];
        int sn = snprintf(suffix, sizeof(suffix), " %u", k);
        char base[FS_APP_NAME_MAX];
        fs_appslist_base_name(title, (size_t)sn, base);
        size_t bl = strlen(base); /* base leaves room for the suffix */
        memcpy(out, base, bl);
        memcpy(out + bl, suffix, (size_t)sn + 1);
        if (!has_section(apps_text, len, out)) {
            return;
        }
    }
}

/* Parses `text` as apps.ini over a copy of cfg (parsing replaces the apps of the config it is given). */
static bool loads(const fs_config_t *cfg, const char *text, size_t len, fs_lang lang, fs_config_error_t *err)
{
    fs_config_t *scratch = malloc(sizeof(*scratch));
    if (scratch == NULL) {
        err->line = 0;
        snprintf(err->message, sizeof(err->message), "%s", FS_TR(lang, "Out of memory.", "Sin memoria."));
        return false;
    }
    memcpy(scratch, cfg, sizeof(*scratch));
    bool ok = fs_config_parse_apps(text, len, lang, scratch, err);
    free(scratch);
    return ok;
}

static bool too_small(fs_lang lang, fs_config_error_t *err)
{
    err->line = 0;
    snprintf(err->message, sizeof(err->message), "%s", FS_TR(lang, "apps.ini is too big to edit here.", "apps.ini es demasiado grande para editarlo aquí."));
    return false;
}

bool fs_appslist_add(const fs_config_t *cfg, const char *apps_text, size_t len, const fs_appslist_entry *e, fs_lang lang, char *out,
                     size_t cap, size_t *outlen, char name[FS_APP_NAME_MAX], fs_config_error_t *err)
{
    if (apps_text == NULL) {
        len = 0;
    }
    fs_appslist_unique_name(e->title, apps_text, len, name);
    static const char HEADER[] =
        "; FirmSync apps: one [name] section per app. Apps added from the Universal-DB browser are appended here.\n"
        "; Copy this file to the SD of a new console and use \"Install everything missing\" on the Apps page.\n"
        "\n";
    char section[FS_APP_NAME_MAX + 64 + 200];
    int sn = snprintf(section, sizeof(section), "[%s]\nrepo = " UDB_BASE "%s\n", name, e->slug);
    if (sn < 0 || (size_t)sn >= sizeof(section)) {
        return too_small(lang, err);
    }
    size_t used = 0;
    bool fresh = len == 0;
    size_t glue = 0; /* the newline and blank line that go between the old text and the new section */
    if (!fresh) {
        bool ends_nl = apps_text[len - 1] == '\n';
        bool blank = ends_nl && len >= 2 && apps_text[len - 2] == '\n';
        glue = (ends_nl ? 0u : 1u) + (blank ? 0u : 1u);
    }
    if (len + (fresh ? sizeof(HEADER) - 1 : glue) + (size_t)sn + 1 > cap) {
        return too_small(lang, err);
    }
    if (fresh) {
        memcpy(out, HEADER, sizeof(HEADER) - 1);
        used = sizeof(HEADER) - 1;
    } else {
        memcpy(out, apps_text, len);
        used = len;
        if (out[used - 1] != '\n') {
            out[used++] = '\n';
        }
        if (glue > 0 && !(used >= 2 && out[used - 2] == '\n')) {
            out[used++] = '\n'; /* a blank line before the new section */
        }
    }
    memcpy(out + used, section, (size_t)sn);
    used += (size_t)sn;
    out[used] = '\0';
    if (!loads(cfg, out, used, lang, err)) {
        return false;
    }
    *outlen = used;
    return true;
}

bool fs_appslist_remove(const fs_config_t *cfg, const char *apps_text, size_t len, const char *name, fs_lang lang, char *out,
                        size_t cap, size_t *outlen, fs_config_error_t *err)
{
    size_t pos = 0, from = 0, to = len;
    bool found = false, first = true;
    line_t l;
    while (next_line(apps_text, len, &pos, &l)) {
        const char *nm;
        size_t nn;
        if (header_name(&l, first, &nm, &nn)) {
            if (found) {
                to = l.start; /* the next section starts here */
                break;
            }
            if (same_name(nm, nn, name)) {
                found = true;
                from = l.start;
            }
        }
        first = false;
    }
    if (!found) {
        err->line = 0;
        snprintf(err->message, sizeof(err->message), FS_TR(lang, "apps.ini has no section [%s].", "apps.ini no tiene la sección [%s]."), name);
        return false;
    }
    if (len - (to - from) + 1 > cap) {
        return too_small(lang, err);
    }
    memcpy(out, apps_text, from);
    memcpy(out + from, apps_text + to, len - to);
    size_t used = from + (len - to);
    out[used] = '\0';
    if (!loads(cfg, out, used, lang, err)) {
        return false;
    }
    *outlen = used;
    return true;
}
