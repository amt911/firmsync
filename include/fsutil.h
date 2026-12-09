/* Files on the console: reading, and THE safe-write function every write goes through
 * (spec § Reglas de escritura segura; AGENTS.md § Console safety). */
#ifndef FIRMSYNC_FSUTIL_H
#define FIRMSYNC_FSUTIL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/hash.h"
#include "core/i18n.h"
#include "core/release_plan.h" /* fs_content_kind */

#define FS_APP_DIR "sdmc:/3ds/firmsync"
#define FS_TMP_DIR "sdmc:/3ds/firmsync/tmp"

/* Whole file into a malloc'd buffer (free it). False if missing, unreadable or over max_len. */
bool fs_read_file(const char *path, size_t max_len, uint8_t **data, size_t *len);
bool fs_file_exists(const char *path);

/* Creates every missing directory of `path`'s parent; `path` must pass fs_path_check_sd. */
bool fs_make_parents(const char *path);

typedef struct {
    const char *path;        /* sdmc:/... (CTRNAND comes with milestone 6) */
    const uint8_t *data;
    size_t len;
    fs_content_kind kind;    /* how to validate `data` before writing */
    const uint8_t *expected; /* SHA-256 the data must have (e.g. GitHub's digest); NULL = none */
    bool dry_run;            /* do everything except the final rename */
    fs_lang lang;            /* language of the error message and the log lines */
} fs_write_req;

/* 1 validate (path rules, content by kind, expected hash) -> 2 HOME and sleep off (restored on
 * every exit) -> 3 write <path>.tmp -> 4 re-read it and compare SHA-256 -> 5 keep one <path>.bak
 * -> 6 rename into place -> 7 log old and new hashes; any failure after 5 restores the .bak.
 * Returns false with a Spanish reason in err. */
bool fs_safe_write(const fs_write_req *req, char *err, size_t errlen);

#endif
