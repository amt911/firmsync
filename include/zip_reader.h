/* A release .zip (or .7z, told by its signature) in memory. A zip is read with libarchive, a 7z with core/sevenz. Lists entries for fs_release_plan_build and
 * extracts the kept ones; never writes anything itself. */
#ifndef FIRMSYNC_ZIP_READER_H
#define FIRMSYNC_ZIP_READER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/i18n.h"

#include "core/release_plan.h"
#include "core/zipapp.h"

typedef struct {
    fs_archive_entry *entries; /* names malloc'd */
    size_t n;
} fs_zip_listing;

/* Lists every entry (refuses more than FS_ARCHIVE_MAX_ENTRIES). */
bool fs_zip_list(const uint8_t *zip, size_t zip_len, fs_zip_listing *out, fs_lang lang, char *err, size_t errlen);
void fs_zip_free_listing(fs_zip_listing *l);

/* A read position in the zip: entries are read in order, one at a time, in blocks, so a CIA never has to be in memory whole
 * and a pass over all entries opens the archive once. Asking for an earlier entry than the one last read reopens it. */
typedef struct fs_zip_cursor fs_zip_cursor;
fs_zip_cursor *fs_zip_cursor_open(const uint8_t *zip, size_t zip_len);
void fs_zip_cursor_close(fs_zip_cursor *c);

/* Gets one block of entry data; false stops the read (and fails it). */
typedef bool (*fs_zip_sink)(void *ctx, const uint8_t *data, size_t n);

/* Reads entry `index` through `sink`. The size in the header is a claim: no more than min(expected_size, cap) bytes are
 * accepted (fs_byte_budget) and exactly expected_size must come out, else it fails with `err`; a sink that returns false
 * fails it too (err says so unless the sink wrote its own). */
bool fs_zip_cursor_stream(fs_zip_cursor *c, size_t index, uint32_t expected_size, uint64_t cap, fs_zip_sink sink, void *ctx,
                          fs_lang lang, char *err, size_t errlen);

/* Extracts entry `index` into a malloc'd buffer; the size must equal the listed one. */
bool fs_zip_extract(const uint8_t *zip, size_t zip_len, size_t index, uint32_t expected_size, uint8_t **data,
                    fs_lang lang, char *err, size_t errlen);

#endif
