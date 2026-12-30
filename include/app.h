/* The app's state and its two flows: check for updates and download them into tmp/.
 * The one mutable state of the program lives in fs_app (AGENTS.md: no other globals). */
#ifndef FIRMSYNC_APP_H
#define FIRMSYNC_APP_H

#include "core/msgfmt.h"
#include <stdbool.h>
#include <stddef.h>
#include <time.h>

#include "core/apps.h"
#include "core/config.h"
#include "core/github.h"
#include "fsutil.h"
#include "core/gm9_install.h"
#include "core/luma_install.h"
#include "core/marker.h"
#include "core/pick.h"
#include "core/ui_view.h"
#include "core/release_plan.h"
#include "core/selfupdate.h"
#include "core/ratelimit.h"
#include "core/state.h"
#include "core/version.h"
#include "net.h"
#include "core/ctrnand.h"
#include "core/t3x.h"
#include "core/udb_icons.h"
#include "work.h"

#define FS_CONFIG_PATH "sdmc:/3ds/firmsync/config.ini"
#define FS_APPS_PATH "sdmc:/3ds/firmsync/apps.ini"
#define FS_GITHUB_TOKEN_PATH "sdmc:/3ds/firmsync/github-token.txt" /* only read, never written */
#define FS_STATE_PATH "sdmc:/3ds/firmsync/state.json"

/* Called by fs_app_check before each item (done is 1-based). Returning false cancels the rest of the check. */
typedef bool (*fs_check_step_fn)(void *ctx, int done, int total, const char *name);

typedef enum {
    FS_CS_UNKNOWN = 0, /* not checked yet */
    FS_CS_UP_TO_DATE,
    FS_CS_UPDATE,      /* a newer (or unknown) release exists */
    FS_CS_DOWNLOADED,  /* downloaded, unpacked and validated in tmp/ */
    FS_CS_ERROR,
} fs_comp_status;

typedef struct {
    const char *name;    /* "Luma3DS", "GodMode9" */
    fs_component kind;
    const char *repo;    /* "LumaTeam/Luma3DS" */
    const char *pattern; /* asset name pattern */
    bool enabled;
    bool have_sd;        /* version found in the SD file */
    fs_version_t sd;
    bool checked;
    fs_release_t latest;
    fs_comp_status status;
    fs_notes notes;      /* of `latest`, while it is an update; owned */
    char error[FS_MSG_MAX];
    char tmp_dir[FS_PATH_MAX]; /* where the last download was unpacked */
    int files;                 /* files written there */
} fs_comp;

/* Run-time state of one apps.ini entry (the entry itself is app->cfg.apps[i]). */
typedef struct {
    bool present;                     /* a file exists at its path */
    uint8_t sha256[FS_SHA256_SIZE];   /* of that file (zeros when it could not be read) */
    char installed_tag[FS_STATE_TAG_MAX]; /* from state.json while the hash still matches, "" unknown */
    bool checked;                     /* GitHub answered for this check */
    bool blocked;                     /* its path is the running FirmSync: never checked or installed */
    bool failed;                      /* the last check of it failed: `error` says why */
    fs_release_t latest;              /* the release (its .3dsx when it has one, else its .cia) */
    fs_release_t latest_cia;          /* its .cia, valid when has_cia */
    uint64_t cia_title;               /* the title ID the last check asked AM about; 0 = none (kept when a later check fails) */
    bool has_3dsx, has_cia;           /* the app's format wants it and the release has it */
    fs_part_status part3, part_cia;   /* status of each format */
    fs_app_status status;             /* valid when checked: the two combined */
    fs_notes notes;                   /* of `latest`, while there is an update (or the version is unknown); owned: a copy of the record moves it */
    char error[FS_MSG_MAX];
    /* a CIA downloaded to tmp/ and validated, waiting for the confirmation and the install */
    bool cia_ready;
    bool cia_needs_reinstall;         /* AM refused: same or older version; the user decides */
    bool cia_kept;                    /* the old copy was removed and the install failed: the file in tmp stays for a retry */
    char cia_kept_tag[FS_TAG_MAX];    /* the release that file belongs to */
    char cia_path[FS_PATH_MAX];
    uint64_t cia_title_id;
    uint16_t cia_title_version;
    uint64_t cia_size;
    bool needs_pick;                  /* the release has several files for a pattern: the user chooses (fs_app_pick_prepare) */
    char zip_no_cia_tag[FS_TAG_MAX];  /* the release whose zip a check read and found no CIA in: not downloaded again in this run */
    bool has_zip;                     /* format = zip and the release has its zip (latest and latest_cia are that zip) */
    unsigned keep_conflicts;          /* kept files waiting for the user's answer (settings sync; 0 = none). Never set under dry_run */
    char keep_first[4][96];           /* the first of them (names cut at 95 bytes: for the question only, not a path to use) */
    char keep_more[24];               /* "+N more" when there are more than four */
    bool extras_fresh;                /* only between the install and the CIA reinstall question: the app was not installed when it began (extras replace, not .new). Set when an install starts, cleared when it ends or the question is declined */
} fs_app_rt;

