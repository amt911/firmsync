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
#define FS_STATE_FILE_MAX (1024u * 1024u) /* what is read of state.json; a full one is well below it */
#define FS_STATE_MAX_ZIPFILES 1024 /* files that zip apps wrote, all apps together */
#define FS_STATE_MAX_KEPT 256     /* kept-settings records, all apps together */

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

/* What FirmSync last installed through AM for an app's CIA: the title ID is the key (a CIA has no file on the
 * SD to hash). `updated` as in fs_app_record_t. */
typedef struct {
    uint64_t title_id;
    uint16_t title_version;
    char repo[FS_REPO_MAX];
    char tag[FS_STATE_TAG_MAX];
    char updated[FS_UPDATED_MAX];
    char asset[FS_ASSET_NAME_MAX]; /* the release file it came from ("" = not recorded: an older state.json, owner unknown) */
} fs_cia_record_t;

/* A file a zip app (format = zip) wrote or found identical on the SD: the hash is what FirmSync last knew there, which is
 * how "unchanged since FirmSync wrote it" is told from "changed by the user". `app` is the apps.ini section's name. */
typedef struct {
    char app[FS_APP_NAME_MAX];
    char path[FS_PATH_MAX]; /* sdmc:/... */
    uint8_t sha256[FS_SHA256_SIZE];
    char tag[FS_STATE_TAG_MAX];
    char updated[FS_UPDATED_MAX]; /* Universal-DB apps: the entry's `updated` when written, "" for the rest */
} fs_zip_file_record_t;
/* What the head of an app's release .cia said (title ID and version, `fs_cia_head_from_bytes`), kept so the head is fetched
 * once per release, not on every check. Its version is valid only while the release has the same asset,
 * tag and `updated`; its title ID outlives them (fs_apps_installed_title). One per repo. */
typedef struct {
    char repo[FS_REPO_MAX];
    char asset[FS_ASSET_NAME_MAX];
    char tag[FS_STATE_TAG_MAX];
    char updated[FS_UPDATED_MAX];
    uint64_t title_id;
    uint16_t title_version;
} fs_cia_head_record_t;

typedef struct {
    fs_component_state_t luma, gm9;
    size_t ngm9_release;
    fs_file_hash_t gm9_release[FS_STATE_MAX_FILES]; /* relative to gm9/, as in the release */
    size_t ngm9_aux;
    fs_file_hash_t gm9_aux[FS_STATE_MAX_FILES];     /* absolute SD paths of the <file>.bak and <file>.new FirmSync itself made in gm9/ */
    size_t napps;
    fs_app_record_t apps[FS_APPS_MAX];
    size_t ncias;
    fs_cia_record_t cias[FS_APPS_MAX]; /* "cias" in state.json; files from before CIAs have none */
    size_t nzip;
    fs_zip_file_record_t zip[FS_STATE_MAX_ZIPFILES]; /* "zip_files": what zip apps wrote; older files have none */
    size_t nzip_pending;
    char zip_pending[FS_APPS_MAX][FS_APP_NAME_MAX]; /* "zip_pending": sections whose install started and did not end; absent when empty */
    size_t nkept;
    fs_file_hash_t kept[FS_STATE_MAX_KEPT]; /* "kept": the SHA-256 both sides had when a kept file was last synced; absolute SD paths */
    size_t ncia_heads;
    fs_cia_head_record_t cia_heads[FS_APPS_MAX]; /* "cia_heads" in state.json; absent in older files */
} fs_state_t;

void fs_state_init(fs_state_t *st);

/* On false `err` explains why and `st` is left exactly as fs_state_init: the caller then treats
 * it as "no previous state", which makes the gm9/ policy write .new files, never overwrite. */
bool fs_state_parse(const char *json, fs_lang lang, fs_state_t *st, char *err, size_t errlen);

/* JSON text, malloc'd (free it with free()); NULL if out of memory. */
char *fs_state_serialize(const fs_state_t *st);

/* Records that FirmSync synced the CTRNAND file `path` (fs_path_check_ctrnand) with this hash: replaces the entry of the
 * same path, else appends; the SD entries are left alone. False, nothing changed, for another path or a full list. */
bool fs_state_set_ctrnand_file(fs_component_state_t *c, const char *path, const uint8_t sha256[FS_SHA256_SIZE]);

/* "gm9_aux": the SHA-256 of a `.bak` or `.new` file FirmSync created in the gm9/ folder, by its absolute SD path. A file with
 * such a name and another hash (or no record) is the user's: the install never rotates or replaces it. Set replaces the entry
 * of the same path (case-insensitive, FAT), else appends; false, nothing changed, for a path that is not a plain SD path or a
 * full list. Get gives NULL when there is no record. */
bool fs_state_set_gm9_aux(fs_state_t *st, const char *path, const uint8_t sha256[FS_SHA256_SIZE]);
const uint8_t *fs_state_gm9_aux_hash(const fs_state_t *st, const char *path);

/* "kept": the hash a kept settings file (apps.ini `keep`, core/keep.h) had on both sides when last synced, by absolute SD
 * path. Lookup ignores case (FAT); NULL = no record. Set replaces the entry of the same path, else appends; false,
 * nothing changed, for a path that is not a plain SD file path or a full list. Drop is false when there was no record. */
const uint8_t *fs_state_kept_hash(const fs_state_t *st, const char *path);
bool fs_state_set_kept(fs_state_t *st, const char *path, const uint8_t sha[FS_SHA256_SIZE]);
bool fs_state_drop_kept(fs_state_t *st, const char *path);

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

