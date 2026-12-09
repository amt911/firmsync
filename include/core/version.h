/* Release tags ("v13.5", "v13.3.2") and Luma3DS's packed running version. */
#ifndef FIRMSYNC_CORE_VERSION_H
#define FIRMSYNC_CORE_VERSION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint16_t major, minor, patch;
    uint8_t nparts; /* 2 or 3: how many parts the tag had (for display) */
} fs_version_t;

/* Optional leading 'v', then 2 or 3 dot-separated decimal parts (0-65535), nothing else.
 * Returns false for anything else ("unknown" version: the caller asks the user). */
bool fs_version_parse(const char *tag, fs_version_t *out);

/* -1, 0 or 1 comparing major, minor, patch ("13.5" == "13.5.0"). */
int fs_version_compare(const fs_version_t *a, const fs_version_t *b);

/* svcGetSystemInfo(&out, 0x10000, 0) under Luma3DS: (major<<24)|(minor<<16)|(build<<8). */
fs_version_t fs_version_from_luma(uint32_t packed);

/* "v13.5" or "v13.3.2", as many parts as `nparts`. */
void fs_version_format(const fs_version_t *v, char *buf, size_t n);

#endif