/* Why the last install step failed: what only concerns that app, or something every other app would hit too. */
typedef enum {
    FS_FAIL_NONE = 0,
    FS_FAIL_APP,     /* no asset, validation, AM refusal: the next app can go on */
    FS_FAIL_NETWORK, /* no connection, a cut or cancelled transfer */
    FS_FAIL_RATE,    /* the site is limiting requests (HTTP 403/429) */
    FS_FAIL_SD,      /* the SD card could not be written */
    FS_FAIL_MEMORY,  /* out of memory */
} fs_fail_kind;

/* FirmSync's own update (src/self.c). */
typedef struct {
    bool repo_ok;      /* FIRMSYNC_SELF_REPO passed the repository rules */
    bool enabled;      /* an update could run here: repo ok and, for a .3dsx, the running file may be replaced */
    bool as_cia;       /* running installed from the HOME Menu (a CIA), not as a .3dsx */
    char version[24];  /* the running build's version */
    char repo[FS_REPO_MAX];
    char off[260];     /* why it is off, "" when it is not */
    bool attempted;    /* a request was made this check (the repository is valid and GitHub was not already limited) */
    bool checked;      /* GitHub answered for FirmSync's repository this run */
    bool romfs_lost;   /* romfs did not reopen after the write over the running .3dsx: restart FirmSync */
    char romfs_error[160];
    char error[FS_MSG_MAX];   /* the check failed: why */
    fs_self_check check;
    bool installed;    /* an update was installed during this run: restart FirmSync */
} fs_self_rt;

/* One CTRNAND file as the last read-only check saw it (src/app_ctrnand.c, milestone 6). */
typedef struct {
    fs_cn_input in;        /* the planned sync: SD file, CTRNAND file, battery, space, running Luma */
    uint32_t ctr_code;     /* Result of the failed CTRNAND read (0 when none) */
    bool checked;          /* the fields below are valid */
    fs_cn_cmp cmp;
    fs_cn_decision dec;
    char src[FS_PATH_MAX]; /* the SD file */
} fs_cn_item;

