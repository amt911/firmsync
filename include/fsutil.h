/* Files on the console: reading, and THE safe-write function every write goes through
 * (spec § Reglas de escritura segura; AGENTS.md § Console safety). */
#ifndef FIRMSYNC_FSUTIL_H
#define FIRMSYNC_FSUTIL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/apps.h"
#include "core/cia.h"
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

/* ---- CIA installs through AM (the system installer): the only code that calls it ---- */

/* Is the title installed on the SD, and which version? queried=false when AM cannot be reached. */
fs_am_title fs_am_query_title(uint64_t title_id);

/* Reads the CIA at `path` (inside FS_TMP_DIR) from the SD and checks everything fs_cia_parse_head and the content
 * verifier check, plus the title-class rules (never FirmSync itself). False with the reason in err. */
bool fs_cia_validate_file(const char *path, fs_lang lang, fs_cia_info *info, char *err, size_t errlen);

typedef struct {
    const char *path;     /* the downloaded CIA, inside FS_TMP_DIR */
    bool dry_run;         /* validate only: AM is never called */
    bool delete_first;    /* AM_DeleteTitle on the SD first: only after the user's second confirmation */
    fs_lang lang;
} fs_cia_install_req;

typedef struct {
    uint32_t am_result;      /* the failing AM result, 0 when it did not come from AM */
    bool needs_reinstall;    /* AM said same or older version: ask the user, then retry with delete_first */
    bool old_removed;        /* AM_DeleteTitle succeeded: whatever failed after it, the old copy is gone */
    uint64_t title_id;
    uint16_t title_version;
} fs_cia_install_result;

/* validate (again: no caller can skip it) -> HOME and sleep off -> amInit -> [AM_DeleteTitle] ->
 * AM_InitializeExternalTitleDatabase -> AM_StartCiaInstall on MEDIATYPE_SD -> 256 KiB chunks through FSFILE_Write
 * (Result and byte count checked; the streamed bytes are hashed against the TMD and their head parsed again, and
 * AM_CancelCIAInstall runs before Finish when they differ from what was validated) -> AM_FinishCiaInstall; AM_CancelCIAInstall on any failure after the start.
 * Never NAND media, never a firmware install, never a ticket deletion. */
bool fs_cia_install(const fs_cia_install_req *req, fs_cia_install_result *res, char *err, size_t errlen);

#endif
