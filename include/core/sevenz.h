/* A release .7z in memory, read with the LZMA SDK's decoder (lib/lzma-sdk). Not libarchive: up to 3.8.8 (devkitPro ships 3.7.4) it
 * applies the ARM filter of an LZMA entry twice and every such file fails its CRC (docs/FINDINGS.md); open_agb_firm's .firm is one. */
#ifndef FIRMSYNC_CORE_SEVENZ_H
#define FIRMSYNC_CORE_SEVENZ_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/i18n.h"

/* 7z decodes a whole block (one or more files) at once: this is the most one may take. */
#define FS_7Z_MAX_BLOCK (16u * 1024u * 1024u)
/* The most one allocation may ask for: a header is only a claim. (PPMd asks for its model size, at most this too.) */
#define FS_7Z_MAX_ALLOC (FS_7Z_MAX_BLOCK + 4096u)

typedef enum {
    FS_7Z_OK = 0,
    FS_7Z_DAMAGED,     /* not a 7z, cut, or a checksum does not match */
    FS_7Z_UNSUPPORTED, /* encrypted, or a method the decoder does not have */
    FS_7Z_MEMORY,      /* no memory, or it asks for more than FS_7Z_MAX_ALLOC */
    FS_7Z_TOO_BIG,     /* a block over FS_7Z_MAX_BLOCK */
    FS_7Z_BAD_NAME,    /* a name that is not plain ASCII, or too long: refused, never changed */
} fs_7z_result;

typedef struct fs_7z fs_7z;

/* Does it start with the 7z signature? */
bool fs_7z_is(const uint8_t *data, size_t len);

/* Reads the header (its checksums are verified). `data` must outlive the handle. *out is NULL on a failure. */
fs_7z_result fs_7z_open(const uint8_t *data, size_t len, fs_7z **out);
void fs_7z_close(fs_7z *z); /* NULL is fine */

size_t fs_7z_count(const fs_7z *z);
/* Entry i < count: its name as written in the archive (paths with '/'; cap bytes with the NUL), size and kind. */
fs_7z_result fs_7z_entry(const fs_7z *z, size_t i, char *name, size_t cap, uint64_t *size, bool *is_dir);

/* The bytes of entry i, whole and with their CRC verified (a file without one is refused). They live in the handle until the
 * next call. Entries of one block are decoded once when they are asked for in a row. */
fs_7z_result fs_7z_read(fs_7z *z, size_t i, const uint8_t **data, size_t *len);

const char *fs_7z_result_message(fs_7z_result r, fs_lang lang);

#endif
