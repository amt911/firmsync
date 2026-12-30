#include "core/zipapp.h"

#include <stdio.h>
#include <string.h>

static char lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

/* The entry name without the one trailing '/' a directory carries; false when it does not fit. */
static bool plain_name(const fs_archive_entry *e, char *out, size_t cap)
{
    size_t len = strlen(e->name);
    if (len >= cap) {
        return false;
    }
    memcpy(out, e->name, len + 1);
    if (e->is_dir && len > 0 && out[len - 1] == '/') {
        out[len - 1] = '\0';
    }
    return true;
}

static bool same_name(const char *a, const char *b)
{
    for (; *a != '\0' && *b != '\0'; a++, b++) {
        if (lower(*a) != lower(*b)) {
            return false;
        }
    }
    return *a == *b;
}

/* Is `path` inside the folder `dir` (case-insensitive)? */
static bool inside(const char *path, const char *dir)
{
    size_t n = strlen(dir);
    for (size_t i = 0; i < n; i++) {
        if (lower(path[i]) != lower(dir[i])) {
            return false;
        }
    }
    return path[n] == '/';
}

static bool is_cia_name(const char *name)
{
    size_t n = strlen(name);
    return n >= 4 && name[n - 4] == '.' && lower(name[n - 3]) == 'c' && lower(name[n - 2]) == 'i' && lower(name[n - 1]) == 'a';
}

static void note(fs_zipapp_list *out, const char *name)
{
    size_t n = strlen(out->detail);
    snprintf(out->detail + n, sizeof(out->detail) - n, "%s%s", n > 0 ? ", " : "", name);
}

static fs_zipapp_result refuse(fs_zipapp_list *out, fs_zipapp_result r, const char *name)
{
    out->cia_index = out->payload = -1;
    out->nfiles = out->nleft_out = 0;
    out->detail[0] = '\0';
    if (name != NULL) {
        note(out, name);
    }
    return r;
}

fs_zipapp_result fs_zipapp_list_build(const fs_archive_entry *entries, size_t n, const char *payload, fs_zipapp_list *out)
{
    const bool want = payload != NULL && payload[0] != '\0';
    out->cia_index = out->payload = -1;
    out->nfiles = out->nleft_out = 0;
    out->detail[0] = '\0';
    if (n > FS_ARCHIVE_MAX_ENTRIES) {
        return refuse(out, FS_ZIPAPP_TOO_MANY, NULL);
    }
    /* every entry: a safe path (zip slip), and no name twice */
    /* (no table of names: each is made again from its entry, which the first loop has shown to fit) */
    char ni[FS_PATH_MAX], nj[FS_PATH_MAX];
    for (size_t i = 0; i < n; i++) {
        if (!plain_name(&entries[i], ni, sizeof(ni)) || fs_path_check_relative(ni) != FS_PATH_OK) {
            return refuse(out, FS_ZIPAPP_UNSAFE_ENTRY, entries[i].name);
        }
        for (size_t j = 0; j < i; j++) {
            plain_name(&entries[j], nj, sizeof(nj));
            if (same_name(nj, ni)) {
                return refuse(out, FS_ZIPAPP_DUPLICATE, entries[i].name);
            }
        }
    }
    /* a file may not also be a folder that another entry lives in */
    for (size_t i = 0; i < n; i++) {
        if (entries[i].is_dir) {
            continue;
        }
        plain_name(&entries[i], ni, sizeof(ni));
        for (size_t j = 0; j < n; j++) {
            plain_name(&entries[j], nj, sizeof(nj));
            if (i != j && inside(nj, ni)) {
                return refuse(out, FS_ZIPAPP_CLASH, entries[i].name);
            }
        }
    }
    /* the CIA, then the files */
    uint64_t total = 0;
    int cia = -1;
    char cias[sizeof(out->detail)] = "";
    for (size_t i = 0; i < n; i++) {
        plain_name(&entries[i], ni, sizeof(ni));
        if (entries[i].is_dir || !is_cia_name(ni)) {
            continue;
        }
        size_t l = strlen(cias);
        snprintf(cias + l, sizeof(cias) - l, "%s%s", l > 0 ? ", " : "", entries[i].name);
        if (cia >= 0) {
            fs_zipapp_result r = refuse(out, FS_ZIPAPP_MANY_CIAS, NULL);
            snprintf(out->detail, sizeof(out->detail), "%s", cias);
            for (size_t k = i + 1; k < n; k++) { /* name the rest too, as far as it fits */
                plain_name(&entries[k], nj, sizeof(nj));
                if (!entries[k].is_dir && is_cia_name(nj)) {
                    note(out, entries[k].name);
                }
            }
            return r;
        }
        cia = (int)i;
    }
    if (cia >= 0 && entries[cia].size > FS_ZIPAPP_MAX_CIA) {
        return refuse(out, FS_ZIPAPP_CIA_TOO_BIG, entries[cia].name);
    }
    size_t nfiles = 0;
    for (size_t i = 0; i < n; i++) {
        if (entries[i].is_dir || (int)i == cia) {
            continue;
        }
        plain_name(&entries[i], ni, sizeof(ni));
        const bool is_payload = want && same_name(ni, payload);
        if (want && !is_payload && strchr(ni, '/') == NULL) {
            out->nleft_out++;
            continue;
        }
        if (nfiles == FS_ZIPAPP_MAX_FILES) {
            return refuse(out, FS_ZIPAPP_TOO_MANY, entries[i].name);
        }
        total += entries[i].size;
        if (entries[i].size > FS_ZIPAPP_MAX_FILE_BYTES || total > FS_ZIPAPP_MAX_BYTES) {
            return refuse(out, FS_ZIPAPP_TOO_BIG, entries[i].name);
        }
        out->file_index[nfiles] = i;
        if (is_payload) {
            out->payload = (int)nfiles;
            snprintf(ni, sizeof(ni), "luma/payloads/%s", payload);
        }
        memcpy(out->rel[nfiles], ni, strlen(ni) + 1); /* fits: plain_name bounded it by FS_PATH_MAX == FS_EXTRAS_REL_MAX */
        nfiles++;
    }
    if (want && out->payload < 0) {
        return refuse(out, FS_ZIPAPP_NO_PAYLOAD, payload);
    }
    if (cia < 0 && nfiles == 0) {
        return refuse(out, FS_ZIPAPP_NOTHING, NULL);
    }
    out->cia_index = cia;
    out->nfiles = nfiles;
    return FS_ZIPAPP_OK;
}

