/* sdmc:/3ds/firmsync/config.ini: defaults, parser and validation (spec § Configuración). */
#ifndef FIRMSYNC_CORE_CONFIG_H
#define FIRMSYNC_CORE_CONFIG_H

#include <stdbool.h>
#include <stddef.h>

#include "core/paths.h"

typedef struct {
    bool include_prereleases;
    int min_battery_percent;
    bool dry_run;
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
} fs_config_t;

typedef struct {
    int line; /* 1-based; 0 for checks over the whole file */
    char message[200];
} fs_config_error_t;

void fs_config_defaults(fs_config_t *cfg);

/* Parses `len` bytes of config.ini over the defaults. On false, `err` says where and why (the
 * message names the section and key), and `cfg` is zeroed: every component disabled and every
 * path empty, so acting on it by mistake does nothing. */
bool fs_config_parse(const char *text, size_t len, fs_config_t *cfg, fs_config_error_t *err);

/* Writes the default config.ini (Spanish comments) into `buf` when it fits, always
 * NUL-terminated if n > 0. Returns the length the full text needs (without the NUL). */
size_t fs_config_default_text(char *buf, size_t n);

#endif
