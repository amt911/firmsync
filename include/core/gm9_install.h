/* Installing GodMode9 on the SD (milestone 7): the pure decision. Given the validated files of the unpacked release (the
 * payload and, as hashes, the gm9/ files), what the SD has now and what state.json remembers of the previous release, says
 * whether to install, which files to write in which order and what the user must be asked. Nothing here touches the
 * console; src/app.c reads the files and executes the plan through fs_safe_write. Only sdmc:/ destinations pass, and there
 * is no step that deletes: FirmSync never deletes in gm9/ (spec § Política para la carpeta gm9/). */
#ifndef FIRMSYNC_CORE_GM9_INSTALL_H
#define FIRMSYNC_CORE_GM9_INSTALL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/firm.h"
#include "core/gm9_policy.h"
#include "core/config.h"
#include "core/hash.h"
#include "core/i18n.h"
#include "core/marker.h"
#include "core/paths.h"
#include "core/release_plan.h"
#include "core/state.h"
#include "core/version.h"

#define FS_GM9_MAX_FOLDER (FS_PLAN_MAX - 2) /* the release's gm9/ files: the plan also holds the payload and its .sha */

/* The files FirmSync's safe write would rotate or remove around a target T: T.tmp, T.bak.old and T.bak. */
typedef struct {
    bool tmp;                    /* T.tmp exists */
    bool bak_old;                /* T.bak.old exists */
    bool bak;                    /* T.bak exists */
    uint8_t bak_sha256[FS_SHA256_SIZE]; /* of T.bak, when it exists */
} fs_gm9_aux_in;

/* One file of the release's gm9/ folder, as the app read it. */
typedef struct {
    char rel[FS_PATH_MAX];       /* path below gm9/ ("scripts/Foo.gm9"); the archive name is "gm9/" + rel */
    bool present;                /* read from tmp/ */
    uint8_t tmp_sha256[FS_SHA256_SIZE]; /* of the file in tmp/, as read now */
    size_t len;
    bool sd_exists;              /* a file is at <gm9 folder>/<rel> now */
    uint8_t sd_sha256[FS_SHA256_SIZE];
    bool new_exists;             /* a file is at <gm9 folder>/<rel>.new now (an earlier conflict) */
    uint8_t new_sha256[FS_SHA256_SIZE];
    fs_gm9_aux_in aux_dest;      /* around <file>: written when the policy copies or overwrites */
    fs_gm9_aux_in aux_new;       /* around <file>.new: written when the policy says conflict */
} fs_gm9_file_in;

typedef struct {
    const fs_ready_marker *marker; /* tmp/gm9-<tag>.ready.json; NULL = none */
    const char *tag;               /* the release the download was for */
    /* the payload */
    const uint8_t *firm;           /* GodMode9.firm as read from tmp/ (NULL = not there) */
    size_t firm_len;
    const uint8_t *sha_file;       /* GodMode9.firm.sha */
    size_t sha_len;
    char payload_dest[FS_PATH_MAX];
    bool payload_sd_exists;
    uint8_t payload_sd_sha256[FS_SHA256_SIZE];
    bool sd_is_gm9;                /* the SD payload carries "GodMode9 vX" */
    fs_version_t sd_version;       /* valid when sd_is_gm9 */
    bool force_not_gm9;            /* the user confirmed replacing a payload that is not GodMode9 */
    /* the gm9/ folder */
    bool folder_wanted;            /* config: update_gm9_folder */
    char folder_dest[FS_PATH_MAX]; /* config: gm9_folder_path */
    size_t nfolder;
    const fs_gm9_file_in *folder;  /* nfolder entries, in release order */
    const fs_state_t *prev;        /* state.json: per-file hashes of the previous release; NULL = no previous state */
} fs_gm9_input;