typedef struct {
    fs_lang lang; /* interface language: config.ini [general] language, English by default */
    fs_config_t cfg;
    bool cfg_ok;
    char cfg_error[FS_MSG_MAX];
    bool luma_running;
    fs_version_t running;
    fs_comp comps[2]; /* [0] Luma3DS, [1] GodMode9 */
    int rate_remaining; /* -1 unknown */
    bool token_bad;     /* github-token.txt cannot be used (said after each check) */
    time_t last_check;  /* when the last check got an answer, 0 = never */
    bool net_ready;
    /* Step hook of fs_app_check: called before each item with its 1-based number, the total and its name; false = cancel.
     * check_net / check_ctx go to the release queries (false aborts the request; the callback sets check_cancelled first).
     * All NULL / false by default; read only while fs_app_check or fs_app_check_app runs (check_active), so every other caller behaves as before. */
    fs_check_step_fn check_step;
    fs_net_progress check_net;
    void *check_ctx;
    bool check_cancelled;
    bool check_active;  /* true only inside fs_app_check and fs_app_check_app: the hook fields above are read only then */
    unsigned work_done, work_total; /* files done in a long run, set only while busy_tick runs; total 0 = nothing to count */
    fs_work_fn busy_tick; /* keeps the screen alive while fs_app_work waits outside a check; NULL = nobody draws */
    void *busy_ctx;
    unsigned message_seq; /* bumped by every say(): the UI shows a long error once per message, even when the text repeats */
    char message[FS_MSG_MAX];
    bool message_is_error;
    bool state_ok;         /* state.json absent or parsed; false = unreadable: never written */
    fs_state_t state;      /* state.json: what FirmSync installed (empty when missing or broken) */
    bool cia_heads_dirty;  /* a check read a new .cia header: saved to state.json once, at the end of the check */
    char apps_error[FS_MSG_MAX];  /* why apps.ini was not loaded, "" = loaded or absent */
    fs_udb_t *udb;         /* Universal-DB's data file, downloaded and parsed once per check (NULL between checks) */
    int udb_state;         /* 0 not asked this check, 1 downloaded, 2 failed: udb_error says why */
    char udb_error[200];
    fs_app_rt apps[FS_APPS_MAX]; /* parallel to cfg.apps[0..napps-1] */
    /* the extra files of the app the confirmation is about (fs_app_plan_extras) */
    int extras_state;            /* 0 the app has none, 1 a plan, 2 refused: extras_error says why */
    unsigned extras_files;       /* to be written (replacements and conflicts included) */
    unsigned extras_replaced;    /* of those, existing files an install replaces (each kept once as .bak) */
    unsigned extras_conflicts;
    char extras_error[320];
    fs_fail_kind fail_kind;      /* set by fs_app_install_app and fs_app_prepare_cia (FS_FAIL_NONE on success) */
    fs_pick_set *pick;           /* the candidate files of app `pick_app` (heap, fs_app_pick_prepare), NULL = none */
    int pick_app;
    char *rel_json;              /* the release answer fs_app_pick_prepare fetched: the re-check after the picker reuses it (one query per repo per action) */
    char rel_url[300];
    struct fs_zip_job *zjob;     /* the downloaded zip of app `zjob_app`, planned and waiting for the confirmation (heap) */
    int zjob_app;
    fs_self_rt self;
    char self_argv0[FS_PATH_MAX]; /* the running FirmSync's path ("" = not an sdmc:/ path), kept so a new apps.ini entry is checked too */
    fs_cn_item cn[2];             /* CTRNAND sync, [0] Luma3DS boot.firm, [1] GodMode9 payload (milestone 6) */
    unsigned keep_saved, keep_applied; /* kept settings: files the last sync (or answer) wrote to extras / back to the SD */
} fs_app;

void fs_app_init(fs_app *app);
void fs_app_exit(fs_app *app);

/* One GitHub query per enabled component. */
/* Logs once that GitHub refused the token, and marks it (token_bad). Called after every request round. */
void fs_app_token_note(fs_app *app);
void fs_app_check(fs_app *app);

/* Downloads, verifies, unpacks and validates component `i` into sdmc:/3ds/firmsync/tmp/. */
bool fs_app_download(fs_app *app, int i, fs_net_progress progress, void *ctx);

/* ---- Luma3DS on the SD (milestone 5): after fs_app_download of component 0 ---- */

