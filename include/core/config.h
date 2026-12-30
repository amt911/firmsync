/* sdmc:/3ds/firmsync/config.ini: defaults, parser and validation (spec § Configuración). */
#ifndef FIRMSYNC_CORE_CONFIG_H
#define FIRMSYNC_CORE_CONFIG_H

#include <stdbool.h>
#include <stddef.h>

#include "core/github.h"
#include "core/i18n.h"
#include "core/paths.h"
#include "core/source.h"

#define FS_APPS_MAX 64     /* sections of apps.ini */
#define FS_APP_NAME_MAX 25 /* bytes including the NUL */
#define FS_KEEP_MAX_PATHS 8 /* kept paths of one app (apps.ini `keep`) */

/* A homebrew app from apps.ini: FirmSync installs its .3dsx on the SD from a repo's latest
 * release and keeps it up to date (docs/superpowers/specs/2026-12-09-extra-apps-design.md). */
/* Which files of a release an app installs: the .3dsx (SD, as before), the .cia (the system installer, AM) or
 * every format the release has. Default FS_APP_FMT_BOTH ("ambos", design § 2). */
/* FS_APP_FMT_ZIP: the release ships a .zip (docs/superpowers/specs/2026-12-10-zip-apps-design.md): its .cia is installed
 * through AM and every other file is mirrored onto the SD; no .3dsx path. */
/* Luma's chainloader lists the .firm files here. */
#define FS_PAYLOADS_DIR "sdmc:/luma/payloads"

typedef enum { FS_APP_FMT_BOTH = 0, FS_APP_FMT_3DSX, FS_APP_FMT_CIA, FS_APP_FMT_ZIP } fs_app_format;

typedef struct {
    char name[FS_APP_NAME_MAX];     /* the section name; shown on screen */
    bool enabled;
    char repo[FS_REPO_MAX];         /* canonical: "owner/name" (GitHub) or the project address (fs_source_canonical) */
    fs_source_t source;             /* what `repo` says: which site and which project */
    char asset[FS_ASSET_NAME_MAX];  /* asset name pattern, ends in .3dsx; default "*.3dsx" */
    char path[FS_PATH_MAX];         /* sdmc:/....3dsx; default sdmc:/3ds/<name>.3dsx; unused when format is cia */
    fs_app_format format;
    char cia_asset[FS_ASSET_NAME_MAX]; /* asset name pattern, ends in .cia; default "*.cia" */
    char zip_asset[FS_ASSET_NAME_MAX]; /* asset name pattern, ends in .zip or .7z; default "*.zip"; only with format = zip */
    char payload[FS_ASSET_NAME_MAX];   /* the archive's .firm that goes to sdmc:/luma/payloads/, exact name; "" = none; only with format = zip */
    bool only_cia;                  /* of the archive, install the .cia and leave its files out; only with format = zip */
    size_t nkeep;                   /* `keep`: paths relative to the SD root, a trailing '/' = a folder (core/keep.h) */
    char keep[FS_KEEP_MAX_PATHS][FS_PATH_MAX];
} fs_app_entry_t;

typedef struct {
    fs_lang language; /* [general] language = en | es; English by default */
    bool include_prereleases;
    int min_battery_percent;
    bool dry_run;
    bool sound; /* [general] sound: the menu sounds */
    bool universal_db_browser; /* [apps] universal_db_browser: the Apps page offers the Universal-DB search (Y) */
    struct {
        bool enabled;
        char sd_path[FS_PATH_MAX];
        bool ctrnand_sync;
        char ctrnand_path[FS_PATH_MAX];
        bool update_boot3dsx;
        char boot3dsx_path[FS_PATH_MAX];
        bool update_cacert;
        char cacert_path[FS_PATH_MAX];
    } luma;
    struct {
        bool enabled;
        char sd_payload_path[FS_PATH_MAX];
        bool update_gm9_folder;
        char gm9_folder_path[FS_PATH_MAX];
        bool ctrnand_payload_sync;
        char ctrnand_payload_path[FS_PATH_MAX];
    } gm9;
    size_t napps; /* from apps.ini (fs_config_parse_apps), file order; 0 after fs_config_parse */
    fs_app_entry_t apps[FS_APPS_MAX];
} fs_config_t;