typedef enum {
    FS_GM9_V_OK = 0,
    FS_GM9_V_NOTHING,       /* everything is already the release's: not offered */
    FS_GM9_V_NO_MARKER,     /* the unpack never finished: download again */
    FS_GM9_V_MARKER_TAG,    /* the marker is for another component or release */
    FS_GM9_V_MARKER_EXTRA,  /* the marker lists a file that is not the payload, its .sha or a gm9/ file (dev build, ntrboot) */
    FS_GM9_V_MISSING,       /* a file is not in the marker, or not in tmp/ */
    FS_GM9_V_TAMPERED,      /* a file in tmp/ no longer has the recorded SHA-256 */
    FS_GM9_V_INVALID,       /* GodMode9.firm fails the FIRM validation */
    FS_GM9_V_SHA,           /* GodMode9.firm does not match its .sha file */
    FS_GM9_V_NEW_NOT_GM9,   /* the new payload does not identify itself as GodMode9 */
    FS_GM9_V_TOO_MANY,      /* more gm9/ files than the plan can hold */
    FS_GM9_V_BAD_DEST,      /* a destination is not a plain SD path, or two files share one */
    FS_GM9_V_NOT_GM9,       /* the SD payload is not GodMode9: refused unless forced */
} fs_gm9_verdict;

typedef enum {
    FS_GM9_ASK_NONE = 0,
    FS_GM9_ASK_TAG_UNPARSED,
    FS_GM9_ASK_TAG_MISMATCH,
    FS_GM9_ASK_SAME_VERSION,
    FS_GM9_ASK_OLDER_THAN_SD,
} fs_gm9_ask;

/* Why a gm9/ step is not written: a file the user may own sits where the safe write would rotate or remove one. */
typedef enum {
    FS_GM9_BLOCK_NONE = 0,
    FS_GM9_BLOCK_TMP,        /* <target>.tmp exists */
    FS_GM9_BLOCK_BAK_OLD,    /* <target>.bak.old exists */
    FS_GM9_BLOCK_BAK,        /* <target>.bak exists and is not the one FirmSync recorded */
    FS_GM9_BLOCK_NEW_EDITED, /* <target> is a .new that is not the one FirmSync recorded (the user edited it) */
} fs_gm9_block;

typedef struct {
    bool is_payload;
    char rel[FS_PATH_MAX];  /* gm9/ files: as in fs_gm9_file_in */
    char dest[FS_PATH_MAX]; /* what is written: for a conflict the <file>.new path */
    fs_gm9_action action;   /* the policy's decision (the payload: COPY, OVERWRITE or SKIP) */
    bool write;             /* false: nothing to do for this file (identical) */
    bool old_exists;        /* `dest` now */
    uint8_t old_sha256[FS_SHA256_SIZE];
    uint8_t new_sha256[FS_SHA256_SIZE]; /* the release file's hash (what is written) */
    size_t len;
    size_t index;           /* gm9/ files: into the input's folder array */
    fs_gm9_block block;     /* not NONE: nothing is written (write is false) and the step counts as a conflict */
} fs_gm9_step;

typedef struct {
    fs_gm9_verdict verdict;
    char bad[FS_PATH_MAX + 8];  /* the file a verdict names (MARKER_EXTRA, MISSING, TAMPERED, BAD_DEST) */
    fs_firm_result firm_result; /* for INVALID */
    size_t n;
    fs_gm9_step steps[FS_PLAN_MAX]; /* write order: the gm9/ files, then the payload LAST; ~75 KB: heap */
    unsigned n_copy, n_overwrite, n_conflict, n_skip; /* the gm9/ files by action (a blocked file is only in n_blocked) */
    unsigned n_blocked;         /* gm9/ files not written because of a .tmp/.bak/.bak.old/.new that is not FirmSync's */
    fs_gm9_ask ask;
    bool not_gm9_forced;
    bool payload_sd_missing;    /* no payload on the SD yet */
    bool have_new;
    fs_version_t new_version;   /* the one INSIDE the payload */
    bool have_tag_version;
    fs_version_t tag_version;
    bool have_base;
    fs_version_t base_version;  /* the SD payload's */
} fs_gm9_plan;

void fs_gm9_plan_build(const fs_gm9_input *in, fs_gm9_plan *out);

