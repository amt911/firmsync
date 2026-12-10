/* Files on the console: reading, and THE safe-write function every write goes through
 * (spec § Reglas de escritura segura; AGENTS.md § Console safety). */
#ifndef FIRMSYNC_FSUTIL_H
#define FIRMSYNC_FSUTIL_H

#include "core/ioreason.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/apps.h"
#include "core/cia.h"
#include "core/ctrnand_text.h"
#include "core/extras.h"
#include "core/hash.h"
#include "core/i18n.h"
#include "core/release_plan.h" /* fs_content_kind */

#define FS_APP_DIR "sdmc:/3ds/firmsync"
#define FS_TMP_DIR "sdmc:/3ds/firmsync/tmp"

/* FirmSync's own unique title ID: the Makefile's APP_UNIQUE_ID, passed with -D so there is one source of truth. */
#ifndef FS_SELF_UNIQUE_ID
#error "FS_SELF_UNIQUE_ID comes from the Makefile (APP_UNIQUE_ID)"
#endif

/* Whole file into a malloc'd buffer (free it). False if missing, unreadable or over max_len. */
bool fs_read_file(const char *path, size_t max_len, uint8_t **data, size_t *len);
/* The same, and says why it failed (a code only when a system call set one). `why` may be NULL. */
bool fs_read_file_ex(const char *path, size_t max_len, uint8_t **data, size_t *len, fs_io_fail *why);
bool fs_file_exists(const char *path);
/* SHA-256 of a file of any size, read in chunks. False when it cannot be read. */
bool fs_file_sha256(const char *path, uint8_t out[FS_SHA256_SIZE]);

/* Creates every missing directory of `path`'s parent; `path` must pass fs_path_check_sd. */
bool fs_make_parents(const char *path);
bool fs_make_parents_ex(const char *path, fs_io_fail *why);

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
/* The same; `io_failed` (may be NULL) says whether a failure came from the SD itself (writing, reading back, backup, rename)
 * rather than from the checks that run before anything is touched. */
bool fs_safe_write_ex(const fs_write_req *req, char *err, size_t errlen, bool *io_failed);

/* ---- big downloads: a CIA is streamed to the SD, never held in memory ---- */

typedef struct fs_chunk_writer fs_chunk_writer;

/* Creates `path` (it must be a file directly inside FS_TMP_DIR and pass the path rules) to receive a download
 * piece by piece. NULL, with err filled, when it cannot. */
fs_chunk_writer *fs_chunk_open(const char *path, fs_lang lang, char *err, size_t errlen);
bool fs_chunk_write(fs_chunk_writer *w, const uint8_t *data, size_t n);
/* Flushes and closes. `keep` false removes the file (a failed or cancelled download). False if the flush failed
 * (the file is then removed too). */
bool fs_chunk_close(fs_chunk_writer *w, bool keep);
/* Removes a file inside FS_TMP_DIR (a downloaded CIA after its install); false for any other path. */
bool fs_remove_tmp_file(const char *path);

/* log.txt at the cap (core/logrot.h) becomes log.old.txt, replacing the previous one; true when it rotated. Called once
 * at start, before the first line is logged. */
#define FS_LOG_OLD_PATH "sdmc:/3ds/firmsync/log.old.txt"
bool fs_log_rotate(void);

/* ---- CTRNAND (milestone 6): /boot.firm and the GodMode9 payload on the console's own NAND ----
 * Every NAND path comes from core/ctrnand.c (fs_cn_dest_check / fs_cn_sibling / fs_cn_parent_dir): nothing else is ever
 * opened there. Reading is read-only; writing is fs_nand_sync below. */

/* The SD source file read for a sync: at most FS_FIRM_MAX_SIZE bytes, validated (fs_firm_validate), hashed, its marker and
 * version looked up. sd->present is false when the file cannot be opened. */
void fs_cn_read_sd(fs_cn_comp comp, const char *sd_path, fs_cn_sd *sd);

/* Reads the CTRNAND file read-only and hashes it in chunks. `*code` is the Result of the call that failed (0 when none).
 * Only the FS "not found" code means FS_CN_READ_ABSENT; every other failure is FS_CN_READ_FAILED. */
