/* The "ready" marker of an unpacked release: tmp/<component>-<tag>.ready.json says that the unpack FINISHED and every
 * kept file was validated, with the tag and each file's SHA-256. An install reads it and trusts nothing else in tmp/:
 * no marker, another tag or a file whose hash differs means "download again" and nothing is written. */
#ifndef FIRMSYNC_CORE_MARKER_H
#define FIRMSYNC_CORE_MARKER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/hash.h"
#include "core/i18n.h"
#include "core/paths.h"
#include "core/release_plan.h"
#include "core/state.h"

#define FS_MARKER_SCHEMA 1
#define FS_MARKER_MAX_FILES FS_PLAN_MAX /* GodMode9's release has about 30 kept files; a marker is 37 KB: keep it off the stack */
#define FS_MARKER_COMPONENT_MAX 8

typedef struct {
    char component[FS_MARKER_COMPONENT_MAX]; /* "luma" */
    char tag[FS_STATE_TAG_MAX];
    size_t nfiles;
    fs_file_hash_t files[FS_MARKER_MAX_FILES]; /* path relative to the unpack folder, as in the archive */
} fs_ready_marker;

/* False when a value would not load back (empty component or tag, bad relative path, too many files, duplicate). */
bool fs_marker_init(fs_ready_marker *m, const char *component, const char *tag);
bool fs_marker_add(fs_ready_marker *m, const char *relpath, const uint8_t sha256[FS_SHA256_SIZE]);

/* JSON text, malloc'd (free it); NULL when out of memory or the marker is not valid. */
char *fs_marker_serialize(const fs_ready_marker *m);

/* Strict: schema 1, the three keys exactly once, a relative path and a 64-digit hash per file, no duplicates. On false
 * `err` says why and `m` is zeroed. */
bool fs_marker_parse(const char *json, fs_lang lang, fs_ready_marker *m, char *err, size_t errlen);

/* The recorded hash of `relpath`, or NULL. */
const uint8_t *fs_marker_find(const fs_ready_marker *m, const char *relpath);

/* "luma-v13.5.ready.json": the folder name `tag` is made of [A-Za-z0-9._-] (anything else becomes '_'). */
bool fs_marker_file_name(const char *component, const char *tag, char *out, size_t cap);

#endif
