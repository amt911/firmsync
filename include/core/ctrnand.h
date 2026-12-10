/* CTRNAND sync rules, pure (spec § Comprobación extra antes de sincronizar Luma a CTRNAND; AGENTS.md § Console safety):
 * which CTRNAND paths FirmSync may write, how the CTRNAND file compares with the SD one, and whether a sync is offered,
 * refused or needs the user's forcing. Nothing here touches the console: src/fsutil.c reads CTRNAND and writes it. */
#ifndef FIRMSYNC_CORE_CTRNAND_H
#define FIRMSYNC_CORE_CTRNAND_H

#include "core/config.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/firm.h"
#include "core/hash.h"
#include "core/i18n.h"
#include "core/paths.h"
#include "core/version.h"

typedef enum {
    FS_CN_LUMA = 0, /* Luma's boot.firm: only ever /boot.firm */
    FS_CN_GM9,      /* the GodMode9 payload: a .firm inside /rw/luma/ */
} fs_cn_comp;

/* ---- path rules (checked at config load and again inside the NAND safe write) ---- */

/* fs_path_check_ctrnand plus the component's own rule: Luma = exactly "/boot.firm"; GodMode9 = ends in ".firm" and is
 * inside "/rw/luma/" (never "/boot.firm"). */
fs_path_result fs_cn_dest_check(fs_cn_comp comp, const char *path);

/* Every NAND path the IO layer uses comes from these three functions and nowhere else: the destination (checked here),
 * its siblings and its parent directory. fsutil.c builds no NAND path by hand. */

/* The directory that must exist for `path` ("/rw/luma/payloads" for "/rw/luma/payloads/GodMode9.firm"), derived only from a
 * destination that passes fs_cn_dest_check. False for "/boot.firm" (the root needs no directory), for a failing path or
 * when it does not fit. Only the immediate parent: a deeper missing level makes the write fail, it is never created. */
bool fs_cn_parent_dir(fs_cn_comp comp, const char *path, char *out, size_t n);

typedef enum { FS_CN_TMP, FS_CN_BAK, FS_CN_BAK_OLD } fs_cn_sibling_kind;
/* "<path>.tmp", "<path>.bak" or "<path>.bak.old" into out; false when `path` fails fs_cn_dest_check or the result does not
 * fit in n bytes or in FS_PATH_MAX. Those three names are the only other files the NAND write ever touches. */
bool fs_cn_sibling(fs_cn_comp comp, const char *path, fs_cn_sibling_kind kind, char *out, size_t n);

/* ---- what the check saw ---- */

/* The contract of the CTRNAND read API (src/fsutil.c): ABSENT only when the open failed with FS "not found"
 * (FS_CN_RESULT_NOT_FOUND, 0xC8804478, the code KunoichiZ/lumaupdate also treats as "no boot.firm"); every other failure
 * (any other code, an error while reading, a short read) is FAILED, which blocks the write. Unknown means failed. */
typedef enum { FS_CN_READ_OK = 0, FS_CN_READ_ABSENT, FS_CN_READ_FAILED } fs_cn_read;
#define FS_CN_RESULT_NOT_FOUND 0xC8804478u
/* open_ok / open_result: the open call and its Result; hashed_ok: the whole file was read and hashed (only meaningful when open_ok). */
fs_cn_read fs_cn_read_class(bool open_ok, uint32_t open_result, bool hashed_ok);

typedef struct {
    fs_cn_read read;
    uint8_t hash[FS_SHA256_SIZE]; /* valid when read == FS_CN_READ_OK */
    uint64_t size;                /* valid when read == FS_CN_READ_OK */
} fs_cn_ctr;

typedef struct {
    bool present;                   /* the SD file was read */
    uint8_t hash[FS_SHA256_SIZE];
    uint64_t size;
    fs_firm_result firm;            /* fs_firm_validate over the whole file; FS_FIRM_OK required */
    bool recognised;                /* it carries the marker text of this component ("Luma3DS v" / "GodMode9 v") */
    bool version_known;             /* a version that parses follows the marker */
    fs_version_t version;           /* valid when version_known */
} fs_cn_sd;