/* The part of the input that comes from config.ini: payload_dest (sd_payload_path), folder_wanted (update_gm9_folder) and
 * folder_dest (gm9_folder_path). src/app.c calls this, and so does the test of "a custom path reaches the plan". */
void fs_gm9_input_from_config(fs_gm9_input *in, const fs_config_t *cfg);

/* Number of steps that will write something. */
size_t fs_gm9_plan_writes(const fs_gm9_plan *p);

/* Right before a step is written: is its destination still what the plan saw? `sha256` may be NULL when it could not be read
 * (counts as changed). */
bool fs_gm9_dest_unchanged(const fs_gm9_step *s, bool exists, const uint8_t *sha256);

/* What the SD has now at a step's target (`dest`: the file, or its .new for a conflict) and around it. */
typedef struct {
    bool exists;
    bool have_sha;                      /* the hash could be read (false counts as changed) */
    uint8_t sha256[FS_SHA256_SIZE];
    fs_gm9_aux_in aux;
} fs_gm9_facts;

typedef enum { FS_GM9_T_OK = 0, FS_GM9_T_CHANGED, FS_GM9_T_BLOCKED } fs_gm9_target_result;

/* The one rule the plan and the re-check right before the write share. A step that writes is checked against what the SD has
 * at its target: CHANGED when the target is not what the plan saw (payload and gm9/ files); BLOCKED, with `*why` set, when a gm9/
 * step would rotate or remove a file that is not FirmSync's: <target>.tmp or <target>.bak.old at all, <target>.bak unless its
 * hash is the one state.json recorded for it (fs_state_gm9_aux_hash), a .new target that exists with a hash other than the
 * recorded one. `prev` NULL = nothing is recorded. The payload is never BLOCKED: its path is FirmSync's by config. */
fs_gm9_target_result fs_gm9_check_target(const fs_gm9_step *s, const fs_gm9_facts *now, const fs_state_t *prev, fs_gm9_block *why);

/* The file a block names ("<dest>.tmp", "<dest>.bak", "<dest>.bak.old", or the .new itself). False when it does not fit. */
bool fs_gm9_block_path(const fs_gm9_step *s, char *out, size_t n);

/* One log line for a conflicting gm9/ step (a .new written, or a block): names the file and what to do. Empty for the rest. */
void fs_gm9_conflict_text(const fs_gm9_step *s, fs_lang lang, char *out, size_t n);
bool fs_gm9_step_conflicts(const fs_gm9_step *s);

/* Is the SD payload GodMode9? Only a file that passes the full FIRM validation AND carries "GodMode9 v<version>" is. */
bool fs_gm9_recognize(const uint8_t *data, size_t len, fs_version_t *version);

const char *fs_gm9_verdict_message(fs_gm9_verdict v, fs_lang lang);
const char *fs_gm9_ask_message(fs_gm9_ask a, fs_lang lang);
void fs_gm9_ask_text(const fs_gm9_plan *p, fs_lang lang, char *out, size_t n);

/* Records in state.json what the first `upto` steps leave on the SD under release `tag`:
 *  - gm9_release: the RELEASE hash of every gm9/ file the install handled (never the hash of a .new or of a file the user
 *    changed); the files of the plan not reached keep the hash they had; files that left the release are dropped from the
 *    list but never from the SD. Left alone when the plan has no gm9/ files.
 *  - gm9 (tag, files): only when the whole plan was handled (`upto` == p->n): the payload and every file written under gm9/.
 * `upto` 0 or above p->n is refused. False, state unchanged, when it would not fit or load back. */
bool fs_gm9_record_state(fs_state_t *st, const char *tag, const fs_gm9_plan *p, size_t upto);

/* What to record after an install: nothing under a dry run or when no step was handled; else the first `handled` steps (all
 * of them when it finished, also for a plan whose verdict is NOTHING, so the tag and hashes stop the re-offer). `*wanted` says
 * whether a record was due; the return value, whether it was made (false: state unchanged, the caller logs a warning). */
bool fs_gm9_record_outcome(fs_state_t *st, const char *tag, const fs_gm9_plan *p, bool dry_run, size_t handled, bool *wanted);

#endif
