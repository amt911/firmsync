/* Edits of apps.ini made from the app: add a Universal-DB entry, remove an app's section. Pure text in, text
 * out; the caller writes the result through the safe-write function. Every result is parsed with
 * fs_config_parse_apps first: a result that would not load is never returned as good. */
#ifndef FIRMSYNC_CORE_APPSLIST_H
#define FIRMSYNC_CORE_APPSLIST_H

#include <stdbool.h>
#include <stddef.h>

#include "core/config.h"
#include "core/i18n.h"

/* A section name from a title: only letters, digits, space and . _ + - are kept, no leading or trailing space or
 * dot, at most FS_APP_NAME_MAX - 1 bytes (room is kept for `suffix_room` more bytes); "App" when nothing is left. */
void fs_appslist_base_name(const char *title, size_t suffix_room, char out[FS_APP_NAME_MAX]);

/* A section name that no section of `apps_text` has (names ignore case): the base name, else "<base> 2", "<base> 3"... */
bool fs_appslist_unique_name(const char *title, const char *apps_text, size_t len, char out[FS_APP_NAME_MAX]);

/* The text a section needs, for the file `apps_text` (NULL or empty: a new file, with the header comment). */
typedef struct {
    const char *slug;  /* Universal-DB slug: letters, digits, . _ - */
    const char *title;
} fs_appslist_entry;

/* Appends `[<name>]` / `repo = https://db.universal-team.net/3ds/<slug>` after the existing text, adding a newline
 * when it does not end with one. `cfg` is the loaded config.ini (for the destination rules); it is not changed.
 * On true `out` holds the new file (NUL-terminated, *outlen bytes) and `name` the section name. On false
 * `err` says why (the result would not load, or `cap` is too small) and `out` holds nothing to write. */
bool fs_appslist_add(const fs_config_t *cfg, const char *apps_text, size_t len, const fs_appslist_entry *e, fs_lang lang, char *out,
                     size_t cap, size_t *outlen, char name[FS_APP_NAME_MAX], fs_config_error_t *err);

/* Removes the lines of the section called `name` (its header up to the line before the next section header or the
 * end of the file) and nothing else. False when there is no such section, or the rest would not load. */
bool fs_appslist_remove(const fs_config_t *cfg, const char *apps_text, size_t len, const char *name, fs_lang lang, char *out,
                        size_t cap, size_t *outlen, fs_config_error_t *err);

/* How many bytes an add can grow the file by (for the caller's buffer). */
#define FS_APPSLIST_ADD_MAX 640

#endif
