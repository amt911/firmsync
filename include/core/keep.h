/* Kept settings: files and folders named by an app's `keep` key in apps.ini are synced between the SD and
 * sdmc:/3ds/firmsync/extras/<section>/ (docs/superpowers/specs/2026-12-11-keep-settings-design.md).
 * Pure logic: this file decides and checks paths; reading, hashing and writing is src/fsutil.c's. */
#ifndef FIRMSYNC_CORE_KEEP_H
#define FIRMSYNC_CORE_KEEP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/config.h" /* FS_KEEP_MAX_PATHS, fs_app_entry_t.keep */
#include "core/extras.h"
#include "core/i18n.h"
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

/* What the user answered for the conflicts of one app (the sync itself asks nothing: NONE). */
typedef enum { FS_KEEP_CHOICE_NONE = 0, FS_KEEP_CHOICE_SAVED, FS_KEEP_CHOICE_CONSOLE } fs_keep_choice;

/* The write an item gets under `choice`: SAVE and APPLY as planned; a CONFLICT is an APPLY for SAVED (the saved copy wins), a SAVE
 * for CONSOLE and NONE for NONE; SAME and NONE write nothing (NONE). Fsutil.c writes by this, app.c records by it. */
fs_keep_action fs_keep_effective_action(fs_keep_action action, fs_keep_choice choice);

/* One kept file, as the two listings see it. `rel` is the SD spelling when the file is on the SD, else the extras one. */
typedef struct fs_keep_item_s {
    char rel[FS_EXTRAS_REL_MAX];
    fs_keep_action action;
    bool s_exists, e_exists;
    uint64_t s_size, e_size;
    uint8_t s_sha[FS_SHA256_SIZE], e_sha[FS_SHA256_SIZE];
} fs_keep_item;

/* The hash to record as B for `it`: SAME -> the SD hash (nothing is written, both agree); otherwise only when `done` (the write
 * happened) the hash of the side the write came from (SAVE: s_sha, APPLY: e_sha); else NULL. */
const uint8_t *fs_keep_record_sha(const fs_keep_item *it, fs_keep_choice choice, bool done);

typedef struct {
    fs_keep_item items[FS_EXTRAS_MAX_FILES]; /* sorted by rel */
    size_t n;
    unsigned saves, applies, conflicts, same;
    char error[120];  /* why the plan was refused, one line for the screen (empty when fine) */
    char detail[360]; /* the same with the reason, for the log */
} fs_keep_plan;

typedef enum {
    FS_KEEP_PLAN_OK = 0,
    FS_KEEP_PLAN_TOO_MANY,
    FS_KEEP_PLAN_TOO_BIG,
    FS_KEEP_PLAN_TOO_DEEP,
    FS_KEEP_PLAN_BAD_PATH,
    FS_KEEP_PLAN_FORBIDDEN,
    FS_KEEP_PLAN_ODD_ENTRY,
    FS_KEEP_PLAN_RECORDS_FULL,
} fs_keep_plan_result;

/* The plan for app `app` of `cfg`. `extras` is the unfiltered listing of extras/<section>/ and `sd` the SD files under the
 * app's kept paths (rel = path below the SD root). The extras limits (64 files, 4 MiB each, 16 MiB, 8 levels, no odd entry)
 * apply to both listings and to the folder as it would be after the plan; every item's sdmc:/<rel> passes
 * fs_extras_dest_check; the records in use plus the new ones fit FS_STATE_MAX_KEPT. Items: the covered files of both
 * listings paired without case, sorted by rel; .tmp/.bak/.bak.old of kept files are neither items nor counted after the plan.
 * On any refusal: n and the counts are 0, error/detail say why in `lang`. */
fs_keep_plan_result fs_keep_plan_build(const fs_config_t *cfg, const fs_state_t *st, size_t app, const fs_extras_scan *extras,
                                       const fs_extras_scan *sd, fs_lang lang, fs_keep_plan *plan);

/* Is the question the user answered still the plan's? `asked_count` conflicts were listed, `asked` holds the first `nasked` (at most 4)
 * names, each cut at 95 bytes. False when the plan has another number of conflicts, a listed name is no longer a conflict, or (all of
 * them listed, asked_count <= nasked) a conflict was not on the list. The answer then covers no conflict. */
bool fs_keep_conflicts_match(const fs_keep_plan *p, size_t asked_count, const char (*asked)[96], size_t nasked);

/* Removes from `scan` the kept files and the .tmp/.bak/.bak.old of each (order kept); returns how many. */
size_t fs_keep_filter_scan(const fs_app_entry_t *a, fs_extras_scan *scan);

/* A zip app's plan leaves `rel` alone: it is kept and S or E exists. */
bool fs_keep_zip_skips(const fs_app_entry_t *a, const char *rel, bool s_exists, bool e_exists);

#endif
