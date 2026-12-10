/* Installing Luma3DS on the SD (milestone 5): the pure decision. Given the validated files of the unpacked release, what
 * the SD has now and which versions are involved, says whether to install, which files to write in which order, and
 * what the user must be asked. Nothing here touches the console; src/app.c reads the files and executes the plan
 * through fs_safe_write. This code never plans a CTRNAND path: only sdmc:/ destinations pass. */
#ifndef FIRMSYNC_CORE_LUMA_INSTALL_H
#define FIRMSYNC_CORE_LUMA_INSTALL_H

#include "core/config.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/firm.h"
#include "core/hash.h"
#include "core/i18n.h"
#include "core/marker.h"
#include "core/paths.h"
#include "core/release_plan.h"
#include "core/version.h"

/* The three files, in the order they are written: the support files first, boot.firm LAST (if anything before it fails,
 * the boot file is untouched). */
typedef enum {
    FS_LUMA_FILE_3DSX = 0, /* boot.3dsx */
    FS_LUMA_FILE_CACERT,   /* config/ssl/cacert.pem */
    FS_LUMA_FILE_FIRM,     /* boot.firm */
    FS_LUMA_NFILES
} fs_luma_file;

/* The name of each file inside the release archive and the unpack folder. */
const char *fs_luma_file_rel(fs_luma_file f);

typedef struct {
    bool wanted;                /* config says to update it (boot.firm is always wanted) */
    const uint8_t *data;        /* the file as read from tmp/ right now (NULL = not there) */
    size_t len;
    char dest[FS_PATH_MAX];     /* configured SD path */
    bool sd_exists;             /* a file is at `dest` now */
    uint8_t sd_sha256[FS_SHA256_SIZE]; /* of it, when sd_exists */
} fs_luma_file_in;

typedef struct {
    fs_luma_file_in files[FS_LUMA_NFILES];
    const fs_ready_marker *marker; /* tmp/luma-<tag>.ready.json; NULL = none */
    const char *tag;               /* the release the download was for */
    bool sd_firm_is_luma;          /* the SD boot.firm carries "Luma3DS vX" */
    fs_version_t sd_firm_version;  /* valid when sd_firm_is_luma */
    bool have_running;
    fs_version_t running;          /* the Luma that is running now */
    bool force_not_luma;           /* the user confirmed replacing a boot.firm that is not Luma */
} fs_luma_input;

typedef enum {
    FS_LUMA_OK = 0,
    FS_LUMA_NOTHING,         /* the SD boot.firm already is the release's: not offered */
    FS_LUMA_ERR_NO_MARKER,   /* the unpack never finished (or nothing was downloaded): download again */
    FS_LUMA_ERR_MARKER_TAG,  /* the marker is for another component or release */
    FS_LUMA_ERR_MISSING,     /* a wanted file is not in the marker or not in tmp/ */
    FS_LUMA_ERR_TAMPERED,    /* a file in tmp/ no longer has the recorded SHA-256 */
    FS_LUMA_ERR_INVALID,     /* a file fails its content check (FIRM, 3DSX, PEM) */
    FS_LUMA_ERR_NEW_NOT_LUMA, /* the new boot.firm does not identify itself as Luma3DS */
    FS_LUMA_ERR_BAD_DEST,    /* a destination is not a plain SD path, or two files share one */
    FS_LUMA_NOT_LUMA,        /* the SD boot.firm is not Luma (another FIRM someone boots): refused unless forced */
} fs_luma_verdict;

/* Why a second confirmation is needed (FS_LUMA_ASK_NONE = the normal one is enough). */
typedef enum {
    FS_LUMA_ASK_NONE = 0,
    FS_LUMA_ASK_TAG_UNPARSED, /* the tag is not a version number (the file's own version is still compared) */
    FS_LUMA_ASK_TAG_MISMATCH, /* the tag parses but differs from the version inside boot.firm: a mislabelled asset */
    FS_LUMA_ASK_SAME_VERSION, /* same version as the SD's, different bytes */
    FS_LUMA_ASK_OLDER_THAN_SD,
    FS_LUMA_ASK_OLDER_THAN_RUNNING,
} fs_luma_ask;

typedef struct {
    fs_luma_file file;
    char dest[FS_PATH_MAX];
    fs_content_kind kind;
    bool write;                /* false: identical to what is there, skipped */
    bool old_exists;
    uint8_t old_sha256[FS_SHA256_SIZE];
    uint8_t new_sha256[FS_SHA256_SIZE];
    size_t len;
} fs_luma_step;

typedef struct {
    fs_luma_verdict verdict;
    fs_luma_file bad_file;     /* for ERR_MISSING, ERR_TAMPERED, ERR_INVALID */
    fs_firm_result firm_result; /* for ERR_INVALID of boot.firm */
    size_t n;
    fs_luma_step steps[FS_LUMA_NFILES]; /* write order; only wanted files */
    fs_luma_ask ask;
    bool not_luma_forced;      /* OK only because the user forced replacing a non-Luma boot.firm: confirm in danger */
    bool sd_firm_missing;      /* no boot.firm on the SD (the console boots from CTRNAND): this adds one */
    bool have_new;
    fs_version_t new_version;  /* the one INSIDE boot.firm: it is what boots */
    bool have_tag_version;
    fs_version_t tag_version;  /* the release tag, when it parses */
    bool have_base;
    bool base_is_running;      /* no SD boot.firm: the base is the Luma that is running */
    fs_version_t base_version; /* what the new one is compared with: the SD's, else the running one */
} fs_luma_plan;

void fs_luma_plan_build(const fs_luma_input *in, fs_luma_plan *out);

/* The part of the input that comes from config.ini: for each file, `wanted` (boot.firm always) and `dest` (sdmc:/...). The app
 * calls this and the test of "a custom path reaches the plan" calls the same function. */
void fs_luma_input_from_config(fs_luma_input *in, const fs_config_t *cfg);

/* Number of steps that will write something. */
size_t fs_luma_plan_writes(const fs_luma_plan *p);

/* Right before a step is written: is the destination still what the plan saw? `exists` and, when it does, its SHA-256 now
 * (`sha256` may be NULL when it could not be read, which counts as changed). */
bool fs_luma_dest_unchanged(const fs_luma_step *s, bool exists, const uint8_t *sha256);

/* Messages for the user (a verdict other than OK/NOTHING, the second confirmation, the file names). */
const char *fs_luma_verdict_message(fs_luma_verdict v, fs_lang lang);
const char *fs_luma_ask_message(fs_luma_ask a, fs_lang lang);
/* The question for plan `p`, with the versions named when the reason needs them. */
void fs_luma_ask_text(const fs_luma_plan *p, fs_lang lang, char *out, size_t n);

/* Records what the first `upto` steps of the plan leave on the SD (written or already identical) under the release `tag`:
 * state.json's luma entry. After a failure partway `upto` is the index of the failed step, so state.json lists what really
 * is new. `upto` 0 or above p->n is refused. False, state unchanged, when it would not fit or load back. */
bool fs_luma_record_state(fs_state_t *st, const char *tag, const fs_luma_plan *p, size_t upto);

#endif