typedef struct {
    fs_luma_plan plan;
    fs_ready_marker marker;
    uint8_t *data[FS_LUMA_NFILES]; /* the files of tmp/, as hashed for the plan */
    size_t len[FS_LUMA_NFILES];
    bool have_sd;                  /* the SD boot.firm is Luma: its version */
    fs_version_t sd;
    bool force_not_luma;           /* what this job was prepared with (a parameter, never kept between jobs) */
} fs_luma_job;

/* Reads the ready marker and the files of tmp/, re-hashes them, looks at the SD and builds the plan. `job` is zeroed first.
 * False only when it could not even be prepared (out of memory, no checked release); then app->message says why. A
 * refusal is a true return with job->plan.verdict set. Writes nothing. Free the job with fs_app_luma_job_free. */
bool fs_app_luma_prepare(fs_app *app, bool force_not_luma, fs_luma_job *job);
/* Executes the plan, files in plan order (boot.firm last), each through the safe-write function with the planned SHA-256,
 * after checking that its destination still is what the plan saw. Records state.json (not under dry_run). App->message
 * says "N of M written" and names the failing file when it stops partway. */
bool fs_app_luma_install(fs_app *app, fs_luma_job *job);
void fs_app_luma_job_free(fs_luma_job *job);

/* ---- GodMode9 on the SD (milestone 7): after fs_app_download of component 1 ---- */

typedef struct {
    fs_gm9_plan plan;              /* ~75 KB */
    fs_ready_marker marker;        /* ~37 KB */
    fs_gm9_file_in *folder;        /* the release's gm9/ files as read (heap), job->nfolder of them */
    size_t nfolder;
    uint8_t *firm;                 /* GodMode9.firm and its .sha as read from tmp/ */
    size_t firm_len;
    uint8_t *sha;
    size_t sha_len;
    bool have_sd;                  /* the SD payload is GodMode9: its version */
    fs_version_t sd;
    bool force_not_gm9;            /* what this job was prepared with (a parameter, never kept between jobs) */
} fs_gm9_job;

/* Reads the ready marker, the payload and the gm9/ files of tmp/ (hashes only for the folder), looks at the SD and at
 * state.json's previous release hashes and builds the plan. `job` is zeroed first. False only when it could not even be
 * prepared (out of memory, nothing checked); then app->message says why. A refusal is a true return with a verdict. Writes
 * nothing. Free the job with fs_app_gm9_job_free. */
bool fs_app_gm9_prepare(fs_app *app, bool force_not_gm9, fs_gm9_job *job);
/* Executes the plan: the gm9/ files in plan order, the payload LAST, each through the safe-write function with the planned
 * SHA-256, after checking that its destination still is what the plan saw. Never deletes. Records state.json (not under
 * dry_run), the conflicts go to the log and app->message. "N of M written" when it stops partway. */
bool fs_app_gm9_install(fs_app *app, fs_gm9_job *job);
void fs_app_gm9_job_free(fs_gm9_job *job);

/* True when the app's status offers an install or update (checked, and not up to date). */
bool fs_app_install_offered(const fs_app *app, int i);

/* Tells the app which file is running (argv[0], when it is an sdmc:/ path, else NULL): an app whose
 * path is that file is shown as an error and never installed. Call after fs_app_init. */
void fs_app_set_self(fs_app *app, const char *argv0);

/* Downloads app `i` of apps.ini into memory (size and GitHub digest checked), writes its .3dsx
 * through the safe-write function and records it in state.json. Under dry_run nothing is renamed
 * and state.json is not written. */
bool fs_app_install_app(fs_app *app, int i, fs_net_progress progress, void *ctx);

/* Looks at sdmc:/3ds/firmsync/extras/<name>/ (read-only) and works out what would be copied if app `i` were installed
 * now, for the confirmation: sets app->extras_state, extras_files, extras_conflicts and extras_error. */
void fs_app_plan_extras(fs_app *app, int i);

/* ---- zip apps (format = zip) and the several-files picker ---- */

/* The release of app `i` has several files for one of its patterns and none is chosen: it is not installed until the user
 * picks (X on the app) or writes the exact name in apps.ini. */
