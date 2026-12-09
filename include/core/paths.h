/* Path rules: SD paths, the CTRNAND whitelist (docs/RESEARCH.md § 2) and archive entries. */
#ifndef FIRMSYNC_CORE_PATHS_H
#define FIRMSYNC_CORE_PATHS_H

#include <stdbool.h>
#include <stddef.h>

#include "core/i18n.h"

#define FS_PATH_MAX 256 /* bytes including the NUL */

typedef enum {
    FS_PATH_OK = 0,
    FS_PATH_EMPTY,
    FS_PATH_TOO_LONG,
    FS_PATH_BAD_CHAR,            /* control byte, DEL, \\ " * < > ? |, ':' outside the "sdmc:" prefix,
                                  * or a name ending in '.' or ' ' (FAT would strip it) */
    FS_PATH_NOT_SD,              /* does not start with "sdmc:/" */
    FS_PATH_NOT_CTRNAND_ALLOWED, /* not /boot.firm and not under /rw/luma/ */
    FS_PATH_TRAVERSAL,           /* "..", ".", an empty component, or an absolute archive entry */
    FS_PATH_NOT_FILE,            /* ends with '/' (names a directory) */
} fs_path_result;

fs_path_result fs_path_check_sd(const char *path);
fs_path_result fs_path_check_ctrnand(const char *path);
/* Relative path of an archive entry or of a file inside gm9/. UTF-8 names are allowed. */
fs_path_result fs_path_check_relative(const char *rel);

/* Case-insensitive (ASCII) suffix test, e.g. fs_path_has_suffix(p, ".firm"). */
bool fs_path_has_suffix(const char *path, const char *suffix);

/* FAT names are case-insensitive: equal ignoring ASCII case. */
bool fs_path_same(const char *a, const char *b);
/* The first n bytes of both are equal, ignoring ASCII case (both are at least n long). */
bool fs_path_same_n(const char *a, const char *b, size_t n);
/* `path` is strictly inside `folder` (folder has no trailing '/'), ignoring ASCII case. */
bool fs_path_inside(const char *path, const char *folder);

const char *fs_path_result_message(fs_path_result r, fs_lang lang);

#endif
