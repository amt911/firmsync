/* GitHub Releases API responses (docs/RESEARCH.md § H): the release to offer and its asset. */
#ifndef FIRMSYNC_CORE_GITHUB_H
#define FIRMSYNC_CORE_GITHUB_H

#include <stdbool.h>

#include "core/i18n.h"
#include <stddef.h>
#include <stdint.h>

#include "core/hash.h"
#include "core/version.h"

#define FS_TAG_MAX 32
#define FS_ASSET_NAME_MAX 128
#define FS_URL_MAX 512
#define FS_REPO_MAX 141 /* "owner/name": 39 + 1 + 100 bytes, plus the NUL */
#define FS_ASSET_MAX_SIZE (16u * 1024u * 1024u) /* what a download may weigh */

typedef struct {
    char tag[FS_TAG_MAX];
    bool prerelease;
    bool version_known; /* fs_version_parse(tag) worked; if not, the UI asks before using it */
    fs_version_t version;
    char asset_name[FS_ASSET_NAME_MAX];
    char asset_url[FS_URL_MAX]; /* always https://github.com/... (GitHub then redirects) */
    uint32_t asset_size;
    bool has_digest; /* old releases have "digest": null */
    uint8_t asset_sha256[FS_SHA256_SIZE];
} fs_release_t;

typedef enum {
    FS_GH_OK = 0,
    FS_GH_BAD_JSON,    /* not JSON, or not the expected shape */
    FS_GH_NO_RELEASE,  /* nothing usable (draft, empty list...) */
    FS_GH_NO_ASSET,    /* no asset matches the pattern */
    FS_GH_MANY_ASSETS, /* more than one asset matches: refuse to guess */
    FS_GH_BAD_ASSET,   /* matching asset with a bad name, URL, size or digest */
} fs_github_result;

/* GET /repos/{owner}/{repo}/releases/latest. `asset_pattern` uses '*' wildcards. */
fs_github_result fs_github_parse_release(const char *json, const char *asset_pattern, fs_release_t *out);

/* GET /repos/{owner}/{repo}/releases?per_page=5: drafts are skipped, prereleases only when
 * `include_prereleases`; the newest tag that parses wins (never list order or dates, which GM9
 * proves unreliable); if none parses, the first candidate is returned with version_known false. */
fs_github_result fs_github_pick_release(const char *json, const char *asset_pattern, bool include_prereleases,
                                        fs_release_t *out);

const char *fs_github_result_message(fs_github_result r, fs_lang lang);

/* '*' matches any run of characters (also empty); everything else matches itself. */
bool fs_glob_match(const char *pattern, const char *name);

/* "owner/name" as GitHub allows it (owner: 1-39 of A-Z a-z 0-9 -; name: 1-100 of A-Z a-z 0-9 . _ -,
 * not "." or ".."). It goes into the API URL, so nothing else passes. */
bool fs_github_repo_valid(const char *repo);

/* Two "owner/name" strings name the same GitHub repo (GitHub ignores case). False for NULL. */
bool fs_github_repo_equal(const char *a, const char *b);

/* An asset name pattern from config.ini: 1-127 bytes of A-Z a-z 0-9 . _ - and '*', not starting
 * with '.', no "..": what safe asset names are made of, plus the wildcard. */
bool fs_github_asset_pattern_valid(const char *pattern);

/* "sha256:<64 hex>" -> bytes. Anything else -> false. */
bool fs_digest_parse(const char *s, uint8_t out[FS_SHA256_SIZE]);

#endif