void fs_nand_read(fs_cn_comp comp, const char *path, fs_cn_ctr *ctr, uint32_t *code);

/* Free bytes of CTRNAND (its archive resource); false when the call failed (`*code` says why). */
bool fs_nand_free_bytes(uint64_t *free_bytes, uint32_t *code);

/* Codes shown instead of a Result when a CTRNAND read fails without one (so a card never says 0x00000000): */
#define FS_NAND_ERR_SHORT_READ 0xFFFF0001u /* the file gave fewer bytes than its size */
#define FS_NAND_ERR_NO_MEMORY 0xFFFF0002u  /* no memory for the read buffer */
#define FS_NAND_ERR_UNKNOWN 0xFFFF0003u    /* failed with no Result to report */

/* Fills what only the app knows (battery, running Luma, opt-out file, config switch) of `now`. */
typedef void (*fs_nand_env_fn)(fs_cn_input *now, void *ctx);

typedef struct {
    fs_cn_comp comp;
    const char *src;            /* the SD file */
    const char *dest;           /* the CTRNAND path: must be the one in `planned` */
    const fs_cn_input *planned; /* what the user confirmed */
    bool forced;                /* the user also passed the second confirmation */
    bool dry_run;               /* write <dest>.tmp, verify it, delete it: nothing else */
    fs_lang lang;
    fs_nand_env_fn env;         /* called for each re-check */
    void *env_ctx;
} fs_nand_req;

/* The safe write on CTRNAND: re-check (SD file, CTRNAND file, battery, space) -> <dest>.tmp written and flushed -> read back,
 * hash must equal the SD file's, then a second re-check, the backup rotation and the swap of core/writeplan.c, a last read back.
 * HOME and sleep are off for the whole call and restored on every exit. `new_hash` is the SD file's hash. `err` says why
 * a failure happened, in `lang`; `hint` says where the files are after FS_CN_O_FAILED_RESTORE_FAILED. A dry run never creates a
 * folder: a missing one ends it with FS_CN_O_DRY_OK and `err` saying so. Returns the outcome; FS_CN_O_WRITTEN / FS_CN_O_DRY_OK are the successes. */
fs_cn_outcome fs_nand_sync(const fs_nand_req *req, uint8_t new_hash[FS_SHA256_SIZE], fs_cn_hint *hint, char *err, size_t errlen);

/* ---- CIA installs through AM (the system installer): the only code that calls it ---- */

/* Is the title installed on the SD, and which version? queried=false when AM cannot be reached. */
fs_am_title fs_am_query_title(uint64_t title_id);

/* Reads the CIA at `path` (inside FS_TMP_DIR) from the SD and checks everything fs_cia_parse_head and the content
 * verifier check, plus the title-class rules (never FirmSync itself). False with the reason in err. */
bool fs_cia_validate_file(const char *path, fs_lang lang, fs_cia_info *info, char *err, size_t errlen);
/* The same with the self-update title rule: only FirmSync's own title ID passes (fs_cia_title_check). */
bool fs_cia_validate_file_ex(const char *path, fs_lang lang, bool self_update, fs_cia_info *info, char *err, size_t errlen);

typedef struct {
    const char *path;     /* the downloaded CIA, inside FS_TMP_DIR */
    bool dry_run;         /* validate only: AM is never called */
    bool delete_first;    /* AM_DeleteTitle on the SD first: only after the user's second confirmation */
    fs_lang lang;
    bool self_update;     /* the CIA is FirmSync's own update: only its own title ID passes, and delete_first is refused */
    const uint8_t *expected_sha256; /* NULL = none; else the source's SHA-256 of the whole file, checked on the bytes streamed to AM */
} fs_cia_install_req;

typedef struct {
    uint32_t am_result;      /* the failing AM result, 0 when it did not come from AM */
    bool needs_reinstall;    /* AM said same or older version: ask the user, then retry with delete_first */
    bool old_removed;        /* AM_DeleteTitle succeeded: whatever failed after it, the old copy is gone */
    uint64_t title_id;
    uint16_t title_version;
} fs_cia_install_result;

