#include "core/sevenz.h"

#include <stdlib.h>
#include <string.h>

#include "7z.h"
#include "7zCrc.h"

/* The archive as the stream the decoder reads: Look() gives a pointer into it, nothing is copied. */
typedef struct {
    ILookInStream vt; /* first: the decoder hands us this */
    const uint8_t *data;
    size_t len, pos;
} mem_stream;

struct fs_7z {
    mem_stream in;
    CSzArEx db;
    /* the last block decoded (SzArEx_Extract's cache) */
    UInt32 block;
    Byte *buf;
    size_t buf_len;
};

static SRes mem_look(ILookInStreamPtr p, const void **buf, size_t *size)
{
    const mem_stream *s = (const mem_stream *)(const void *)p;
    size_t left = s->len - s->pos;
    if (*size > left) {
        *size = left;
    }
    *buf = s->data + s->pos;
    return SZ_OK;
}

static SRes mem_skip(ILookInStreamPtr p, size_t n)
{
    mem_stream *s = (mem_stream *)(uintptr_t)(const void *)p;
    if (n > s->len - s->pos) {
        return SZ_ERROR_INPUT_EOF;
    }
    s->pos += n;
    return SZ_OK;
}

static SRes mem_read(ILookInStreamPtr p, void *buf, size_t *size)
{
    const void *src;
    mem_look(p, &src, size);
    memcpy(buf, src, *size);
    return mem_skip(p, *size);
}

static SRes mem_seek(ILookInStreamPtr p, Int64 *pos, ESzSeek origin)
{
    mem_stream *s = (mem_stream *)(uintptr_t)(const void *)p;
    Int64 base = origin == SZ_SEEK_SET ? 0 : origin == SZ_SEEK_CUR ? (Int64)s->pos : (Int64)s->len;
    /* base is within the archive: no sum below can wrap once *pos is within its size */
    if (*pos > (Int64)s->len || *pos < -(Int64)s->len || base + *pos < 0 || base + *pos > (Int64)s->len) {
        return SZ_ERROR_INPUT_EOF;
    }
    s->pos = (size_t)(base + *pos);
    *pos = (Int64)s->pos;
    return SZ_OK;
}

static void *capped_alloc(ISzAllocPtr p, size_t n)
{
    (void)p;
    return n == 0 || n > FS_7Z_MAX_ALLOC ? NULL : malloc(n);
}

static void plain_free(ISzAllocPtr p, void *a)
{
    (void)p;
    free(a);
}

static const ISzAlloc ALLOC = {capped_alloc, plain_free};

static fs_7z_result result_of(SRes r)
{
    switch (r) {
    case SZ_OK:
        return FS_7Z_OK;
    case SZ_ERROR_MEM:
        return FS_7Z_MEMORY;
    case SZ_ERROR_UNSUPPORTED:
        return FS_7Z_UNSUPPORTED;
    default:
        return FS_7Z_DAMAGED;
    }
}

bool fs_7z_is(const uint8_t *data, size_t len)
{
    static const uint8_t SIG[6] = {'7', 'z', 0xBC, 0xAF, 0x27, 0x1C};
    return len >= sizeof(SIG) && memcmp(data, SIG, sizeof(SIG)) == 0;
}

fs_7z_result fs_7z_open(const uint8_t *data, size_t len, fs_7z **out)
{
    *out = NULL;
    if (!fs_7z_is(data, len)) {
        return FS_7Z_DAMAGED;
    }
    fs_7z *z = calloc(1, sizeof(*z));
    if (z == NULL) {
        return FS_7Z_MEMORY;
    }
    CrcGenerateTable();
    z->in.vt.Look = mem_look;
    z->in.vt.Skip = mem_skip;
    z->in.vt.Read = mem_read;
    z->in.vt.Seek = mem_seek;
    z->in.data = data;
    z->in.len = len;
    SzArEx_Init(&z->db);
    fs_7z_result r = result_of(SzArEx_Open(&z->db, &z->in.vt, &ALLOC, &ALLOC));
    if (r != FS_7Z_OK) {
        fs_7z_close(z);
        return r;
    }
    *out = z;
    return FS_7Z_OK;
}