fs_zipapp_result fs_zipapp_only_cia(fs_zipapp_list *list)
{
    list->nleft_out += list->nfiles;
    list->nfiles = 0;
    list->payload = -1;
    return list->cia_index >= 0 ? FS_ZIPAPP_OK : FS_ZIPAPP_NO_CIA;
}

const char *fs_zipapp_result_message(fs_zipapp_result r, fs_lang lang)
{
    switch (r) {
    case FS_ZIPAPP_OK:
        return FS_TR(lang, "The zip is fine.", "El zip está bien.");
    case FS_ZIPAPP_UNSAFE_ENTRY:
        return FS_TR(lang, "The zip has an entry whose path is not safe (zip slip); nothing was written.",
                     "El zip trae una entrada con una ruta no segura (zip slip); no se escribió nada.");
    case FS_ZIPAPP_NO_CIA:
        return FS_TR(lang, "The archive has no .cia, and only_cia leaves the rest out; nothing was written.",
                     "El archivo descargado no trae ningún .cia y only_cia deja fuera el resto; no se escribió nada.");
    case FS_ZIPAPP_DUPLICATE:
        return FS_TR(lang, "The zip has two entries with the same name; nothing was written.",
                     "El zip trae dos entradas con el mismo nombre; no se escribió nada.");
    case FS_ZIPAPP_CLASH:
        return FS_TR(lang, "The zip has a file that is also a folder of another entry; nothing was written.",
                     "El zip trae un archivo que además es carpeta de otra entrada; no se escribió nada.");
    case FS_ZIPAPP_MANY_CIAS:
        return FS_TR(lang, "The zip has more than one .cia and a zip installs only one .cia; none is chosen.",
                     "El zip trae más de un .cia y un zip instala un solo .cia; no se elige ninguno.");
    case FS_ZIPAPP_CIA_TOO_BIG:
        return FS_TR(lang, "The .cia inside the zip is over 16 MiB, more than FirmSync unpacks.",
                     "El .cia del zip pasa de 16 MiB, más de lo que FirmSync descomprime.");
    case FS_ZIPAPP_TOO_MANY:
        return FS_TR(lang, "The zip has too many files (at most 480 besides the .cia).",
                     "El zip trae demasiados archivos (480 como máximo además del .cia).");
    case FS_ZIPAPP_TOO_BIG:
        return FS_TR(lang, "The zip has a file over 8 MiB, or its files together are over 32 MiB.",
                     "El zip trae un archivo de más de 8 MiB, o sus archivos juntos pasan de 32 MiB.");
    case FS_ZIPAPP_NO_PAYLOAD:
        return FS_TR(lang, "The file named by payload in apps.ini is not at the top of the archive; nothing was written.",
                     "El archivo que nombra payload en apps.ini no está en la raíz del archivo descargado; no se escribió nada.");
    case FS_ZIPAPP_NOTHING:
        return FS_TR(lang, "The zip has nothing to install.", "El zip no trae nada que instalar.");
    }
    return "";
}

void fs_budget_init(fs_byte_budget *b, uint64_t expected, uint64_t cap)
{
    b->expected = expected;
    b->limit = expected < cap ? expected : cap;
    b->total = 0;
    b->over = false;
}

bool fs_budget_take(fs_byte_budget *b, size_t n)
{
    if ((uint64_t)n > b->limit - b->total) { /* b->total <= b->limit always, so this cannot wrap */
        b->over = true;
        return false;
    }
    b->total += n;
    return true;
}

bool fs_budget_complete(const fs_byte_budget *b)
{
    return !b->over && b->total == b->expected;
}

bool fs_zipapp_dest_taken(const fs_state_t *st, const char *app, const char *dest, const char **owner)
{
    if (st == NULL) {
        return false;
    }
    const fs_zip_file_record_t *r = fs_state_find_zip_file(st, dest);
    if (r == NULL || same_name(r->app, app)) {
        return false;
    }
    *owner = r->app;
    return true;
}