typedef struct {
    int line; /* 1-based; 0 for checks over the whole file */
    char message[400]; /* a bad repo lists the supported forms */
} fs_config_error_t;

void fs_config_defaults(fs_config_t *cfg);

/* The SD files Luma and GodMode9 own by configuration: names[i] is how messages call it. */
#define FS_CONFIG_OWNED_FILES 4
void fs_config_owned_files(const fs_config_t *cfg, const char *names[FS_CONFIG_OWNED_FILES], const char *paths[FS_CONFIG_OWNED_FILES]);

/* Parses `len` bytes of config.ini over the defaults. On false, `err` says where and why in `lang`
 * (the message names the section and key), and `cfg` is zeroed: every component disabled and every
 * path empty, so acting on it by mistake does nothing. */
bool fs_config_parse(const char *text, size_t len, fs_lang lang, fs_config_t *cfg, fs_config_error_t *err);

/* Parses apps.ini — one [<name>] section per app with `repo` (required), `asset`, `path` and
 * `enabled` — into cfg->apps, replacing any apps there. `cfg` must hold the loaded config.ini:
 * an app's path may not be a file Luma or GodMode9 own (nor another app's, nor inside gm9/ or
 * sdmc:/3ds/firmsync/). On false, `err` says where and why and `cfg` has no apps; the config.ini
 * settings are left as they were. */
/* The destination rules of apps.ini for app `a` alone (not a file Luma/GodMode9 or an earlier app owns, not
 * inside gm9_folder_path or sdmc:/3ds/firmsync/): used on load and again right before an install. */
bool fs_config_check_app_destination(const fs_config_t *cfg, size_t a, fs_lang lang, fs_config_error_t *err);

/* Where FirmSync may replace itself: the file it runs from (argv[0]) must be a .3dsx under sdmc:/3ds/, not inside
 * gm9_folder_path and not a file Luma or GodMode9 own. Inside FirmSync's own folder (sdmc:/3ds/firmsync/) only a direct
 * child is allowed (the HBL layout, sdmc:/3ds/firmsync/FirmSync.3dsx); tmp/, extras/ and the rest never. The one writer
 * of the running binary is the self-update; the apps list never passes this check (fs_app_is_running_binary blocks it). */
bool fs_config_check_self_destination(const fs_config_t *cfg, const char *path, fs_lang lang, fs_config_error_t *err);

/* The CIA-or-zip file pattern a section installs through AM or a zip: zip_asset for format zip, cia_asset for cia and
 * both, NULL for a .3dsx-only section. Two sections on one repo must each pin an exact one (no '*') and differ. */
const char *fs_app_pinned_pattern(const fs_app_entry_t *a);

bool fs_config_parse_apps(const char *text, size_t len, fs_lang lang, fs_config_t *cfg, fs_config_error_t *err);

/* The language a config.ini asks for, read leniently (the rest of the file may be broken): Spanish
 * only for a `language = es` line in [general], English otherwise. Lets a load error be shown in
 * the user's language. */
fs_lang fs_config_peek_language(const char *text, size_t len);

/* Copies config.ini into `out` with [general] language set to `lang`: an existing `language` line
 * in [general] is replaced, otherwise one is added right after [general] (and [general] at the top
 * when there is none). Every other byte is kept. Returns the length the result needs (without the
 * NUL); `out` holds it, NUL-terminated, only when that length is < n. */
size_t fs_config_set_language(const char *text, size_t len, fs_lang lang, char *out, size_t n);

/* The same for [apps] universal_db_browser = true|false: an existing line has only its value replaced (spacing and
 * comment stay), a missing key goes right after [apps], a missing [apps] is added at the end of the file (after a
 * blank line; a newline is added first when the text does not end with one). Every other byte is kept. Return
 * value as fs_config_set_language. */
size_t fs_config_set_browser(const char *text, size_t len, bool on, char *out, size_t n);

/* The same for [general] sound = true|false, except that a missing [general] is added at the top (as fs_config_set_language). */
size_t fs_config_set_sound(const char *text, size_t len, bool on, char *out, size_t n);

/* Writes the default config.ini (English comments) into `buf` when it fits, always
 * NUL-terminated if n > 0. Returns the length the full text needs (without the NUL). */
size_t fs_config_default_text(char *buf, size_t n);

#endif
