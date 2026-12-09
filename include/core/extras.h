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

#define FS_EXTRAS_DIR "sdmc:/3ds/firmsync/extras"
#define FS_EXTRAS_MAX_FILES 64
#define FS_EXTRAS_MAX_BYTES (16u * 1024u * 1024u) /* all the files of one app together */
#define FS_EXTRAS_MAX_DEPTH 8                     /* folders between the app's folder and a file */
#define FS_EXTRAS_REL_MAX FS_PATH_MAX

typedef struct {
    char rel[FS_EXTRAS_REL_MAX]; /* path below the app's folder = path below the SD root, "3ds/App/config.json" */
    uint64_t size;
    uint8_t sha256[FS_SHA256_SIZE];
} fs_extra_file;

/* What the listing found. It holds one more file than the limit so that "too many" can be told from "exactly the
 * limit"; the listing stops there (and `truncated` says so), it never reads more than that. */
typedef struct {
    fs_extra_file files[FS_EXTRAS_MAX_FILES + 1];
    size_t n;
    bool truncated; /* more files than the array holds */
    bool too_deep;  /* a folder deeper than FS_EXTRAS_MAX_DEPTH was found (and not entered) */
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
} fs_extras_dest_result;

/* May an extra be written to `dest` ("sdmc:/...")? Used when the plan is made and again right before each write.
 * Case-insensitive. Anything on the SD is allowed (3ds/, gm9/, luma/plugins/...) except what is listed above. */
fs_extras_dest_result fs_extras_dest_check(const fs_config_t *cfg, const char *dest);
const char *fs_extras_dest_message(fs_extras_dest_result r, fs_lang lang);

typedef enum {
    FS_EXTRA_WRITE,   /* nothing at the destination: written */
    FS_EXTRA_REPLACE, /* install: a different file there is replaced (the safe write keeps its .bak) */
    FS_EXTRA_NEW,     /* update: a different file there is left alone, the extra goes to <dest>.new */
    FS_EXTRA_SKIP,    /* the file there is identical */
} fs_extra_action;

typedef struct {
    fs_extra_action action;
    char dest[FS_PATH_MAX];   /* sdmc:/<rel> */
    char target[FS_PATH_MAX]; /* where it is written: dest, or dest.new for FS_EXTRA_NEW; "" for a skip */
    uint64_t size;
    uint8_t sha256[FS_SHA256_SIZE];
} fs_extra_item;

typedef struct {
    fs_extra_item items[FS_EXTRAS_MAX_FILES];
    size_t n;
    unsigned writes, replaced, conflicts, skipped;
    char error[120];  /* why the plan was refused, short enough for one line of the confirmation (empty when fine) */
    char detail[360]; /* the same with the reason, for the log */
} fs_extras_plan;

/* The SD file at `dest`: exists and its SHA-256. False when it cannot be read (a folder in the way, an I/O error). */
typedef bool (*fs_extras_disk_fn)(const char *dest, bool *exists, uint8_t sha256[FS_SHA256_SIZE], void *ctx);

/* fresh = the app was not installed before this install (every extra is written, replacing what differs);
 * else an update (only missing extras are written, a different file keeps its place and the extra goes to <file>.new).
 * Over any limit or with any bad path nothing is planned: the result and plan->error (in `lang`) say why. */
fs_extras_result fs_extras_plan_build(const fs_config_t *cfg, bool fresh, const fs_extras_scan *scan, fs_extras_disk_fn disk,
                                      void *ctx, fs_lang lang, fs_extras_plan *plan);

/* Files that would be written (everything but skips). */
size_t fs_extras_to_write(const fs_extras_plan *plan);

#endif
