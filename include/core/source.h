/* Where an app's releases come from: GitHub, Codeberg, GitLab or Universal-DB. The `repo` value of an
 * apps.ini section says which (docs/superpowers/specs/2026-12-09-apps-sources-cia-extras-design.md § 1). */
#ifndef FIRMSYNC_CORE_SOURCE_H
#define FIRMSYNC_CORE_SOURCE_H

#include <stdbool.h>
#include <stddef.h>

#include "core/i18n.h"

#define FS_SOURCE_PATH_MAX 200 /* owner/name, group path or slug, with the NUL */

typedef enum {
    FS_SRC_GITHUB = 0,
    FS_SRC_CODEBERG,
    FS_SRC_GITLAB,
    FS_SRC_UDB,
} fs_source_kind;

typedef struct {
    fs_source_kind kind;
    char path[FS_SOURCE_PATH_MAX]; /* GitHub/Codeberg "owner/name", GitLab "group[/sub]/name", Universal-DB slug */
} fs_source_t;

/* The supported forms:
 *   owner/name, https://github.com/owner/name      GitHub
 *   https://codeberg.org/owner/name                Codeberg
 *   https://gitlab.com/group[/subgroup...]/name    GitLab
 *   https://db.universal-team.net/3ds/<slug>       Universal-DB
 * Anything else (another host, http://, a query, a trailing slash, an odd character) is refused with
 * a message that lists them. `err` may be NULL when errlen is 0. */
bool fs_source_parse(const char *repo, fs_lang lang, fs_source_t *out, char *err, size_t errlen);

/* The text stored in state.json and shown back: GitHub "owner/name" (as before), the others the full
 * address. fs_source_parse accepts it again. */
void fs_source_canonical(const fs_source_t *s, char *buf, size_t n);

/* "GitHub", "Codeberg", "GitLab", "Universal-DB". */
const char *fs_source_label(fs_source_kind kind);

/* The one request of a check: the last five releases (GitHub, Codeberg, GitLab) or the data file
 * (Universal-DB). False when `buf` is too small. */
bool fs_source_api_url(const fs_source_t *s, char *buf, size_t n);

/* May FirmSync download this URL for an app of this source? https only; GitHub "https://github.com/",
 * Codeberg "https://codeberg.org/<owner>/<name>/releases/download/" (repo case ignored), GitLab
 * "https://gitlab.com/", Universal-DB any https host. */
bool fs_source_download_url_ok(const fs_source_t *s, const char *url);

#endif
