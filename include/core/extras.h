/* Per-app extra files: sdmc:/3ds/firmsync/extras/<app name>/ mirrors the SD root, and what is in it goes
 * along with the app when it is installed or updated (docs/superpowers/specs/2026-12-09-apps-sources-cia-extras-design.md § 3).
 * Pure logic: the folder is listed and hashed by src/fsutil.c, the writes go through fs_safe_write. */
#ifndef FIRMSYNC_CORE_EXTRAS_H
#define FIRMSYNC_CORE_EXTRAS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/config.h"
#include "core/hash.h"
#include "core/i18n.h"
#include "core/paths.h"
#include "core/state.h"

#define FS_EXTRAS_DIR "sdmc:/3ds/firmsync/extras"
#define FS_EXTRAS_MAX_FILES 64
#define FS_EXTRAS_MAX_FILE_BYTES (4u * 1024u * 1024u) /* one file: it is read into memory to be written */
#define FS_EXTRAS_MAX_BYTES (16u * 1024u * 1024u)     /* all the files of one app together */
/* A zip app's files (core/zipapp.h) have limits of their own: the archive is a checked release, not a folder the user fills. */
#define FS_ZIPAPP_MAX_FILES 480
#define FS_ZIPAPP_MAX_FILE_BYTES (8u * 1024u * 1024u)
#define FS_ZIPAPP_MAX_BYTES (32u * 1024u * 1024u)
#define FS_EXTRAS_MAX_DEPTH 8                     /* folders between the app's folder and a file */
#define FS_EXTRAS_REL_MAX FS_PATH_MAX

typedef struct {
    char rel[FS_EXTRAS_REL_MAX]; /* path below the app's folder = path below the SD root, "3ds/App/config.json" */
    uint64_t size;
    uint8_t sha256[FS_SHA256_SIZE];
    bool payload; /* the `payload` of a zip app, a FIRM already validated: fs_extras_payload_check is its rule */
} fs_extra_file;

/* What the listing found. It holds one more file than the limit so that "too many" can be told from "exactly the
 * limit"; the listing stops there (and `truncated` says so), it never reads more than that. */
typedef struct {
    fs_extra_file files[FS_ZIPAPP_MAX_FILES + 1]; /* a listing of extras stops at FS_EXTRAS_MAX_FILES + 1 */
    size_t n;
    bool truncated; /* more files than the array holds */
    bool too_deep;  /* a folder deeper than FS_EXTRAS_MAX_DEPTH was found (and not entered) */
    char deep_dir[FS_EXTRAS_REL_MAX];   /* the first such folder, for the message (may be empty) */
    char odd_entry[FS_EXTRAS_REL_MAX];  /* the first entry that is neither a regular file nor a folder: refuses the plan */
} fs_extras_scan;

typedef enum {
    FS_EXTRAS_OK = 0,
    FS_EXTRAS_TOO_MANY,
    FS_EXTRAS_TOO_BIG,
    FS_EXTRAS_TOO_DEEP,
    FS_EXTRAS_BAD_PATH,
    FS_EXTRAS_FORBIDDEN,
    FS_EXTRAS_COLLISION, /* two files for one destination, or one is another's .tmp/.bak/.new */
    FS_EXTRAS_DISK,      /* the SD file at a destination could not be read */
    FS_EXTRAS_BLOCKED,   /* a folder where a file goes (or a side file), or a file where a folder goes */
    FS_EXTRAS_ODD_ENTRY, /* an entry in the extras folder that is neither a file nor a folder */
} fs_extras_result;

typedef enum {
    FS_EXTRAS_DEST_OK = 0,
    FS_EXTRAS_DEST_BAD_PATH,
    FS_EXTRAS_DEST_BOOT,         /* boot.firm, boot.3dsx */
    FS_EXTRAS_DEST_LUMA_CONFIG,  /* luma/config.ini */
    FS_EXTRAS_DEST_PAYLOADS,     /* luma/payloads/ */
    FS_EXTRAS_DEST_FIRMSYNC,     /* 3ds/firmsync/ */
    FS_EXTRAS_DEST_NINTENDO,     /* Nintendo 3DS/ */
    FS_EXTRAS_DEST_CONFIG_FILE,  /* a file Luma or GodMode9 own per config.ini */
    FS_EXTRAS_DEST_APP_PATH,     /* an app's install path (this one's included) */
    FS_EXTRAS_DEST_GM9_FILE,     /* a file of GodMode9's release that state.json tracks */
} fs_extras_dest_result;

/* May an extra be written to `dest` ("sdmc:/...")? Used when the plan is made and again right before each write.
 * Case-insensitive. Anything on the SD is allowed (3ds/, gm9/, luma/plugins/...) except what is listed above; `st`
 * (may be NULL) is state.json, for the files of GodMode9's release it tracks. */
fs_extras_dest_result fs_extras_dest_check(const fs_config_t *cfg, const fs_state_t *st, const char *dest);
/* The rule for a zip app's `payload` instead: exactly FS_PAYLOADS_DIR/<payload> of a format = zip section of `cfg`, and never a
 * file Luma or GodMode9 own or track. The only way an app writes into luma/payloads/. */
fs_extras_dest_result fs_extras_payload_check(const fs_config_t *cfg, const fs_state_t *st, const char *dest);
const char *fs_extras_dest_message(fs_extras_dest_result r, fs_lang lang);