static void drop_block(fs_7z *z)
{
    free(z->buf);
    z->buf = NULL;
    z->buf_len = 0;
}

void fs_7z_close(fs_7z *z)
{
    if (z == NULL) {
        return;
    }
    drop_block(z);
    SzArEx_Free(&z->db, &ALLOC);
    free(z);
}

size_t fs_7z_count(const fs_7z *z)
{
    return z->db.NumFiles;
}

fs_7z_result fs_7z_entry(const fs_7z *z, size_t i, char *name, size_t cap, uint64_t *size, bool *is_dir)
{
    if (z->db.FileNameOffsets == NULL) {
        return FS_7Z_BAD_NAME;
    }
    const size_t from = z->db.FileNameOffsets[i], units = z->db.FileNameOffsets[i + 1] - from; /* with the final 0 */
    if (units > cap) {
        return FS_7Z_BAD_NAME;
    }
    const Byte *u = z->db.FileNames + 2 * from;
    for (size_t k = 0; k < units; k++) {
        if (u[2 * k + 1] != 0 || u[2 * k] >= 0x7F) {
            return FS_7Z_BAD_NAME;
        }
        name[k] = (char)u[2 * k];
    }
    *size = SzArEx_GetFileSize(&z->db, i);
    *is_dir = SzArEx_IsDir(&z->db, i);
    return FS_7Z_OK;
}

fs_7z_result fs_7z_read(fs_7z *z, size_t i, const uint8_t **data, size_t *len)
{
    static const uint8_t NOTHING[1] = {0};
    *data = NOTHING;
    *len = 0;
    const UInt32 block = z->db.FileToFolder[i];
    if (block == (UInt32)-1) {
        return FS_7Z_OK; /* an empty file (or a folder) */
    }
    if (SzAr_GetFolderUnpackSize(&z->db.db, block) > FS_7Z_MAX_BLOCK) {
        return FS_7Z_TOO_BIG;
    }
    if (!SzBitWithVals_Check(&z->db.CRCs, i)) {
        return FS_7Z_DAMAGED;
    }
    size_t offset = 0, n = 0;
    fs_7z_result r = result_of(SzArEx_Extract(&z->db, &z->in.vt, (UInt32)i, &z->block, &z->buf, &z->buf_len, &offset, &n, &ALLOC, &ALLOC));
    if (r != FS_7Z_OK) {
        drop_block(z); /* half decoded: never the cache of a later read */
        return r;
    }
    *data = z->buf + offset;
    *len = n;
    return FS_7Z_OK;
}

const char *fs_7z_result_message(fs_7z_result r, fs_lang lang)
{
    switch (r) {
    case FS_7Z_OK:
        return FS_TR(lang, "The 7z is fine.", "El 7z está bien.");
    case FS_7Z_DAMAGED:
        return FS_TR(lang, "The 7z is damaged (a checksum or its structure is wrong). Try again.",
                     "El 7z está dañado (falla una suma de comprobación o su estructura). Inténtalo de nuevo.");
    case FS_7Z_UNSUPPORTED:
        return FS_TR(lang, "The 7z is encrypted or uses a method FirmSync cannot unpack.", "El 7z está cifrado o usa un método que FirmSync no sabe descomprimir.");
    case FS_7Z_MEMORY:
        return FS_TR(lang, "Out of memory to unpack the 7z.", "Sin memoria para descomprimir el 7z.");
    case FS_7Z_TOO_BIG:
        return FS_TR(lang, "The 7z has a block over 16 MiB, more than FirmSync unpacks.", "El 7z trae un bloque de más de 16 MiB, más de lo que FirmSync descomprime.");
    case FS_7Z_BAD_NAME:
        return FS_TR(lang, "The 7z has a file name that is too long or not plain ASCII; nothing was written.",
                     "El 7z trae un nombre de archivo demasiado largo o que no es ASCII simple; no se escribió nada.");
    }
    return "";
}
