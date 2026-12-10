/* CTRNAND sync rules, pure (spec § Comprobación extra antes de sincronizar Luma a CTRNAND; AGENTS.md § Console safety):
 * which CTRNAND paths FirmSync may write, how the CTRNAND file compares with the SD one, and whether a sync is offered,
 * refused or needs the user's forcing. Nothing here touches the console: src/fsutil.c reads CTRNAND and writes it. */
#ifndef FIRMSYNC_CORE_CTRNAND_H
#define FIRMSYNC_CORE_CTRNAND_H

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

typedef enum { FS_CN_TMP, FS_CN_BAK, FS_CN_BAK_OLD } fs_cn_sibling_kind;
/* "<path>.tmp", "<path>.bak" or "<path>.bak.old" into out; false when `path` fails fs_cn_dest_check or the result does not
 * fit in n bytes or in FS_PATH_MAX. Those three names are the only other files the NAND write ever touches. */
bool fs_cn_sibling(fs_cn_comp comp, const char *path, fs_cn_sibling_kind kind, char *out, size_t n);

/* ---- what the check saw ---- */

typedef enum { FS_CN_READ_OK = 0, FS_CN_READ_ABSENT, FS_CN_READ_FAILED } fs_cn_read;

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
    bool recognised;                /* it carries "Luma3DS v<ver>" / "GodMode9 v<ver>" for this component */
    fs_version_t version;           /* valid when recognised */
} fs_cn_sd;

typedef struct {
    int percent;          /* MCU battery percent 0-100, -1 = the read failed */
    int band;             /* PTM level 0-5, -1 = unknown (only used when percent is unknown) */
    bool charging_known;  /* the adapter state was read */
    bool charger;         /* adapter connected (valid when charging_known) */
} fs_cn_battery;

typedef struct {
    fs_cn_comp comp;
    bool sync_enabled;          /* [luma] ctrnand_sync / [godmode9] ctrnand_payload_sync */
    fs_cn_sd sd;
    fs_cn_ctr ctr;
    bool luma_running;          /* svcGetSystemInfo(0x10000) answered */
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

typedef struct {
    fs_cn_action action;
    fs_cn_reason reason;  /* for FS_CN_REFUSED */
    unsigned force_mask;  /* for FS_CN_NEEDS_FORCE */
} fs_cn_decision;

#define FS_CN_SPACE_MARGIN (1024ull * 1024ull)

fs_cn_decision fs_cn_decide(const fs_cn_input *in);

/* The battery rule alone: below min and no charger -> refused. Unknown readings -> refused. */
fs_cn_reason fs_cn_battery_check(const fs_cn_battery *b, int min_percent);

/* Right before each write: what is on the console now (`now`) against what the user confirmed (`planned`).
 * `forced` = the user gave the second confirmation. OK only if the SD file and the CTRNAND file are as planned, the
 * decision now still allows a write, and no force reason is new. */
typedef enum {
    FS_CN_RECHECK_OK = 0,
    FS_CN_RECHECK_SD_CHANGED,
    FS_CN_RECHECK_CTR_CHANGED,
    FS_CN_RECHECK_NOT_ALLOWED, /* the decision now is noop / refused / needs a force the user did not give */
} fs_cn_recheck_result;
fs_cn_recheck_result fs_cn_recheck(const fs_cn_input *planned, const fs_cn_input *now, bool forced);

const char *fs_cn_reason_message(fs_cn_reason r, fs_cn_comp comp, fs_lang lang);
const char *fs_cn_force_message(unsigned bit, fs_lang lang); /* one FS_CN_FORCE_* bit */
const char *fs_cn_recheck_message(fs_cn_recheck_result r, fs_lang lang);

#endif
