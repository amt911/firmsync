#include "zip_reader.h"

#include <archive.h>
#include <archive_entry.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct archive *open_zip(const uint8_t *zip, size_t zip_len, fs_lang lang, char *err, size_t errlen)
{
    struct archive *a = archive_read_new();
    if (a == NULL) {
        snprintf(err, errlen, "%s", FS_TR(lang, "Out of memory to open the zip.", "Sin memoria para abrir el zip."));
        return NULL;
    }
    archive_read_support_format_zip(a);
    if (archive_read_open_memory(a, zip, zip_len) != ARCHIVE_OK) {
        snprintf(err, errlen, FS_TR(lang, "The zip cannot be opened (libarchive %d: %s).", "El zip no se puede abrir (libarchive %d: %s)."), archive_errno(a),
                 archive_error_string(a) ? archive_error_string(a) : "?");
        archive_read_free(a);
        return NULL;
    }
    return a;
}

void fs_zip_free_listing(fs_zip_listing *l)
{
    for (size_t i = 0; i < l->n; i++) {
        free((char *)l->entries[i].name);
    }
    free(l->entries);
    l->entries = NULL;
    l->n = 0;
}

bool fs_zip_list(const uint8_t *zip, size_t zip_len, fs_zip_listing *out, fs_lang lang, char *err, size_t errlen)
{
    out->entries = NULL;
    out->n = 0;
    struct archive *a = open_zip(zip, zip_len, lang, err, errlen);
    if (a == NULL) {
        return false;
    }
    out->entries = calloc(FS_ARCHIVE_MAX_ENTRIES + 1, sizeof(*out->entries));
    bool ok = out->entries != NULL;
    if (!ok) {
        snprintf(err, errlen, "%s", FS_TR(lang, "Out of memory to open the zip.", "Sin memoria para abrir el zip."));
    }
    struct archive_entry *e;
    int rc;
    while (ok && (rc = archive_read_next_header(a, &e)) == ARCHIVE_OK) {
        if (out->n > FS_ARCHIVE_MAX_ENTRIES) {
            snprintf(err, errlen, "%s", fs_plan_result_message(FS_PLAN_TOO_MANY, lang));
            ok = false;
            break;
        }
        const char *name = archive_entry_pathname(e);
        int64_t size = archive_entry_size(e);
        const char *src = name != NULL ? name : "";
        size_t nlen = strlen(src) + 1;
        char *copy = malloc(nlen);
        if (copy != NULL) {
            memcpy(copy, src, nlen);
        }
        if (copy == NULL || size < 0 || size > (int64_t)UINT32_MAX) {
            free(copy);
            snprintf(err, errlen, "%s", FS_TR(lang, "Invalid zip entry.", "Entrada del zip no válida."));
            ok = false;
            break;
        }
        out->entries[out->n++] = (fs_archive_entry){copy, (uint32_t)size, archive_entry_filetype(e) == AE_IFDIR};
        archive_read_data_skip(a);
    }
    if (ok && rc != ARCHIVE_EOF) {
        snprintf(err, errlen, FS_TR(lang, "The zip is damaged (libarchive %d: %s).", "El zip está dañado (libarchive %d: %s)."), archive_errno(a),
                 archive_error_string(a) ? archive_error_string(a) : "?");
        ok = false;
    }
    archive_read_free(a);
    if (!ok) {
        fs_zip_free_listing(out);
    }
    return ok;
}

bool fs_zip_extract(const uint8_t *zip, size_t zip_len, size_t index, uint32_t expected_size, uint8_t **data,
                    fs_lang lang, char *err, size_t errlen)
{
    *data = NULL;
    if (errlen > 0) {
        err[0] = '\0';
    }
    struct archive *a = open_zip(zip, zip_len, lang, err, errlen);
    if (a == NULL) {
        return false;
    }
    struct archive_entry *e;
    bool ok = false;
    for (size_t i = 0; archive_read_next_header(a, &e) == ARCHIVE_OK; i++) {
        if (i != index) {
            archive_read_data_skip(a);
            continue;
        }
        uint8_t *buf = malloc(expected_size > 0 ? expected_size : 1);
        if (buf == NULL) {
            snprintf(err, errlen, "%s", FS_TR(lang, "Out of memory to unpack.", "Sin memoria para descomprimir."));
            break;
        }
        size_t got = 0;
        la_ssize_t n;
        while (got <= expected_size &&
               (n = archive_read_data(a, buf + got, expected_size - got > 0 ? expected_size - got : 1)) > 0) {
            got += (size_t)n;
            if (got == expected_size) {
                uint8_t extra;
                if (archive_read_data(a, &extra, 1) != 0) { /* more data than the header said */
                    got = expected_size + 1;
                }
                break;
            }
        }
        if (got != expected_size) {
            snprintf(err, errlen, "%s",
                     FS_TR(lang, "The unpacked size does not match the zip's.", "El tamaño descomprimido no coincide con el del zip."));
            free(buf);
            break;
        }
        *data = buf;
        ok = true;
        break;
    }
    if (!ok && err[0] == '\0') {
        snprintf(err, errlen, FS_TR(lang, "Could not unpack entry %zu (libarchive %d: %s). The download may be corrupt: try again.", "No se pudo descomprimir la entrada %zu (libarchive %d: %s). La descarga puede estar dañada: inténtalo de nuevo."), index,
                 archive_errno(a), archive_error_string(a) ? archive_error_string(a) : "?");
    }
    archive_read_free(a);
    return ok;
}
