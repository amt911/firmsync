/* Extra homebrew apps (Anemone3DS and similar): is the .3dsx on the SD up to date?
 * docs/superpowers/specs/2026-12-09-extra-apps-design.md § Knowing the installed version. */
#ifndef FIRMSYNC_CORE_APPS_H
#define FIRMSYNC_CORE_APPS_H

#include <stdbool.h>
#include <stdint.h>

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

const char *fs_app_status_message(fs_app_status s, fs_lang lang);

#endif
