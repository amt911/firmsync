/* sdmc:/3ds/firmsync/state.json: what FirmSync installed (spec § Configuración y estado). */
#ifndef FIRMSYNC_CORE_STATE_H
#define FIRMSYNC_CORE_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/config.h"
#include "core/hash.h"
#include "core/i18n.h"
#include "core/github.h"
#include "core/paths.h"

#define FS_STATE_SCHEMA 1
#define FS_STATE_MAX_FILES 128
#define FS_STATE_TAG_MAX 32 /* bytes including the NUL */

typedef struct {
    char path[FS_PATH_MAX];
    uint8_t sha256[FS_SHA256_SIZE];
} fs_file_hash_t;

typedef struct {
    char tag[FS_STATE_TAG_MAX]; /* "" = never installed by FirmSync */
    size_t nfiles;
    fs_file_hash_t files[FS_STATE_MAX_FILES]; /* absolute: "sdmc:/..." or a CTRNAND path */
} fs_component_state_t;

/* What FirmSync last wrote for an extra app: a .3dsx carries no version, so this is how the
 * installed one is known (only while the file still has this hash). */
typedef struct {
    char path[FS_PATH_MAX]; /* sdmc:/....3dsx */
    char repo[FS_REPO_MAX];   /* as fs_source_canonical writes it */
    char tag[FS_STATE_TAG_MAX];
    char updated[FS_UPDATED_MAX]; /* Universal-DB apps: the entry's `updated` when installed, "" for the rest */
    uint8_t sha256[FS_SHA256_SIZE];
} fs_app_record_t;

typedef struct {
    fs_component_state_t luma, gm9;
    size_t ngm9_release;
    fs_file_hash_t gm9_release[FS_STATE_MAX_FILES]; /* relative to gm9/, as in the release */
    size_t napps;
    fs_app_record_t apps[FS_APPS_MAX];
} fs_state_t;

void fs_state_init(fs_state_t *st);

/* On false `err` explains why and `st` is left exactly as fs_state_init: the caller then treats
 * it as "no previous state", which makes the gm9/ policy write .new files, never overwrite. */
bool fs_state_parse(const char *json, fs_lang lang, fs_state_t *st, char *err, size_t errlen);

/* JSON text, malloc'd (free it with free()); NULL if out of memory. */
char *fs_state_serialize(const fs_state_t *st);

/* Hash of `relpath` in the previous gm9/ release, or NULL if unknown. */
const uint8_t *fs_state_gm9_release_hash(const fs_state_t *st, const char *relpath);

/* The record for the file at `path` (compared without case, as FAT does), or NULL. */
const fs_app_record_t *fs_state_find_app(const fs_state_t *st, const char *path);

/* Records that FirmSync wrote `path` from `repo` at `tag` with this hash, replacing the record
 * of the same file. False, and `st` unchanged, when a value would not load back (path not an SD
 * .3dsx, bad repo, tag too long) or when FS_APPS_MAX other files are recorded already. */
bool fs_state_set_app(fs_state_t *st, const char *path, const char *repo, const char *tag,
                      const uint8_t sha256[FS_SHA256_SIZE]);

/* The same with the `updated` date of a Universal-DB entry (NULL or "" for none); False too when it is too long. */
bool fs_state_set_app_updated(fs_state_t *st, const char *path, const char *repo, const char *tag, const char *updated,
                              const uint8_t sha256[FS_SHA256_SIZE]);

/* Drops the records of files no app in `cfg` names any more (order kept, freed slots zeroed). */
void fs_state_prune_apps(fs_state_t *st, const fs_config_t *cfg);

#endif
