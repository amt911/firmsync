/* Kept settings: files and folders named by an app's `keep` key in apps.ini are synced between the SD and
 * sdmc:/3ds/firmsync/extras/<section>/ (docs/superpowers/specs/2026-12-11-keep-settings-design.md).
 * Pure logic: this file decides and checks paths; reading, hashing and writing is src/fsutil.c's. */
#ifndef FIRMSYNC_CORE_KEEP_H
#define FIRMSYNC_CORE_KEEP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/config.h" /* FS_KEEP_MAX_PATHS, fs_app_entry_t.keep */
#include "core/state.h"

typedef enum {
    FS_KEEP_NONE = 0, /* neither side has the file */
    FS_KEEP_SAME,     /* both have it, identical: record it */
    FS_KEEP_SAVE,     /* SD -> extras */
    FS_KEEP_APPLY,    /* extras -> SD */
    FS_KEEP_CONFLICT, /* both changed (or no record to tell): ask the user */
} fs_keep_action;

/* S = the SD file, E = the file in extras/<section>/, B = the record in state.json (`base`, NULL = none). */
fs_keep_action fs_keep_decide(bool s_exists, const uint8_t s_sha[FS_SHA256_SIZE], bool e_exists, const uint8_t e_sha[FS_SHA256_SIZE],
                              const uint8_t *base);

/* The syntax of one `keep` path: relative to the SD root, a trailing '/' means a folder. Refuses empty, absolute or `sdmc:`,
 * "." / ".." / empty components, `\` `:` `,` and the characters FAT forbids, a component starting with a space, a `~` followed by a
 * digit anywhere (FAT short-name alias), and any non-ASCII byte. */
bool fs_keep_path_ok(const char *rel);

/* True when `rel` (no trailing '/') is a kept file of `a` or lies under a kept folder. Case-insensitive, as FAT. */
bool fs_keep_covers(const fs_app_entry_t *a, const char *rel);

/* May the extras side be written at `target`? Exactly sdmc:/3ds/firmsync/extras/<section>/<kept path>, with the section
 * being cfg->apps[app].name. */
bool fs_keep_extras_target_ok(const fs_config_t *cfg, size_t app, const char *target);

/* Drops the records of st->kept that no app of `cfg` (enabled or not) keeps any more; returns how many. */
size_t fs_keep_prune_records(fs_state_t *st, const fs_config_t *cfg);

#endif
