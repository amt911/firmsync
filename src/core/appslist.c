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

static bool apps_text_ends_nl(const char *t, size_t n)
{
    return n > 0 && t[n - 1] == '\n';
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
    if (found && to == len && run != (size_t)-1) {
        to = run; /* the last section: comments and blank lines after its keys are not its own, as before a next header */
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

/* ---- the "several files" picker ---------------------------------------------------------------------------------- */

static const char *const KIND_KEY[] = {"asset", "cia_asset", "zip_asset"};
static const char *const KIND_EXT[] = {".3dsx", ".cia", ".zip"};
static const char *const KIND_FORMAT[] = {"3dsx", "cia", "zip"};

static bool mark_ok(const fs_pick_mark *m)
{
    return (unsigned)m->kind <= FS_CHOICE_ZIP && fs_github_asset_pattern_valid(m->name) && strchr(m->name, '*') == NULL &&
           (fs_path_has_suffix(m->name, KIND_EXT[m->kind]) || (m->kind == FS_CHOICE_ZIP && fs_path_has_suffix(m->name, ".7z")));
}

/* `<key> = <value>` of one line: where the value is (spaces and an inline comment left out). */
static bool key_value(const fs_ini_line *l, const char *want, size_t *vstart, size_t *vlen)
{
    const char *s = l->s;
    size_t n = l->n;
    fs_ini_trim(&s, &n);
    const char *eq = memchr(s, '=', n);
    if (eq == NULL || s[0] == ';' || s[0] == '#') {
        return false;
    }
    const char *key = s;
    size_t kn = (size_t)(eq - s);
    fs_ini_trim(&key, &kn);
    if (strlen(want) != kn || memcmp(key, want, kn) != 0) {
        return false;
    }
    const char *v = eq + 1;
    size_t vn = n - (size_t)(v - s);
    for (size_t i = 0; i < vn; i++) {
        if ((v[i] == ';' || v[i] == '#') && (i == 0 || v[i - 1] == ' ' || v[i - 1] == '\t')) {
            vn = i;
            break;
        }
    }
    fs_ini_trim(&v, &vn);
    *vstart = l->start + l->bom + (size_t)(v - l->s);
    *vlen = vn;
    return true;
}

typedef struct {
    size_t pos, del;
    char text[FS_ASSET_NAME_MAX + 32];
} pick_edit;

bool fs_appslist_apply_picks(const fs_config_t *cfg, const char *apps_text, size_t len, const char *section, const fs_pick_mark *marks,
                             size_t n, fs_lang lang, char *out, size_t cap, size_t *outlen, fs_config_error_t *err)
{
    if (apps_text == NULL) {
        len = 0;
    }
    if (n == 0) {
        return fail_msg(err, FS_TR(lang, "No file was marked.", "No se marcó ningún archivo."));
    }
    if (n > FS_APPSLIST_PICK_MAX) {
        return fail_msg(err, FS_TR(lang, "Too many files were marked at once.", "Se marcaron demasiados archivos a la vez."));
    }
    for (size_t i = 0; i < n; i++) {
        if (!mark_ok(&marks[i])) {
            return fail_msg(err, FS_TR(lang, "A marked file name is not a plain file name of its kind.", "El nombre de un archivo marcado no es un nombre normal de su tipo."));
        }
        for (size_t j = 0; j < i; j++) {
            if (strcmp(marks[i].name, marks[j].name) == 0) {
                return fail_msg(err, FS_TR(lang, "The same file was marked twice.", "Se marcó dos veces el mismo archivo."));
            }
        }
    }
    const fs_app_entry_t *app = NULL;
    for (size_t i = 0; i < cfg->napps; i++) {
        if (same_name(section, strlen(section), cfg->apps[i].name)) {
            app = &cfg->apps[i];
        }
    }
    /* the section's lines: its header, the last line that has a key, the end */
    size_t pos = 0, last_key_end = 0;
    bool found = false;
    fs_ini_line l;
    size_t vstart[3] = {0}, vlen[3] = {0};
    bool has_key[3] = {false, false, false};
    while (fs_ini_next_line(apps_text, len, &pos, &l)) {
        const char *nm;
        size_t nn;
        if (fs_ini_header(&l, &nm, &nn)) {
            if (found) {
                break;
            }
            if (same_name(nm, nn, section)) {
                found = true;
                last_key_end = l.end;
            }
        } else if (found && !fs_ini_blank_or_comment(&l)) {
            last_key_end = l.end;
            for (int k = 0; k < 3; k++) {
                if (key_value(&l, KIND_KEY[k], &vstart[k], &vlen[k])) {
                    has_key[k] = true;
                }
            }
        }
    }
    if (!found || app == NULL) {
        err->line = 0;
        snprintf(err->message, sizeof(err->message), FS_TR(lang, "apps.ini has no section [%s].", "apps.ini no tiene la sección [%s]."), section);
        return false;
    }
    const char *eol = fs_ini_eol(apps_text, len);
    size_t eoln = strlen(eol);

    /* the first mark of each kind pins the section */
    int first[3] = { -1, -1, -1};
    for (size_t i = 0; i < n; i++) {
        if (first[marks[i].kind] < 0) {
            first[marks[i].kind] = (int)i;
        }
    }
    pick_edit edits[4];
    size_t ne = 0;
    char added[3 * (FS_ASSET_NAME_MAX + 32)] = "";
    for (int k = 0; k < 3; k++) {
        if (first[k] < 0) {
            continue;
        }
        const char *name = marks[first[k]].name;
        if (has_key[k]) {
            pick_edit *e = &edits[ne++];
            e->pos = vstart[k];
            e->del = vlen[k];
            snprintf(e->text, sizeof(e->text), "%s", name);
        } else {
            size_t a = strlen(added);
            snprintf(added + a, sizeof(added) - a, "%s = %s%s", KIND_KEY[k], name, eol);
        }
    }
    if (added[0] != '\0') {
        pick_edit *e = &edits[ne++];
        e->pos = last_key_end;
        e->del = 0;
        bool needs_eol = last_key_end > 0 && apps_text[last_key_end - 1] != '\n';
        snprintf(e->text, sizeof(e->text), "%s", needs_eol ? eol : "");
    }
    /* apply the edits in position order into a work buffer, then append the new sections */
    size_t need = len + n * FS_APPSLIST_PICK_ROOM + sizeof(added) + 8 * sizeof(pick_edit);
    if (need + 1 > cap) {
        return too_small(lang, err);
    }
    for (size_t i = 0; i < ne; i++) {
        for (size_t j = i + 1; j < ne; j++) {
            if (edits[j].pos < edits[i].pos) {
                pick_edit t = edits[i];
                edits[i] = edits[j];
                edits[j] = t;
            }
        }
    }
    size_t used = 0, from = 0;
    for (size_t i = 0; i < ne; i++) {
        memcpy(out + used, apps_text + from, edits[i].pos - from);
        used += edits[i].pos - from;
        size_t tl = strlen(edits[i].text);
        memcpy(out + used, edits[i].text, tl);
        used += tl;
        if (edits[i].pos == last_key_end && edits[i].del == 0) {
            size_t al = strlen(added);
            memcpy(out + used, added, al);
            used += al;
        }
        from = edits[i].pos + edits[i].del;
    }
    memcpy(out + used, apps_text + from, len - from);
    used += len - from;
    out[used] = '\0';

    /* the other marks: one new section for each name (a .3dsx and a .cia of one name together) */
    bool done[FS_APPSLIST_PICK_MAX] = {false};
    size_t nm = n;
    for (size_t i = 0; i < nm; i++) {
        if ((int)i == first[marks[i].kind]) {
            done[i] = true;
        }
    }
    for (size_t i = 0; i < nm; i++) {
        if (done[i]) {
            continue;
        }
        char stem[FS_ASSET_NAME_MAX];
        size_t sl = strlen(marks[i].name) - strlen(KIND_EXT[marks[i].kind]);
        memcpy(stem, marks[i].name, sl);
        stem[sl] = '\0';
        int member[3] = { -1, -1, -1};
        member[marks[i].kind] = (int)i;
        done[i] = true;
        for (size_t j = i + 1; j < nm; j++) {
            size_t jl = strlen(marks[j].name) - strlen(KIND_EXT[marks[j].kind]);
            bool both_ok = (marks[i].kind != FS_CHOICE_ZIP) == (marks[j].kind != FS_CHOICE_ZIP);
            if (!done[j] && both_ok && jl == sl && memcmp(marks[j].name, stem, sl) == 0 && member[marks[j].kind] < 0) {
                member[marks[j].kind] = (int)j;
                done[j] = true;
            }
        }
        char name[FS_APP_NAME_MAX];
        if (!fs_appslist_unique_name(stem, out, used, name)) {
            return fail_msg(err, FS_TR(lang, "Too many apps with that name in apps.ini.", "Demasiadas apps con ese nombre en apps.ini."));
        }
        const char *fmt = member[FS_CHOICE_3DSX] >= 0 && member[FS_CHOICE_CIA] >= 0 ? "both" : member[FS_CHOICE_3DSX] >= 0 ? KIND_FORMAT[0] : member[FS_CHOICE_CIA] >= 0 ? KIND_FORMAT[1] : KIND_FORMAT[2];
        char block[FS_APP_NAME_MAX + FS_REPO_MAX + 3 * FS_ASSET_NAME_MAX + 120];
        int bn = snprintf(block, sizeof(block), "[%s]%srepo = %s%sformat = %s%s", name, eol, app->repo, eol, fmt, eol);
        for (int k = 0; k < 3 && bn >= 0 && (size_t)bn < sizeof(block); k++) {
            if (member[k] >= 0) {
                bn += snprintf(block + bn, sizeof(block) - (size_t)bn, "%s = %s%s", KIND_KEY[k], marks[member[k]].name, eol);
            }
        }
        if (app->only_cia && member[FS_CHOICE_ZIP] >= 0 && bn >= 0 && (size_t)bn < sizeof(block)) {
            bn += snprintf(block + bn, sizeof(block) - (size_t)bn, "only_cia = true%s", eol);
        }
        if (bn < 0 || (size_t)bn >= sizeof(block)) {
            return too_small(lang, err);
        }
        size_t glue = used == 0 ? 0 : (apps_text_ends_nl(out, used) ? (fs_ini_ends_blank(out, used) ? 0 : eoln) : 2 * eoln);
        if (used + glue + (size_t)bn + 1 > cap) {
            return too_small(lang, err);
        }
        for (size_t k = 0; k < glue; k += eoln) {
            memcpy(out + used, eol, eoln);
            used += eoln;
        }
        memcpy(out + used, block, (size_t)bn);
        used += (size_t)bn;
        out[used] = '\0';
    }
    if (!loads(cfg, out, used, lang, err)) {
        return false;
    }
    *outlen = used;
    return true;
}