bool fs_app_needs_pick(const fs_app *app, int i);
/* Asks the release again and lists the candidates (app->pick, for app `i`); false with app->message set when it could not. */
bool fs_app_pick_prepare(fs_app *app, int i);
/* Writes the marked files into apps.ini (see fs_appslist_apply_picks), reloads it and checks the sections of that repo
 * again. An explicit user action: written under dry_run too. False, with app->message set, when nothing was written. */
bool fs_app_pick_apply(fs_app *app, int i, const fs_pick_mark *marks, size_t n);
void fs_app_pick_free(fs_app *app);

/* The app is a zip app and its release has the zip. */
bool fs_app_zip_offered(const fs_app *app, int i);
/* Downloads the zip into memory (size and digest checked), lists and plans it (nothing is written), unpacks its CIA to
 * tmp/ and validates it, and refuses a title ID another section installed. After it, fs_app_zip_confirm_fill has what the
 * confirmation shows. False, with the reason in app->message, when it is not installable. Under dry_run too. */
bool fs_app_prepare_zip(fs_app *app, int i, fs_net_progress progress, void *ctx);
bool fs_app_zip_ready(const fs_app *app, int i);
/* Fills what the confirmation of the prepared zip shows (strings point into `app`, valid until the zip is discarded). */
bool fs_app_zip_confirm_fill(const fs_app *app, int i, fs_ui_zip_confirm *c);

/* The app's CIA is part of this install (the release has one and it is offered). */
bool fs_app_cia_offered(const fs_app *app, int i);

/* Downloads the CIA to tmp/ (streamed, never in memory) and validates it, so the confirmation can show its title ID,
 * version and size. False, with the reason in app->message, when it is not installable. Under dry_run too. */
bool fs_app_prepare_cia(fs_app *app, int i, fs_net_progress progress, void *ctx);

/* After fs_app_install_app: AM refused because that version (or a newer one) is installed. The user may
 * confirm a reinstall (the installed copy is removed first: its system-save data would be lost) or not. */
bool fs_app_cia_needs_reinstall(const fs_app *app, int i);
/* A CIA kept in tmp after a failed reinstall, still the latest release: install it again without downloading. */
bool fs_app_cia_kept(const fs_app *app, int i);
bool fs_app_cia_reinstall(fs_app *app, int i);
void fs_app_cia_discard(fs_app *app, int i); /* drops the downloaded CIA */

/* ---- FirmSync's own update (docs/superpowers/specs/2026-12-09-udb-browser-self-update-design.md § 2) ---- */

/* Call once after fs_app_set_self: `repo` is the build's FIRMSYNC_SELF_REPO, `version` FIRMSYNC_VERSION. `have_title`
 * and `title_id` are the program ID the system reports for the running process (have_title false = it could not be
 * read): only FirmSync's own title ID makes it a CIA run; otherwise a .3dsx argv[0] is needed; otherwise self-update is
 * off. A bad repository, or a .3dsx whose own path may not be replaced, turns it off too (app->self.off says why; the
 * log too). Decided by fs_self_plan_make. */
void fs_app_self_init(fs_app *app, const char *repo, const char *version, bool have_title, uint64_t title_id);
/* One request (GET /releases/latest) for FirmSync's repository, decided by fs_self_decide. Only
 * fs_app_self_check_at_launch calls it: the A check no longer asks about FirmSync (spec 2026-12-11-busy-nav-self-launch). */
void fs_app_self_check(fs_app *app);
/* Start-up: fs_app_self_check with the network hook (check_net/check_ctx, B cancels) set by the caller. B counts as
 * "not asked" (no error); a failed request puts its line on the status line. Skipped when the network did not start. */