typedef struct {
    int percent;          /* MCU battery percent 0-100, -1 = the read failed */
    int band;             /* PTM level 0-5, -1 = unknown (only used when percent is unknown) */
    bool charging_known;  /* the adapter state was read */
    bool charger;         /* adapter connected (valid when charging_known) */
} fs_cn_battery;

typedef struct {
    fs_cn_comp comp;
    char dest[FS_PATH_MAX];     /* the CTRNAND path being synced: must pass fs_cn_dest_check(comp, dest) */
    bool sync_enabled;          /* [luma] ctrnand_sync / [godmode9] ctrnand_payload_sync */
    fs_cn_sd sd;
    fs_cn_ctr ctr;
    bool luma_running;          /* svcGetSystemInfo(0x10000) answered */
    bool running_valid;         /* ...with a version that makes sense */
    fs_version_t running;
    bool optout;                /* sdmc:/luma/.i_am_fine_with_outdated_luma_on_nand exists */
    fs_cn_battery batt;
    int min_battery_percent;
    bool free_known;            /* free space of CTRNAND was read */
    uint64_t free_bytes;
} fs_cn_input;

typedef enum { FS_CN_SAME = 0, FS_CN_DIFFERS, FS_CN_MISSING, FS_CN_UNREADABLE, FS_CN_NO_SD } fs_cn_cmp;
/* What the card shows: CTRNAND same as the SD / differs / missing / could not read; NO_SD when there is no SD file. */
fs_cn_cmp fs_cn_compare(const fs_cn_input *in);

/* What config.ini says about one component's CTRNAND sync: the SD file it copies from, the CTRNAND path it writes, and whether it
 * is switched on. src/app_ctrnand.c reads its paths through this, and so does the test of "a custom path reaches the plan". */
typedef struct {
    const char *sd_src;
    const char *dest;
    bool sync_enabled;
} fs_cn_config_paths;
fs_cn_config_paths fs_cn_paths_from_config(const fs_config_t *cfg, fs_cn_comp comp);
const char *fs_cn_cmp_label(fs_cn_cmp c, fs_lang lang);

/* ---- the decision ---- */

typedef enum {
    FS_CN_NOOP = 0,    /* same hash: nothing to do */
    FS_CN_OFFER,       /* the sync may be offered (one confirmation) */
    FS_CN_NEEDS_FORCE, /* offered only to a user who forces it: two confirmations; force_mask says why */
    FS_CN_REFUSED,     /* never offered; reason says why */
} fs_cn_action;

typedef enum {
    FS_CN_R_NONE = 0,
    FS_CN_R_BAD_DEST,         /* the destination fails the CTRNAND whitelist */
    FS_CN_R_DISABLED,         /* the config switch is off */
    FS_CN_R_NO_SD_FILE,
    FS_CN_R_SD_NOT_FIRM,      /* not a valid FIRM (incl. boot9strap): never forceable */
    FS_CN_R_NOT_RECOGNISED,   /* not Luma / not GodMode9: never forceable */
    FS_CN_R_CTR_UNREADABLE,   /* read-only first: no read, no write */
    FS_CN_R_NO_LUMA,          /* running Luma not detected */
    FS_CN_R_BATTERY_LOW,
    FS_CN_R_BATTERY_UNKNOWN,
    FS_CN_R_SPACE_LOW,
    FS_CN_R_SPACE_UNKNOWN,
} fs_cn_reason;

#define FS_CN_FORCE_RUNNING_OLDER 1u /* the running Luma is older than the SD boot.firm: it has not booted yet */
#define FS_CN_FORCE_OPTOUT 2u        /* the opt-out file is there */
#define FS_CN_FORCE_RUNNING_NEWER 4u /* the running Luma is newer than the SD one: the SD file is not what booted */
#define FS_CN_FORCE_VERSION_UNKNOWN 8u /* the SD or the running version cannot be compared */
#define FS_CN_FORCE_ALL 15u

typedef struct {
    fs_cn_action action;
    fs_cn_reason reason;  /* for FS_CN_REFUSED */
    unsigned force_mask;  /* for FS_CN_NEEDS_FORCE */
} fs_cn_decision;

#define FS_CN_SPACE_MARGIN (1024ull * 1024ull)

fs_cn_decision fs_cn_decide(const fs_cn_input *in);

