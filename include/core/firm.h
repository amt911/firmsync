/* FIRM image validation (3dbrew "FIRM"; rules from Luma3DS checkFirm and GodMode9 ValidateFirm,
 * see docs/RESEARCH.md § 4) and version strings embedded in Luma3DS / GodMode9 binaries. */
#ifndef FIRMSYNC_CORE_FIRM_H
#define FIRMSYNC_CORE_FIRM_H

#include <stdbool.h>

#include "core/i18n.h"
#include <stddef.h>
#include <stdint.h>

#include "core/version.h"

#define FS_FIRM_MIN_SIZE 0x200u
#define FS_FIRM_MAX_SIZE 0x400000u /* 4 MiB, the FIRM partition size */

typedef enum {
    FS_FIRM_OK = 0,
    FS_FIRM_ERR_SIZE,
    FS_FIRM_ERR_MAGIC,
    FS_FIRM_ERR_NO_SECTIONS,
    FS_FIRM_ERR_SECTION_OFFSET,
    FS_FIRM_ERR_SECTION_ALIGN,
    FS_FIRM_ERR_SECTION_BOUNDS,
    FS_FIRM_ERR_SECTION_ADDRESS,
    FS_FIRM_ERR_SECTION_HASH,
    FS_FIRM_ERR_ENTRYPOINT,
    FS_FIRM_ERR_BOOT9STRAP,
} fs_firm_result;

/* Checks `size` bytes at `data`. On a section error `*bad_section` is 0-3, else -1 (may be NULL). */
fs_firm_result fs_firm_validate(const uint8_t *data, size_t size, int *bad_section);

/* One-line message for the user, in `lang`. */
const char *fs_firm_result_message(fs_firm_result r, fs_lang lang);

/* Finds `prefix` (e.g. "Luma3DS v", "GodMode9 v") followed by a version (digits and dots) that
 * fs_version_parse accepts and then ' ', '-' or '\0'. First match wins. */
bool fs_find_version_after(const uint8_t *data, size_t size, const char *prefix, fs_version_t *out);

/* `prefix` occurs anywhere in the data, whatever follows it (a recogniser that does not need a version that parses). */
bool fs_find_marker(const uint8_t *data, size_t size, const char *prefix);

#endif
