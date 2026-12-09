/* A release .zip in memory, read with libarchive. Lists entries for fs_release_plan_build and
 * extracts the kept ones; never writes anything itself. */
#ifndef FIRMSYNC_ZIP_READER_H
#define FIRMSYNC_ZIP_READER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/i18n.h"

#include "core/release_plan.h"

typedef struct {
    fs_archive_entry *entries; /* names malloc'd */
    size_t n;
} fs_zip_listing;

/* Lists every entry (refuses more than FS_ARCHIVE_MAX_ENTRIES). */
bool fs_zip_list(const uint8_t *zip, size_t zip_len, fs_zip_listing *out, fs_lang lang, char *err, size_t errlen);
void fs_zip_free_listing(fs_zip_listing *l);

/* Extracts entry `index` into a malloc'd buffer; the size must equal the listed one. */
bool fs_zip_extract(const uint8_t *zip, size_t zip_len, size_t index, uint32_t expected_size, uint8_t **data,
                    fs_lang lang, char *err, size_t errlen);

#endif