/* validate (again: no caller can skip it) -> HOME and sleep off -> amInit -> [AM_DeleteTitle] ->
 * AM_QueryAvailableExternalTitleDatabase -> [AM_InitializeExternalTitleDatabase, no overwrite, only when it is missing] -> AM_StartCiaInstall on MEDIATYPE_SD -> 256 KiB chunks through FSFILE_Write
 * (Result and byte count checked; the streamed bytes are hashed against the TMD, against `expected_sha256` when set, and their head parsed again, and
 * AM_CancelCIAInstall runs before Finish when they differ from what was validated) -> AM_FinishCiaInstall; AM_CancelCIAInstall on any failure after the start.
 * Never NAND media, never a firmware install, never a ticket deletion. */
bool fs_cia_install(const fs_cia_install_req *req, fs_cia_install_result *res, char *err, size_t errlen);

/* ---- per-app extra files (docs/superpowers/specs/2026-12-09-apps-sources-cia-extras-design.md § 3) ---- */

typedef enum { FS_EXTRAS_LIST_ABSENT, FS_EXTRAS_LIST_OK, FS_EXTRAS_LIST_FAILED } fs_extras_list_result;

/* Read-only recursive listing of FS_EXTRAS_DIR/<app_name>/: names, sizes and SHA-256, sorted by path. It stops at
 * FS_EXTRAS_MAX_FILES + 1 files and does not enter folders deeper than FS_EXTRAS_MAX_DEPTH (scan->truncated and
 * scan->too_deep say so, scan->deep_dir names the first); a link or special entry is recorded in scan->odd_entry; it
 * hashes (one file at a time, streamed) only while each file is within FS_EXTRAS_MAX_FILE_BYTES and the total within
 * FS_EXTRAS_MAX_BYTES, so what it reads is bounded. ABSENT = no such folder (the app has no extras). */
fs_extras_list_result fs_extras_list(const char *app_name, fs_extras_scan *scan, fs_lang lang, char *err, size_t errlen);

/* fs_extras_disk_fn over the SD (lstat: a link is not followed): what is at `path`, its SHA-256 streamed when
 * `want_hash`. False for a link or special entry, or when the file cannot be read. */
bool fs_extras_disk_state(const char *path, bool want_hash, fs_extras_disk_info *info, void *ctx);

typedef struct {
    unsigned written, replaced, conflicts, skipped, failed;
    unsigned planned;                /* files the plan writes (skips excluded) */
    char failed_file[FS_PATH_MAX];   /* the destination being written when it stopped (empty when all went well) */
} fs_extras_apply_result;

/* Writes the plan's files from FS_EXTRAS_DIR/<app_name>/ through fs_safe_write. Right before each write the
 * destination is checked again with fs_extras_dest_check and the SD must still be as the plan saw it (a file that
 * changed is refused and the run stops: it never replaces bytes it did not plan for); the bytes must still have the
 * planned SHA-256. Every file is logged. Stops at the first failure (err says which, res->failed_file names it).
 * dry_run: logs, writes nothing. */
bool fs_extras_apply(const fs_config_t *cfg, const fs_state_t *state, const char *app_name, const fs_extras_plan *plan, bool dry_run,
                     fs_lang lang, fs_extras_apply_result *res, char *err, size_t errlen);

/* Where the bytes of a planned file come from: a malloc'd buffer of exactly it->size bytes (the caller frees it), or false
 * with `err` set. fs_extras_apply reads FS_EXTRAS_DIR/<app>/...; a zip app reads the entry of the zip it downloaded. */
typedef bool (*fs_extras_load_fn)(const fs_extra_item *it, uint8_t **data, size_t *len, fs_lang lang, char *err, size_t errlen, void *ctx);

/* fs_extras_apply with another source of bytes. Every rule is the same: destination re-checked, SD re-read, the bytes must
 * have the planned SHA-256 (fs_safe_write refuses others), a log line each, stop at the first failure. */
bool fs_extras_apply_from(const fs_config_t *cfg, const fs_state_t *state, const char *app_name, const fs_extras_plan *plan, bool dry_run,
                          fs_lang lang, fs_extras_load_fn load, void *load_ctx, fs_extras_apply_result *res, char *err, size_t errlen);

#endif
