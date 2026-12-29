#include "zip_reader.h"

#include <archive.h>
#include <archive_entry.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/sevenz.h"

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

/* A .7z: every entry, with the same limits as a zip's. */
static bool list_7z(const uint8_t *data, size_t len, fs_zip_listing *out, fs_lang lang, char *err, size_t errlen)
{
    fs_7z *z;
    fs_7z_result r = fs_7z_open(data, len, &z);
    if (r != FS_7Z_OK) {
        snprintf(err, errlen, "%s", fs_7z_result_message(r, lang));
        return false;
    }
    const size_t n = fs_7z_count(z);
    bool ok = n <= FS_ARCHIVE_MAX_ENTRIES;
    if (!ok) {
        snprintf(err, errlen, "%s", fs_plan_result_message(FS_PLAN_TOO_MANY, lang));
    } else {
        out->entries = calloc(n + 1, sizeof(*out->entries));
        ok = out->entries != NULL;
        if (!ok) {
            snprintf(err, errlen, "%s", fs_7z_result_message(FS_7Z_MEMORY, lang));
        }
    }
    for (size_t i = 0; ok && i < n; i++) {
        char name[FS_PATH_MAX];
        uint64_t size;
        bool dir;
        r = fs_7z_entry(z, i, name, sizeof(name), &size, &dir);
        if (r == FS_7Z_OK && size > UINT32_MAX) {
            r = FS_7Z_TOO_BIG;
        }
        char *copy = r == FS_7Z_OK ? malloc(strlen(name) + 1) : NULL;
        if (copy == NULL) {
            snprintf(err, errlen, "%s", fs_7z_result_message(r == FS_7Z_OK ? FS_7Z_MEMORY : r, lang));
            ok = false;
            break;
        }
        memcpy(copy, name, strlen(name) + 1);
        out->entries[out->n++] = (fs_archive_entry){copy, (uint32_t)size, dir};
    }
    fs_7z_close(z);
    if (!ok) {
        fs_zip_free_listing(out);
    }
    return ok;
}

