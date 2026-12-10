#include "core/appslist.h"
#include "core/ini.h"
#include "core/source.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define UDB_BASE "https://db.universal-team.net/3ds/"

static bool name_char(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '.' || c == '_' ||
           c == '+' || c == '-';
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
    fs_ini_line l;
    while (fs_ini_next_line(text, len, &pos, &l)) {
        const char *nm;
        size_t nn;
        if (fs_ini_header(&l, &nm, &nn) && same_name(nm, nn, name)) {
            return true;
        }
    }
    return false;
}

bool fs_appslist_unique_name(const char *title, const char *apps_text, size_t len, char out[FS_APP_NAME_MAX])
{
    if (apps_text == NULL) {
        len = 0;
    }
    fs_appslist_base_name(title, 0, out);
    if (!has_section(apps_text, len, out)) {
        return true;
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
            return true;
        }
    }
    return false; /* every " 2" to " 999" is taken */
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

/* The slug must be one the address parser takes back unchanged as a Universal-DB name: a newline, a bracket, a "/",
 * ".." or "%2f" in it could write another section or another address into apps.ini. */
static bool slug_ok(const char *slug, fs_lang lang)
{
    char url[sizeof(UDB_BASE) + 80];
    fs_source_t src;
    if (slug == NULL || strlen(slug) > 64) {
        return false;
    }
    snprintf(url, sizeof(url), UDB_BASE "%s", slug);
    return fs_source_parse(url, lang, &src, NULL, 0) && src.kind == FS_SRC_UDB && strcmp(src.path, slug) == 0;
}

static bool fail_msg(fs_config_error_t *err, const char *msg)
{
    err->line = 0;
    snprintf(err->message, sizeof(err->message), "%s", msg);
    return false;
}

bool fs_appslist_add(const fs_config_t *cfg, const char *apps_text, size_t len, const fs_appslist_entry *e, fs_lang lang, char *out,
                     size_t cap, size_t *outlen, char name[FS_APP_NAME_MAX], fs_config_error_t *err)
{
    if (apps_text == NULL) {
        len = 0;
    }
    if (!slug_ok(e->slug, lang)) {
        return fail_msg(err, FS_TR(lang, "That is not a Universal-DB name.", "Ese no es un nombre de Universal-DB."));
    }
    if (!fs_appslist_unique_name(e->title, apps_text, len, name)) {
        return fail_msg(err, FS_TR(lang, "Too many apps with that name in apps.ini.", "Demasiadas apps con ese nombre en apps.ini."));
    }
    static const char HEADER[] =
        "; FirmSync apps: one [name] section per app. Apps added from the Universal-DB browser are appended here.\n"
        "; Copy this file to the SD of a new console and use \"Install everything missing\" on the Apps page.\n"
        "\n";
    const char *eol = fs_ini_eol(apps_text, len);
    size_t eoln = strlen(eol);
    char section[FS_APP_NAME_MAX + 64 + 200];
    int sn = snprintf(section, sizeof(section), "[%s]%srepo = " UDB_BASE "%s%s", name, eol, e->slug, eol);
    if (sn < 0 || (size_t)sn >= sizeof(section)) {
        return too_small(lang, err);
    }
    size_t used = 0;
    bool fresh = len == 0;
    bool ends_nl = !fresh && apps_text[len - 1] == '\n';
    size_t glue = 0; /* the line ending and blank line that go between the old text and the new section */
    if (!fresh) {
        glue = ends_nl ? (fs_ini_ends_blank(apps_text, len) ? 0 : eoln) : 2 * eoln;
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
        for (size_t k = 0; k < glue; k += eoln) {
            memcpy(out + used, eol, eoln);
            used += eoln;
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
    size_t pos = 0, from = 0, to = len, run = (size_t)-1;
    bool found = false;
    fs_ini_line l;
    while (fs_ini_next_line(apps_text, len, &pos, &l)) {
        const char *nm;
        size_t nn;
        if (fs_ini_header(&l, &nm, &nn)) {
            if (found) {
                to = run != (size_t)-1 ? run : l.start; /* comments and blank lines right above the next header are its own */
                break;
            }
            if (same_name(nm, nn, name)) {
                found = true;
                from = l.start + l.bom; /* a BOM on this line stays */
            }
        } else if (found) {
            if (!fs_ini_blank_or_comment(&l)) {
                run = (size_t)-1;
            } else if (run == (size_t)-1) {
                run = l.start;
            }
        }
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