/* Whether Y ("Sync SD to CTRNAND") is lit for one file: whenever CTRNAND differs from the SD, is missing or could not be read,
 * also when fs_cn_decide refuses the copy, so that pressing Y says why instead of a grey button with no reason. (An offer or a
 * force is only ever decided for DIFFERS or MISSING.) Never for a file that is already the same or has nothing on the SD.
 * Lighting Y writes nothing: the sync reads and decides again before asking. */
bool fs_cn_sync_button(fs_cn_cmp cmp);

/* One CTRNAND file after a check, as the app keeps it (app.h fs_cn_item), for the two functions below. */
typedef struct {
    bool checked;      /* false: its sync is off (or config.ini failed): nothing to show */
    fs_cn_comp comp;
    const char *dest;  /* the CTRNAND path, "/boot.firm" */
    fs_cn_cmp cmp;
    fs_cn_decision dec;
} fs_cn_state;

/* Y lit: some checked file has fs_cn_sync_button(cmp). */
bool fs_cn_any_button(const fs_cn_state *s, size_t n);

/* Why the files were not copied: "nand:<dest>: <why>" per checked file, one space apart ("already the same as the SD" for a
 * no-op, else fs_cn_reason_message). `only_refused`: only the refused files that lit Y (after a sync that copied the other
 * one). Cut to `cap`, always terminated. True when a refused file was among them, even one that did not fit: the notice is
 * then an error, shown in full. cap 0: nothing written, false. */
bool fs_cn_explain(fs_lang lang, const fs_cn_state *s, size_t n, bool only_refused, char *out, size_t cap);

/* The battery rule alone (percent; else the PTM band when its lower bound, 0/1/6/11/31/61 %, is at least min_percent and the
 * band is 4 or 5; the charger exempts both, only when its state was read): below min and no charger -> refused. Unknown readings -> refused. */
fs_cn_reason fs_cn_battery_check(const fs_cn_battery *b, int min_percent);

/* Right before each write: what is on the console now (`now`) against what the user confirmed (`planned`).
 * `forced` = the user gave the second confirmation. OK only if the SD file and the CTRNAND file are as planned, the
 * decision now still allows a write, and no force reason is new. Component and destination must be the same too. */
typedef enum {
    FS_CN_RECHECK_OK = 0,
    FS_CN_RECHECK_SD_CHANGED,
    FS_CN_RECHECK_CTR_CHANGED,
    FS_CN_RECHECK_NOT_ALLOWED, /* the decision now is noop / refused / needs a force the user did not give */
    FS_CN_RECHECK_DEST_CHANGED, /* another component or another destination path than the one confirmed */
} fs_cn_recheck_result;
fs_cn_recheck_result fs_cn_recheck(const fs_cn_input *planned, const fs_cn_input *now, bool forced);

const char *fs_cn_reason_message(fs_cn_reason r, fs_cn_comp comp, fs_lang lang);
/* The sentence for one FS_CN_FORCE_* bit, into buf (it names the SD and the running versions when it needs them). */
const char *fs_cn_force_message(unsigned bit, const fs_version_t *sd, const fs_version_t *running, fs_lang lang, char *buf, size_t n);
const char *fs_cn_recheck_message(fs_cn_recheck_result r, fs_lang lang);

/* Free space as the second re-check sees it: the <dest>.tmp already written takes `tmp_size` of the free bytes, and fs_cn_decide
 * counts the .tmp itself in what it needs, so the .tmp is added back (saturating) rather than counted twice. */
uint64_t fs_cn_free_with_tmp(uint64_t free_bytes, uint64_t tmp_size);

/* What to do after the swap, when the file now at <dest> is read back. `target_existed`: a CTRNAND file was replaced (so a
 * .bak holds it). */
typedef enum {
    FS_CN_POST_OK = 0,       /* read back, hash equal: done */
    FS_CN_POST_RESTORE,      /* read back, hash differs, a file was replaced: <dest> -> <dest>.tmp, then <dest>.bak -> <dest> */
    FS_CN_POST_REMOVE_NEW,   /* read back, hash differs, nothing was replaced: <dest> -> <dest>.tmp, CTRNAND has no file again */
    FS_CN_POST_UNKNOWN,      /* the read failed: the state is unknown, NAND is not touched */
} fs_cn_post;
fs_cn_post fs_cn_postcheck(bool read_ok, bool hash_equal, bool target_existed);

#endif
