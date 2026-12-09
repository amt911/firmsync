/* What is installed and running: Luma3DS's running version and the versions in the SD files. */
#ifndef FIRMSYNC_LUMA_H
#define FIRMSYNC_LUMA_H

#include <stdbool.h>

#include "core/version.h"

/* svcGetSystemInfo(0x10000, 0) under Luma3DS (docs/RESEARCH.md § 3). False: not running Luma. */
bool fs_luma_running_version(fs_version_t *out);

/* Reads `path` (up to 4 MiB) and finds "<prefix><version>" in it ("Luma3DS v", "GodMode9 v"). */
bool fs_file_version(const char *path, const char *prefix, fs_version_t *out);

#endif
