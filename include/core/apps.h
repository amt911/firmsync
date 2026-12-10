/* Extra homebrew apps (Anemone3DS and similar): is the .3dsx on the SD up to date?
 * docs/superpowers/specs/2026-12-09-extra-apps-design.md § Knowing the installed version. */
#ifndef FIRMSYNC_CORE_APPS_H
#define FIRMSYNC_CORE_APPS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/cia.h"
#include "core/config.h"
#include "core/github.h"
#include "core/hash.h"
#include "core/i18n.h"
#include "core/state.h"

typedef enum {
    FS_APP_NOT_INSTALLED = 0, /* no file at the app's path: FirmSync only updates, nothing offered */
    FS_APP_UP_TO_DATE,
    FS_APP_UPDATE,            /* a newer release, or one that cannot be ordered against the installed tag */
    FS_APP_UNKNOWN_VERSION,   /* a file FirmSync did not write (or that changed since): update offered */
} fs_app_status;

/* `present` / `file_sha256`: the file at app->path. `st` may be NULL (no state.json). When
 * `installed_tag` is not NULL it gets the installed tag, "" when unknown; it points into `st` or
 * `latest`. */
fs_app_status fs_app_status_of(const fs_app_entry_t *app, bool present, const uint8_t file_sha256[FS_SHA256_SIZE],
                               const fs_state_t *st, const fs_release_t *latest, const char **installed_tag);

/* The app's file is the FirmSync binary that is running (argv[0], an sdmc:/ path): installing over it
 * would replace the program in use. Case-insensitive; false when `self` is NULL or empty. */
bool fs_app_is_running_binary(const char *app_path, const char *self);

/* AM's answer for one title on the SD (queried=false: AM could not be asked). */
typedef struct {
    bool queried;
    bool installed;
    uint16_t version;
} fs_am_title;

/* The title ID to ask AM about: the CIA record's, else the one Universal-DB's `unique_ids` give; 0 for none. */
uint64_t fs_cia_status_title(const fs_cia_record_t *rec, const fs_release_t *latest);

/* Status of the app's CIA. `rec` is its record or NULL; `latest` the release's .cia; `am` the answer for
 * fs_cia_status_title(). `installed_tag` as in fs_app_status_of. */
fs_app_status fs_cia_status_of(const fs_app_entry_t *app, const fs_cia_record_t *rec, const fs_release_t *latest,
                               const fs_am_title *am, const char **installed_tag);

/* One format of an app (.3dsx or .cia): `present` = the app's format wants it and the release has it. */
typedef struct {
    bool present;
    fs_app_status status;
} fs_part_status;

/* What the Apps page shows for an app with a .3dsx part and a .cia part. */
fs_app_status fs_app_combine_status(fs_part_status dsx, fs_part_status cia);

/* Does an install or update write this part? Never one the release lacks or that is up to date; a part that is not
 * installed only when nothing of the app is installed yet. */
bool fs_app_part_offered(fs_part_status part, fs_part_status other);

/* "Install everything missing": which apps of apps.ini the action installs. `eligible[i]` = the app was checked and
 * got an answer (not disabled, blocked or failed); `status[i]` its combined status. The apps whose status is Not
 * installed, in file order (their indices into out, at most `outmax`); returns how many there are, even past outmax. */
size_t fs_apps_missing(const fs_app_status *status, const bool *eligible, size_t n, size_t *out, size_t outmax);

const char *fs_app_status_message(fs_app_status s, fs_lang lang);

#endif
