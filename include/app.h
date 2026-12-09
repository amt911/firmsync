/* The app's state and its two flows: check for updates and download them into tmp/.
 * The one mutable state of the program lives in fs_app (AGENTS.md: no other globals). */
#ifndef FIRMSYNC_APP_H
#define FIRMSYNC_APP_H

#include <stdbool.h>
#include <time.h>

#include "core/config.h"
#include "core/github.h"
#include "core/release_plan.h"
#include "core/version.h"
#include "net.h"

#define FS_CONFIG_PATH "sdmc:/3ds/firmsync/config.ini"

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
} fs_app;

void fs_app_init(fs_app *app);
void fs_app_exit(fs_app *app);

/* One GitHub query per enabled component. */
void fs_app_check(fs_app *app);

/* Downloads, verifies, unpacks and validates component `i` into sdmc:/3ds/firmsync/tmp/. */
bool fs_app_download(fs_app *app, int i, fs_net_progress progress, void *ctx);

/* Switches the interface language and saves it in config.ini through the safe-write function
 * (the rewritten file must parse before it is written). The language changes even when saving
 * fails; the message says so. */
void fs_app_set_language(fs_app *app, fs_lang lang);

#endif
