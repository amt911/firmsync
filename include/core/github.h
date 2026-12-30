/* GitHub Releases API responses (docs/RESEARCH.md § H): the release to offer and its asset. */
#ifndef FIRMSYNC_CORE_GITHUB_H
#define FIRMSYNC_CORE_GITHUB_H

#include <stdbool.h>

#include "core/notes.h"
#include "core/i18n.h"
#include <stddef.h>
#include <stdint.h>

#include "core/hash.h"
#include "core/source.h"
#include "core/version.h"

#define FS_TAG_MAX 32
#define FS_ASSET_NAME_MAX 128
#define FS_URL_MAX 512
#define FS_UPDATED_MAX 32 /* "2026-11-08T13:42:24.847Z" is the longest seen, plus the NUL and room */
#define FS_REPO_MAX 256 /* the longest canonical repo text (a GitLab address), plus the NUL */
#define FS_ASSET_MAX_SIZE (16u * 1024u * 1024u) /* what a download may weigh in memory */
#define FS_CIA_MAX_SIZE (64u * 1024u * 1024u)   /* a .cia is streamed to the SD: it may weigh more */

/* The files of a release that one asset pattern matches, for the "several files: ask" picker. */
#define FS_CHOICES_MAX 16
typedef struct {
    char name[FS_ASSET_NAME_MAX];
    uint32_t size;
    bool has_size; /* the source's own figure (GitLab gives none) */
} fs_asset_choice;
typedef struct {
    size_t n;
    bool more; /* a match did not fit: the list is not all of them */
    fs_asset_choice items[FS_CHOICES_MAX];
} fs_asset_choices;

/* The size cap of an asset by its name: FS_CIA_MAX_SIZE for *.cia, FS_ASSET_MAX_SIZE for the rest. */
size_t fs_asset_size_cap(const char *name);

typedef struct {
    char tag[FS_TAG_MAX];
    bool prerelease;
    bool version_known; /* fs_version_parse(tag) worked; if not, the UI asks before using it */
    fs_version_t version;
    char asset_name[FS_ASSET_NAME_MAX];
    char asset_url[FS_URL_MAX]; /* https, passes fs_source_download_url_ok for the source it came from */
    uint32_t asset_size;
    bool has_size;   /* asset_size is the source's own figure (GitLab gives none) */
    char updated[FS_UPDATED_MAX]; /* Universal-DB: the entry's `updated`, "" for the other sources */
    bool has_unique_id; /* Universal-DB: the entry lists exactly one `unique_ids` value */
    uint32_t unique_id;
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
    FS_GH_NO_ENTRY,    /* Universal-DB has no entry with that slug */
    FS_GH_NOT_3DS,     /* the Universal-DB entry is not for the 3DS */
    FS_GH_DUP_ENTRY,   /* Universal-DB lists that slug more than once: no silent first-wins */
} fs_github_result;

/* GET /repos/{owner}/{repo}/releases/latest. `asset_pattern` uses '*' wildcards. */
fs_github_result fs_github_parse_release(const char *json, const char *asset_pattern, fs_release_t *out);

/* GET /repos/{owner}/{repo}/releases?per_page=5: drafts are skipped, prereleases only when
 * `include_prereleases`; the newest tag that parses wins (never list order or dates, which GM9
 * proves unreliable); if none parses, the first candidate is returned with version_known false. */
fs_github_result fs_github_pick_release(const char *json, const char *asset_pattern, bool include_prereleases,
                                        fs_release_t *out);

/* The same for the other sources (docs/superpowers/specs/2026-12-09-apps-sources-cia-extras-design.md § 1).
 * Codeberg's list has GitHub's shape (drafts skipped, prereleases only when asked, digest-less assets whose
 * link must be the repo's own release download). */
fs_github_result fs_forge_pick_release(const char *json, const fs_source_t *src, const char *asset_pattern,
                                       bool include_prereleases, fs_release_t *out);

/* GitLab: `upcoming_release` ones are skipped; the files are assets.links[] (direct_asset_url, else url);
 * no size, no digest. */
fs_github_result fs_gitlab_pick_release(const char *json, const fs_source_t *src, const char *asset_pattern,
                                        fs_release_t *out);

/* Universal-DB data/full.json: the entry whose slug is src->path (FS_GH_NO_ENTRY), for the 3DS (`systems`,
 * ignoring case; FS_GH_NOT_3DS); version -> tag ("?" when null), `updated`, downloads{name: {url, size}}. */
fs_github_result fs_udb_find_release(const char *json, const fs_source_t *src, const char *asset_pattern,
                                     fs_release_t *out);

/* The same in two steps, for several apps of one check: parse the file once, ask for each app, free it.
 * fs_udb_parse is NULL for a body that is not a JSON list (or nests deeper than cJSON's limit of 64).
 * fs_udb_lookup also returns FS_GH_DUP_ENTRY when the slug appears more than once in the whole list. */
typedef struct fs_udb fs_udb_t;
fs_udb_t *fs_udb_parse(const char *json);
fs_github_result fs_udb_lookup(const fs_udb_t *db, const fs_source_t *src, const char *asset_pattern, fs_release_t *out);
void fs_udb_free(fs_udb_t *db);

/* The parsed list itself, for the browser's search (src/core/udb_search.c). */
struct cJSON;
const struct cJSON *fs_udb_root(const fs_udb_t *db);
bool fs_udb_systems_include_3ds(const struct cJSON *systems);

/* The files `pattern` matches in the release the same selection as the check chooses (`list`: the answer is a list of
 * releases, as asked for apps; else GitHub's /releases/latest object). Their safe names are APPENDED to `out` (zero it
 * first); a name that is not a safe asset name is not offered. FS_GH_OK even with no match (n unchanged). */
fs_github_result fs_release_list_matches(const char *json, const fs_source_t *src, bool list, bool include_prereleases,
                                         const char *pattern, fs_asset_choices *out);
/* The same over Universal-DB's parsed list: the entry of src->path (FS_GH_NO_ENTRY, FS_GH_NOT_3DS, FS_GH_DUP_ENTRY). */
fs_github_result fs_udb_list_matches(const fs_udb_t *db, const fs_source_t *src, const char *pattern, fs_asset_choices *out);

/* The notes of the release that the same selection as the check chooses (`list` as in fs_release_list_matches): `body`, GitLab's
 * `description`, Universal-DB's `update_notes_md`. No text, or a bad answer: no notes. The caller frees them. */
fs_notes fs_release_notes(const char *json, const fs_source_t *src, bool list, bool include_prereleases);
fs_notes fs_udb_notes(const fs_udb_t *db, const fs_source_t *src);

/* `r` of a check of an app from `kind`, in `lang`. */
const char *fs_source_result_message(fs_github_result r, fs_source_kind kind, fs_lang lang);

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