/* The CIA record for a title ID / for the app whose repo this is (compared without case), or NULL. */
const fs_cia_record_t *fs_state_find_cia(const fs_state_t *st, uint64_t title_id);
const fs_cia_record_t *fs_state_find_cia_by_repo(const fs_state_t *st, const char *repo);

/* Records that FirmSync installed this CIA (replacing the record of the same title ID). False, and `st`
 * unchanged, for a bad repo, a too long tag or `updated`, or when FS_APPS_MAX are recorded already. */
bool fs_state_set_cia(fs_state_t *st, uint64_t title_id, uint16_t title_version, const char *repo, const char *tag,
                      const char *updated);

/* fs_state_set_cia for a section that pins its file: the stale records it drops (same repo, another title ID) are only
 * those with no recorded file or whose file `asset_pattern` matches, so a repo's other files keep their records.
 * NULL pattern: as fs_state_set_cia (every other record of the repo goes). */
bool fs_state_set_cia_for(fs_state_t *st, uint64_t title_id, uint16_t title_version, const char *repo, const char *tag,
                          const char *updated, const char *asset_pattern);

/* The same, also asking which release file it came from: a record with `asset` matches only a pattern (fs_glob_match)
 * that matches it, so two sections of one repo that pin different files do not see each other's. A record without `asset`
 * (state.json from before) matches any pattern only when `legacy_ok`: the caller says the repo has exactly one section that
 * installs a CIA or zip (fs_apps_cia_sections == 1); with several, whose it is cannot be told, so nobody reads it. */
const fs_cia_record_t *fs_state_find_cia_for(const fs_state_t *st, const char *repo, const char *asset_pattern, bool legacy_ok);

/* Sets the release file of the record of `title_id` (a plain safe name, no wildcard). False, nothing changed, for no such
 * record or a name that is not one. fs_state_set_cia clears it: set it after every install. */
bool fs_state_set_cia_asset(fs_state_t *st, uint64_t title_id, const char *asset);

/* ---- zip apps: the files they wrote ---- */
/* The record of the file at `path` (compared without case, as FAT does), or NULL. */
const fs_zip_file_record_t *fs_state_find_zip_file(const fs_state_t *st, const char *path);
/* Records that app `app` knows the file `path` has this hash at release `tag` (and `updated`, NULL or "" for none), replacing the record of the same file. False,
 * `st` unchanged, for an invalid value or when FS_STATE_MAX_ZIPFILES others are recorded already. */
bool fs_state_set_zip_file(fs_state_t *st, const char *app, const char *path, const uint8_t sha256[FS_SHA256_SIZE], const char *tag,
                           const char *updated);
/* How many records `app` (compared without case) has. */
size_t fs_state_zip_count(const fs_state_t *st, const char *app);

/* An install marks its section before it changes anything (the mark goes to disk first, so a power cut leaves it there) and
 * unmarks it at the end; one that fails also records what it wrote with the tag "" (v0.10.0 knew only that).
 * fs_state_zip_begin: marks `app` (compared without case); true too when it is marked already, false for an invalid name or no room.
 * fs_state_zip_cancel: takes the mark off, for an install that ended with nothing changed.
 * fs_state_zip_partial: is `app` marked, or has it a record without a tag?
 * fs_state_zip_complete: after a whole install of `tag`: takes the mark off, drops the records of `app` whose file is not one of
 * the `n` `paths` of that release (nothing will ever write them again), and gives `tag` to the rest. */
bool fs_state_zip_begin(fs_state_t *st, const char *app);
void fs_state_zip_cancel(fs_state_t *st, const char *app);
bool fs_state_zip_partial(const fs_state_t *st, const char *app);
void fs_state_zip_complete(fs_state_t *st, const char *app, const char *tag, const char *updated, const char *const *paths, size_t n);
/* Would recording these `n` paths fit? A path that has a record already needs no room. */
bool fs_state_zip_fits(const fs_state_t *st, const char *const *paths, size_t n);
/* Drops the records and marks of apps that are not a section with format = zip in `cfg` any more (order kept, freed slots zeroed). */
void fs_state_prune_zip(fs_state_t *st, const fs_config_t *cfg);

/* Drops the CIA records no app of `cfg` that installs CIAs names by repo any more. */
void fs_state_prune_cias(fs_state_t *st, const fs_config_t *cfg);

/* The cached head for this release of `repo` (repo compared without case; asset, tag and `updated` exactly, NULL = ""), or
 * NULL. */
const fs_cia_head_record_t *fs_state_find_cia_head(const fs_state_t *st, const char *repo, const char *asset, const char *tag,
                                                   const char *updated);

/* Caches what the head of this release's .cia said, replacing the entry of the same repo. False, and `st` unchanged, for a
 * value that would not load back (bad repo, empty or too long asset, too long tag or `updated`) or a full list. */
bool fs_state_set_cia_head(fs_state_t *st, const char *repo, const char *asset, const char *tag, const char *updated,
                           uint64_t title_id, uint16_t title_version);

/* Drops the cached heads no app of `cfg` that installs CIAs names by repo any more (order kept, freed slots zeroed). */
void fs_state_prune_cia_heads(fs_state_t *st, const fs_config_t *cfg);

/* Drops the records of files no app in `cfg` names any more (order kept, freed slots zeroed). */
void fs_state_prune_apps(fs_state_t *st, const fs_config_t *cfg);

#endif