void fs_app_self_check_at_launch(fs_app *app);
/* A newer, usable release is known and the update can run here. */
bool fs_app_self_available(const fs_app *app);
/* The file the update would replace: the running .3dsx's path, or NULL for the CIA (HOME Menu). */
const char *fs_app_self_dest(const fs_app *app);
/* Downloads the asset, checks size, GitHub's SHA-256 and the file itself, and replaces the running .3dsx through the
 * safe-write function (the .bak is kept), or installs the CIA over the installed FirmSync through AM (only FirmSync's own
 * title ID passes; never delete-first). Under dry_run everything but the final write runs. False with app->message set. */
bool fs_app_self_update(fs_app *app, fs_net_progress progress, void *ctx);

/* ---- kept settings (apps.ini `keep`, core/keep.h): synced after each check and each install ---- */

/* Syncs the kept files of app `i` (-1 = every app) between the SD and extras/<section>/: only enabled apps installed according to
 * local facts (.3dsx at its path, CIA title in AM, zip files recorded), never the network. The CIA's title ID comes from its
 * record, the last check or the cached release head (fs_apps_installed_title). An app that is not is logged as skipped.
 * Writes what the decision table says and records it in state.json (once, at the end); a file both sides changed is NOT
 * written: it becomes a pending question (fs_app_keep_conflicts). A refusal or failure goes to the log and app->message and
 * the other apps go on. Under dry_run: plans and logs only, no record, no question. Sets keep_saved / keep_applied. */
void fs_app_keep_sync(fs_app *app, int i);
/* The apps (indexes, at most `max`) with questions waiting; returns how many. */
int fs_app_keep_conflicts(const fs_app *app, int *apps, int max);
/* What the question for app `i` shows: a heading, at most 4 files and "+N more" (strings point into `app`); at most `max` lines. */
void fs_app_keep_lines(const fs_app *app, int i, const char **lines, int max, int *n);
/* The answer for app `i`: the plan is made again from what is on the disks now and applied with `choice`; only items that still
 * are conflicts take it (SAVED = extras -> SD, CONSOLE = SD -> extras), the others go as in the sync. NONE ("Later") writes and
 * records nothing. */
void fs_app_keep_resolve(fs_app *app, int i, fs_keep_choice choice);

/* A limit or HTTP error answer in words (shared by the checks). */
void fs_app_explain_http(fs_lang lang, fs_source_kind kind, long status, const fs_rate_info *info, bool limited, char *out, size_t outlen);

/* Puts a line on the bottom of the screen (and in the log). */
void fs_app_notice(fs_app *app, bool error, const char *msg);

/* Switches the interface language and saves it in config.ini through the safe-write function
 * (the rewritten file must parse before it is written). The language changes even when saving
 * fails; the message says so. */
void fs_app_set_language(fs_app *app, fs_lang lang);

/* ---- Universal-DB browser (config.ini [apps] universal_db_browser) ---- */

/* Turns the browser on or off and saves it in config.ini through the safe-write function (parse before write).
 * An explicit user action: written even under dry_run. False, with app->message set, when it could not be saved
 * (the switch is then left as it was). */
bool fs_app_set_browser(fs_app *app, bool on);
bool fs_app_set_sound(fs_app *app, bool on); /* the same for the menu sounds (config.ini [general] sound) */

/* Downloads Universal-DB's data file once and keeps the parsed tree (NULL when it fails: app->message says why).
 * fs_app_udb_close frees it; call it when the browser is left. */
const fs_udb_t *fs_app_udb_open(fs_app *app, fs_net_progress progress, void *ctx); /* progress may be NULL; false from it cancels */
void fs_app_udb_close(fs_app *app);

/* Universal-DB's icon sheets. Each one was checked by fs_t3x_check; `data` is malloc'd (free with fs_udb_sheets_free). */
typedef struct { uint8_t *data; size_t len; fs_t3x_info info; } fs_udb_sheet;

