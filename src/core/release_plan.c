#include "core/release_plan.h"

#include <stdio.h>
#include <string.h>

static bool fail_detail(char *detail, size_t n, const char *what)
{
    if (detail != NULL && n > 0) {
        snprintf(detail, n, "%s", what);
    }
    return false;
}

static bool same_name(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a - 'A' + 'a') : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b - 'A' + 'a') : *b;
        if (ca != cb) {
            return false;
        }
    }
    return *a == *b;
}

/* The entry's path without the one trailing '/' a directory carries. */
static bool entry_path_ok(const fs_archive_entry *e)
{
    char path[FS_PATH_MAX];
    size_t len = strlen(e->name);
    if (len == 0 || len >= sizeof(path)) {
        return false;
    }
    memcpy(path, e->name, len + 1);
    if (e->is_dir && path[len - 1] == '/') {
        path[len - 1] = '\0';
    }
    return fs_path_check_relative(path) == FS_PATH_OK;
}

static fs_plan_result keep(fs_release_plan *out, size_t index, const char *name, fs_content_kind kind)
{
    if (out->n == FS_PLAN_MAX) {
        return FS_PLAN_TOO_MANY;
    }
    fs_plan_item *it = &out->items[out->n++];
    it->index = index;
    snprintf(it->path, sizeof(it->path), "%s", name);
    it->kind = kind;
    return FS_PLAN_OK;
}

static bool has_file(const fs_release_plan *p, const char *name)
{
    for (size_t i = 0; i < p->n; i++) {
        if (strcmp(p->items[i].path, name) == 0) {
            return true;
        }
    }
    return false;
}

fs_plan_result fs_release_plan_build(fs_component c, const fs_archive_entry *entries, size_t n,
                                     const fs_plan_options *opt, fs_release_plan *out, char *detail,
                                     size_t detail_len)
{
    out->n = 0;
    if (detail != NULL && detail_len > 0) {
        detail[0] = '\0';
    }
    if (n > FS_ARCHIVE_MAX_ENTRIES) {
        return FS_PLAN_TOO_MANY;
    }

    /* Every entry must be safe, unique and of sane size, kept or not. */
    uint64_t total = 0;
    for (size_t i = 0; i < n; i++) {
        const fs_archive_entry *e = &entries[i];
        if (!entry_path_ok(e)) {
            fail_detail(detail, detail_len, e->name);
            return FS_PLAN_UNSAFE_ENTRY;
        }
        for (size_t j = 0; j < i; j++) {
            if (same_name(entries[j].name, e->name)) {
                fail_detail(detail, detail_len, e->name);
                return FS_PLAN_DUPLICATE;
            }
        }
        if (!e->is_dir) {
            total += e->size;
            if (e->size > FS_ARCHIVE_MAX_FILE || total > FS_ARCHIVE_MAX_TOTAL) {
                fail_detail(detail, detail_len, e->name);
                return FS_PLAN_TOO_BIG;
            }
        }
    }

    /* Keep what this component needs; ignore the rest (dev builds, ntrboot, samples, docs). */
    bool gm9_files = false;
    for (size_t i = 0; i < n; i++) {
        const fs_archive_entry *e = &entries[i];
        if (e->is_dir) {
            continue;
        }
        fs_plan_result r = FS_PLAN_OK;
        if (c == FS_COMPONENT_LUMA) {
            if (strcmp(e->name, "boot.firm") == 0) {
                r = keep(out, i, e->name, FS_KIND_FIRM);
            } else if (opt->want_boot3dsx && strcmp(e->name, "boot.3dsx") == 0) {
                r = keep(out, i, e->name, FS_KIND_3DSX);
            } else if (opt->want_cacert && strcmp(e->name, "config/ssl/cacert.pem") == 0) {
                r = keep(out, i, e->name, FS_KIND_PEM);
            }
        } else {
            if (strcmp(e->name, "GodMode9.firm") == 0) {
                r = keep(out, i, e->name, FS_KIND_FIRM);
            } else if (strcmp(e->name, "GodMode9.firm.sha") == 0) {
                r = keep(out, i, e->name, FS_KIND_SHA);
            } else if (opt->want_gm9_folder && strncmp(e->name, "gm9/", 4) == 0) {
                r = keep(out, i, e->name, FS_KIND_FILE);
                gm9_files = true;
            }
        }
        if (r != FS_PLAN_OK) {
            return r;
        }
    }

    const char *required[3] = {NULL, NULL, NULL};
    if (c == FS_COMPONENT_LUMA) {
        required[0] = "boot.firm";
        required[1] = opt->want_boot3dsx ? "boot.3dsx" : NULL;
        required[2] = opt->want_cacert ? "config/ssl/cacert.pem" : NULL;
    } else {
        required[0] = "GodMode9.firm";
        required[1] = "GodMode9.firm.sha";
    }
    for (size_t i = 0; i < 3; i++) {
        if (required[i] != NULL && !has_file(out, required[i])) {
            fail_detail(detail, detail_len, required[i]);
            return FS_PLAN_MISSING;
        }
    }
    if (c == FS_COMPONENT_GM9 && opt->want_gm9_folder && !gm9_files) {
        fail_detail(detail, detail_len, "gm9/");
        return FS_PLAN_MISSING;
    }
    return FS_PLAN_OK;
}

const char *fs_plan_result_message(fs_plan_result r, fs_lang lang)
{
    switch (r) {
    case FS_PLAN_OK:
        return FS_TR(lang, "The downloaded archive is fine.",
                     "El archivo descargado es correcto.");
    case FS_PLAN_UNSAFE_ENTRY:
        return FS_TR(lang, "The downloaded archive contains a dangerous path: it is discarded entirely.",
                     "El archivo descargado contiene una ruta peligrosa: se descarta entero.");
    case FS_PLAN_DUPLICATE:
        return FS_TR(lang, "The downloaded archive contains two entries with the same name: it is discarded.",
                     "El archivo descargado contiene dos entradas con el mismo nombre: se descarta.");
    case FS_PLAN_TOO_MANY:
        return FS_TR(lang, "The downloaded archive has too many entries.",
                     "El archivo descargado tiene demasiadas entradas.");
    case FS_PLAN_TOO_BIG:
        return FS_TR(lang, "The downloaded archive is too big once unpacked.",
                     "El archivo descargado ocupa demasiado al descomprimirlo.");
    case FS_PLAN_MISSING:
        return FS_TR(lang, "The downloaded archive lacks a required file.",
                     "Al archivo descargado le falta un fichero necesario.");
    }
    return FS_TR(lang, "Unknown error while checking the downloaded archive.", "Error desconocido al revisar el archivo descargado.");
}
