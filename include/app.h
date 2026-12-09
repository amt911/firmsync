/* The app's state and its two flows: check for updates and download them into tmp/.
 * The one mutable state of the program lives in fs_app (AGENTS.md: no other globals). */
#ifndef FIRMSYNC_APP_H
#define FIRMSYNC_APP_H

#include <stdbool.h>
#include <time.h>

#include "core/apps.h"
#include "core/config.h"
#include "core/github.h"
#include "core/release_plan.h"
#include "core/state.h"
#include "core/version.h"
#include "net.h"

#define FS_CONFIG_PATH "sdmc:/3ds/firmsync/config.ini"
#define FS_APPS_PATH "sdmc:/3ds/firmsync/apps.ini"
#define FS_STATE_PATH "sdmc:/3ds/firmsync/state.json"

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
    char error[200];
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
    fs_release_t latest;
    fs_app_status status;             /* valid when checked */
    char error[200];
} fs_app_rt;

typedef struct {
    fs_lang lang; /* interface language: config.ini [general] language, English by default */
    fs_config_t cfg;
    bool cfg_ok;
    char cfg_error[288];
    bool luma_running;
    fs_version_t running;
    fs_comp comps[2]; /* [0] Luma3DS, [1] GodMode9 */
    int rate_remaining; /* -1 unknown */
    time_t last_check;  /* when the last check got an answer, 0 = never */
    bool net_ready;
    char message[240];
    bool message_is_error;
    bool state_ok;         /* state.json absent or parsed; false = unreadable: never written */
    fs_state_t state;      /* state.json: what FirmSync installed (empty when missing or broken) */
    char apps_error[448];  /* why apps.ini was not loaded, "" = loaded or absent */
    uint8_t *udb_json;     /* Universal-DB's data file, downloaded once per check (NULL between checks) */
    size_t udb_len;
    int udb_state;         /* 0 not asked this check, 1 downloaded, 2 failed: udb_error says why */
    char udb_error[200];
    fs_app_rt apps[FS_APPS_MAX]; /* parallel to cfg.apps[0..napps-1] */
} fs_app;

void fs_app_init(fs_app *app);
void fs_app_exit(fs_app *app);

/* One GitHub query per enabled component. */
void fs_app_check(fs_app *app);

/* Downloads, verifies, unpacks and validates component `i` into sdmc:/3ds/firmsync/tmp/. */
bool fs_app_download(fs_app *app, int i, fs_net_progress progress, void *ctx);

/* True when the app's status offers an install or update (checked, and not up to date). */
bool fs_app_install_offered(const fs_app *app, int i);

/* Tells the app which file is running (argv[0], when it is an sdmc:/ path, else NULL): an app whose
 * path is that file is shown as an error and never installed. Call after fs_app_init. */
void fs_app_set_self(fs_app *app, const char *argv0);

/* Downloads app `i` of apps.ini into memory (size and GitHub digest checked), writes its .3dsx
 * through the safe-write function and records it in state.json. Under dry_run nothing is renamed
 * and state.json is not written. */
bool fs_app_install_app(fs_app *app, int i, fs_net_progress progress, void *ctx);

/* Switches the interface language and saves it in config.ini through the safe-write function
 * (the rewritten file must parse before it is written). The language changes even when saving
 * fails; the message says so. */
void fs_app_set_language(fs_app *app, fs_lang lang);

#endif