bool fs_zip_list(const uint8_t *zip, size_t zip_len, fs_zip_listing *out, fs_lang lang, char *err, size_t errlen)
{
    out->entries = NULL;
    out->n = 0;
    if (fs_7z_is(zip, zip_len)) {
        return list_7z(zip, zip_len, out, lang, err, errlen);
    }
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

#define CURSOR_BLOCK (32u * 1024u)

struct fs_zip_cursor {
    const uint8_t *zip;
    size_t len;
    struct archive *a; /* NULL = none yet, or dropped after a failed read */
    size_t next;       /* index of the next entry header to read */
    uint8_t *block;
    fs_7z *z; /* a .7z: opened on the first read; `a`, `next` and `block` are not used */
};

fs_zip_cursor *fs_zip_cursor_open(const uint8_t *zip, size_t zip_len)
{
    fs_zip_cursor *c = calloc(1, sizeof(*c));
    if (c == NULL) {
        return NULL;
    }
    c->block = malloc(CURSOR_BLOCK);
    if (c->block == NULL) {
        free(c);
        return NULL;
    }
    c->zip = zip;
    c->len = zip_len;
    return c;
}

void fs_zip_cursor_close(fs_zip_cursor *c)
{
    if (c == NULL) {
        return;
    }
    if (c->a != NULL) {
        archive_read_free(c->a);
    }
    fs_7z_close(c->z);
    free(c->block);
    free(c);
}

static const char *la_error(struct archive *a)
{
    return archive_error_string(a) != NULL ? archive_error_string(a) : "?";
}

/* One entry of a .7z: the decoder gives it whole and checked, `sink` still gets it in blocks. */
static bool stream_7z(fs_zip_cursor *c, size_t index, uint32_t expected_size, uint64_t cap, fs_zip_sink sink, void *ctx, fs_lang lang,
                      char *err, size_t errlen)
{
    const uint8_t *data = NULL;
    size_t len = 0;
    fs_7z_result r = c->z != NULL ? FS_7Z_OK : fs_7z_open(c->zip, c->len, &c->z);
    if (r == FS_7Z_OK) {
        r = index < fs_7z_count(c->z) ? fs_7z_read(c->z, index, &data, &len) : FS_7Z_DAMAGED;
    }
    if (r != FS_7Z_OK) {
        snprintf(err, errlen, "%s", fs_7z_result_message(r, lang));
        return false;
    }
    fs_byte_budget budget;
    fs_budget_init(&budget, expected_size, cap);
    if (!fs_budget_take(&budget, len) || !fs_budget_complete(&budget)) {
        snprintf(err, errlen, "%s", FS_TR(lang, "The unpacked size does not match the 7z's.", "El tamaño descomprimido no coincide con el del 7z."));
        return false;
    }
    for (size_t at = 0; at < len; at += CURSOR_BLOCK) {
        if (!sink(ctx, data + at, len - at < CURSOR_BLOCK ? len - at : CURSOR_BLOCK)) {
            if (err[0] == '\0') {
                snprintf(err, errlen, "%s", FS_TR(lang, "The unpacked data could not be used.", "Los datos descomprimidos no se pudieron usar."));
            }
            return false;
        }
    }
    return true;
}

bool fs_zip_cursor_stream(fs_zip_cursor *c, size_t index, uint32_t expected_size, uint64_t cap, fs_zip_sink sink, void *ctx,
                          fs_lang lang, char *err, size_t errlen)
{
    if (errlen > 0) {
        err[0] = '\0';
    }
    if (fs_7z_is(c->zip, c->len)) {
        return stream_7z(c, index, expected_size, cap, sink, ctx, lang, err, errlen);
    }
    if (c->a != NULL && index < c->next) { /* behind us: from the start again */
        archive_read_free(c->a);
        c->a = NULL;
    }
    if (c->a == NULL) {
        c->a = open_zip(c->zip, c->len, lang, err, errlen);
        c->next = 0;
        if (c->a == NULL) {
            return false;
        }
    }
    struct archive_entry *e;
    while (c->next < index) {
        if (archive_read_next_header(c->a, &e) != ARCHIVE_OK) {
            goto damaged;
        }
        archive_read_data_skip(c->a);
        c->next++;
    }
    if (archive_read_next_header(c->a, &e) != ARCHIVE_OK) {
        goto damaged;
    }
    c->next++;
    fs_byte_budget budget;
    fs_budget_init(&budget, expected_size, cap);
    la_ssize_t n;
    while ((n = archive_read_data(c->a, c->block, CURSOR_BLOCK)) > 0) {
        if (!fs_budget_take(&budget, (size_t)n)) { /* more than the header said (or than the cap lets): stop inflating */
            snprintf(err, errlen, "%s", FS_TR(lang, "The unpacked size does not match the zip's.", "El tamaño descomprimido no coincide con el del zip."));
            goto drop;
        }
        if (!sink(ctx, c->block, (size_t)n)) {
            if (err[0] == '\0') {
                snprintf(err, errlen, "%s", FS_TR(lang, "The unpacked data could not be used.", "Los datos descomprimidos no se pudieron usar."));
            }
            goto drop;
        }
    }
    if (n < 0) {
        goto damaged;
    }
    if (!fs_budget_complete(&budget)) {
        snprintf(err, errlen, "%s", FS_TR(lang, "The unpacked size does not match the zip's.", "El tamaño descomprimido no coincide con el del zip."));
        goto drop;
    }
    return true;
damaged:
    snprintf(err, errlen, FS_TR(lang, "Could not unpack entry %zu (libarchive %d: %s). The download may be corrupt: try again.", "No se pudo descomprimir la entrada %zu (libarchive %d: %s). La descarga puede estar dañada: inténtalo de nuevo."), index,
             archive_errno(c->a), la_error(c->a));
drop:
    archive_read_free(c->a); /* the position is lost: the next read starts again */
    c->a = NULL;
    return false;
}

typedef struct {
    uint8_t *buf;
    size_t got;
} mem_sink;

static bool mem_write(void *ctx, const uint8_t *data, size_t n)
{
    mem_sink *m = ctx;
    memcpy(m->buf + m->got, data, n); /* the budget has kept got + n within the size the buffer was made for */
    m->got += n;
    return true;
}

bool fs_zip_extract(const uint8_t *zip, size_t zip_len, size_t index, uint32_t expected_size, uint8_t **data,
                    fs_lang lang, char *err, size_t errlen)
{
    *data = NULL;
    fs_zip_cursor *c = fs_zip_cursor_open(zip, zip_len);
    mem_sink m = {malloc(expected_size > 0 ? expected_size : 1), 0};
    if (c == NULL || m.buf == NULL) {
        snprintf(err, errlen, "%s", FS_TR(lang, "Out of memory to unpack.", "Sin memoria para descomprimir."));
        free(m.buf);
        fs_zip_cursor_close(c);
        return false;
    }
    bool ok = fs_zip_cursor_stream(c, index, expected_size, expected_size, mem_write, &m, lang, err, errlen);
    fs_zip_cursor_close(c);
    if (!ok) {
        free(m.buf);
        return false;
    }
    *data = m.buf;
    return true;
}