typedef enum {
    FS_EXTRA_WRITE,   /* nothing at the destination: written */
    FS_EXTRA_REPLACE, /* install: a different file there is replaced (the safe write keeps its .bak) */
    FS_EXTRA_NEW,     /* update: a different file there is left alone, the extra goes to <dest>.new */
    FS_EXTRA_SKIP,    /* the file there is identical */
} fs_extra_action;

typedef struct {
    fs_extra_action action;
    bool payload;             /* as in fs_extra_file; written only as a valid FIRM */
    char dest[FS_PATH_MAX];   /* sdmc:/<rel> */
    char target[FS_PATH_MAX]; /* where it is written: dest, or dest.new for FS_EXTRA_NEW; "" for a skip */
    uint64_t size;
    uint8_t sha256[FS_SHA256_SIZE];
    /* What the plan saw, and the apply checks again right before writing: absent, or this SHA-256. */
    bool dest_exists, target_exists;
    uint8_t dest_sha[FS_SHA256_SIZE], target_sha[FS_SHA256_SIZE];
} fs_extra_item;

typedef struct {
    fs_extra_item items[FS_ZIPAPP_MAX_FILES];
    size_t n;
    unsigned writes, replaced, conflicts, skipped;
    char error[120];  /* why the plan was refused, short enough for one line of the confirmation (empty when fine) */
    char detail[360]; /* the same with the reason, for the log */
} fs_extras_plan;

/* What the SD has at `path`: nothing, a folder, or a file (with its SHA-256 when `want_hash`). */
typedef struct {
    bool exists;
    bool is_dir;
    uint8_t sha256[FS_SHA256_SIZE];
} fs_extras_disk_info;

/* False when it cannot be told (an I/O error). The plan asks about destinations, their .new, the side files the safe
 * write makes next to a target (.tmp, .bak, .bak.old) and the folders above a destination. */
typedef bool (*fs_extras_disk_fn)(const char *path, bool want_hash, fs_extras_disk_info *info, void *ctx);

/* fresh = the app was not installed before this install (every extra is written, replacing what differs);
 * else an update (only missing extras are written, a different file keeps its place and the extra goes to <file>.new).
 * Under GodMode9's folder an extra never replaces a different file, install or not. Over any limit, with any bad
 * path, or with anything on the SD in the way, nothing is planned: the result and plan->error (in `lang`) say why.
 * `st` may be NULL. */
fs_extras_result fs_extras_plan_build(const fs_config_t *cfg, const fs_state_t *st, bool fresh, const fs_extras_scan *scan,
                                      fs_extras_disk_fn disk, void *ctx, fs_lang lang, fs_extras_plan *plan);

/* The SHA-256 FirmSync last wrote at `dest` ("sdmc:/..."), or NULL when it has no record. */
typedef const uint8_t *(*fs_extras_prev_fn)(const char *dest, void *ctx);

/* The same, for a zip app's files: with `prev` set, what happens to a file that is on the SD and differs is decided by
 * fs_gm9_decide against the recorded hash instead of by `fresh` (unchanged since FirmSync wrote it -> FS_EXTRA_REPLACE,
 * the safe write keeps the .bak; changed by the user, or there before FirmSync -> FS_EXTRA_NEW). `prev` NULL = the rules
 * of fs_extras_plan_build. The limits are then FS_ZIPAPP_MAX_*, and a name may also have the lowercase Latin letters U+00E0 to U+00FE
 * (not U+00F7): FAT folds case, so with the capitals refused no two accepted names are one file. A payload is program code, not settings: a different file there is always FS_EXTRA_REPLACE. */
fs_extras_result fs_extras_plan_build_ex(const fs_config_t *cfg, const fs_state_t *st, bool fresh, const fs_extras_scan *scan,
                                         fs_extras_disk_fn disk, void *ctx, fs_extras_prev_fn prev, void *prev_ctx, fs_lang lang,
                                         fs_extras_plan *plan);

/* True when the SD no longer matches what the plan saw for `it` (dest, and for a .new also its target): the apply
 * refuses that file and stops, so it never replaces bytes it did not plan for. */
bool fs_extras_state_changed(const fs_extra_item *it, bool dest_exists, const uint8_t dest_sha[FS_SHA256_SIZE], bool target_exists,
                             const uint8_t target_sha[FS_SHA256_SIZE]);

typedef enum {
    FS_EXTRAS_PRE_OK = 0,
    FS_EXTRAS_PRE_FORBIDDEN,  /* the destination rules refuse it (*why says which) */
    FS_EXTRAS_PRE_UNREADABLE, /* the SD could not be read there, or a folder is where a file goes */
    FS_EXTRAS_PRE_CHANGED,    /* the SD is not what the plan saw */
} fs_extras_pre_result;

/* The check made again right before each write of a plan item: fs_extras_dest_check, then the SD (read through `disk`) must
 * still be what the plan saw (fs_extras_state_changed). One rule for the extras and for zip apps. */
fs_extras_pre_result fs_extras_prewrite(const fs_config_t *cfg, const fs_state_t *st, const fs_extra_item *it, fs_extras_disk_fn disk, void *ctx,
                                        fs_extras_dest_result *why);

/* Files that would be written (everything but skips). */
size_t fs_extras_to_write(const fs_extras_plan *plan);

#endif