/* Fetches Universal-DB's info file (one query), then for each sheet uses the SD copy when it matches sheets.json
 * (size, SHA-256, current revision, valid) or downloads it, checks it and, unless dry_run, writes it through
 * fs_safe_write; sheets.json is written last, only when every sheet is ready. Stops at the first sheet that is not
 * ready (later ones would shift the global icon index). Returns how many are ready, in order (0 on any failure:
 * the log says why; the browser then shows placeholders). `progress` may be NULL. The caller frees with
 * fs_udb_sheets_free(out, ret) using the RETURN value: entries from ret on are not initialised. */
int fs_app_udb_sheets(fs_app *app, fs_udb_sheet *out, int max, fs_net_progress progress, void *ctx);
void fs_udb_sheets_free(fs_udb_sheet *s, int n);

/* Appends the Universal-DB entry `slug` to apps.ini (new section named after `title`, copied to `name`), through the
 * safe-write function after the result parsed; reloads apps.ini. An explicit user action: written even under dry_run.
 * Returns the index of the new app, or -1 with app->message set. */
int fs_app_apps_add(fs_app *app, const char *slug, const char *title, char name[FS_APP_NAME_MAX]);

/* Removes app `i`'s section from apps.ini (the installed app stays), same rules; reloads apps.ini. */
bool fs_app_apps_remove(fs_app *app, int i);

/* Asks the release source about app `i` only (the Universal-DB tree opened above is reused). True when it answered. */
bool fs_app_check_app(fs_app *app, int i);

/* Runs a long read or hash on the worker and keeps the screen alive: with check_net while a check is active (B is noted, the job
 * still ends), else with busy_tick. Without either (start-up, the text console) it runs right here. `job` gets everything it
 * needs in `arg` and must not touch `app`. */
void fs_app_work(fs_app *app, fs_work_fn job, void *arg);
/* SHA-256 of a buffer, through fs_app_work. */
void fs_app_hash(fs_app *app, const void *data, size_t len, uint8_t out[FS_SHA256_SIZE]);

/* Indices of the apps "Install everything missing" would install (checked, not installed, offered), in file order;
 * the return value is the count, even past outmax. */
size_t fs_app_missing(const fs_app *app, size_t *out, size_t outmax);
/* The same for "Update all": the installed apps with an update. Not the ones whose version, or that of one of their parts, is unknown. */
size_t fs_app_updates(const fs_app *app, size_t *out, size_t outmax);

/* ===== CTRNAND sync (milestone 6, src/app_ctrnand.c) ===================================================== */

/* Reads the SD files and CTRNAND (READ-ONLY), the battery, the free space and the running Luma, and fills app->cn[]. Called
 * after every check, after a Luma install and after config.ini is rewritten; never writes anything. Milestone 7 calls it
 * after it installs the GodMode9 payload on the SD, so the card compares the new file. */
void fs_app_cn_check(fs_app *app);

/* The card note of component `i`: "CTRNAND: same as SD". False (empty note) when the sync is off or there is nothing to say. */
bool fs_app_cn_note(const fs_app *app, int i, char *out, size_t n, bool *ok);

/* Y is lit: some file can be offered (plain or forced), or differs / is missing / is unreadable and the copy is refused, so
 * pressing Y explains why (core/ctrnand.c fs_cn_sync_button). */
bool fs_app_cn_offered(const fs_app *app);

/* Shows one confirmation; true = the user said yes. `danger` marks the dialog as the dangerous kind. */
typedef bool (*fs_cn_ask_fn)(void *ctx, const char *title, const char *const *lines, int n, bool danger);
/* Shows a text the user must be able to read in full (a failure that needs action) and waits for B. */
typedef void (*fs_cn_show_fn)(void *ctx, const char *const *lines, int n);

/* The Y action: per file a fresh check, the confirmation (and a second one when a force is needed), the safe write, the
 * state.json record. Stops at the first failure; every file gets a log line. The result sentence is the app message. */
void fs_app_cn_sync(fs_app *app, fs_cn_ask_fn ask, fs_cn_show_fn show, void *ctx);

#endif
