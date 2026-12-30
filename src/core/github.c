#include "core/github.h"

#include <stdlib.h>
#include <string.h>

#include "cJSON.h"

static const fs_source_t GITHUB_SOURCE = {FS_SRC_GITHUB, ""};

bool fs_glob_match(const char *pattern, const char *name)
{
    if (*pattern == '\0') {
        return *name == '\0';
    }
    if (*pattern == '*') {
        for (const char *s = name;; s++) {
            if (fs_glob_match(pattern + 1, s)) {
                return true;
            }
            if (*s == '\0') {
                return false;
            }
        }
    }
    return *name != '\0' && *pattern == *name && fs_glob_match(pattern + 1, name + 1);
}

bool fs_digest_parse(const char *s, uint8_t out[FS_SHA256_SIZE])
{
    static const char prefix[] = "sha256:";
    if (s == NULL || strncmp(s, prefix, sizeof(prefix) - 1) != 0) {
        return false;
    }
    return fs_sha256_from_hex(s + sizeof(prefix) - 1, out);
}

static bool is_alnum(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

bool fs_github_repo_valid(const char *repo)
{
    if (repo == NULL) {
        return false;
    }
    const char *slash = strchr(repo, '/');
    if (slash == NULL) {
        return false;
    }
    size_t owner = (size_t)(slash - repo);
    const char *name = slash + 1;
    size_t n = strlen(name);
    if (owner < 1 || owner > 39 || n < 1 || n > 100 || strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        return false;
    }
    for (size_t i = 0; i < owner; i++) {
        if (!is_alnum(repo[i]) && repo[i] != '-') {
            return false;
        }
    }
    for (size_t i = 0; i < n; i++) {
        if (!is_alnum(name[i]) && name[i] != '.' && name[i] != '_' && name[i] != '-') {
            return false;
        }
    }
    return true;
}

bool fs_github_asset_pattern_valid(const char *pattern)
{
    if (pattern == NULL) {
        return false;
    }
    size_t n = strlen(pattern);
    if (n == 0 || n >= FS_ASSET_NAME_MAX || pattern[0] == '.' || strstr(pattern, "..") != NULL) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        char c = pattern[i];
        if (!is_alnum(c) && c != '.' && c != '-' && c != '_' && c != '*') {
            return false;
        }
    }
    return true;
}

/* Asset names become file names under sdmc:/3ds/firmsync/tmp/: keep them boring. */
static bool safe_asset_name(const char *name)
{
    size_t n = strlen(name);
    if (n == 0 || n >= FS_ASSET_NAME_MAX || name[0] == '.') {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        char c = name[i];
        bool ok = is_alnum(c) || c == '.' || c == '-' || c == '_';
        if (!ok) {
            return false;
        }
    }
    return strstr(name, "..") == NULL;
}

size_t fs_asset_size_cap(const char *name)
{
    size_t n = name != NULL ? strlen(name) : 0;
    bool cia = n >= 4 && name[n - 4] == '.' && (name[n - 3] | 0x20) == 'c' && (name[n - 2] | 0x20) == 'i' && (name[n - 1] | 0x20) == 'a';
    return cia ? FS_CIA_MAX_SIZE : FS_ASSET_MAX_SIZE;
}

/* How a release object lists its files. */
typedef enum { SHAPE_GITHUB, SHAPE_GITLAB } shape_t;

static fs_github_result read_asset(const cJSON *asset, const fs_source_t *src, shape_t shape, fs_release_t *out)
{
    const cJSON *name = cJSON_GetObjectItemCaseSensitive(asset, "name");
    const cJSON *url = cJSON_GetObjectItemCaseSensitive(asset, shape == SHAPE_GITLAB ? "direct_asset_url" : "browser_download_url");
    if (shape == SHAPE_GITLAB && !cJSON_IsString(url)) {
        url = cJSON_GetObjectItemCaseSensitive(asset, "url");
    }
    const cJSON *size = cJSON_GetObjectItemCaseSensitive(asset, "size");
    const cJSON *digest = cJSON_GetObjectItemCaseSensitive(asset, "digest");

    if (!cJSON_IsString(name) || !safe_asset_name(name->valuestring)) {
        return FS_GH_BAD_ASSET;
    }
    if (!cJSON_IsString(url) || !fs_source_download_url_ok(src, url->valuestring)) {
        return FS_GH_BAD_ASSET;
    }
    out->has_size = shape != SHAPE_GITLAB;
    if (out->has_size && (!cJSON_IsNumber(size) || size->valuedouble < 1 || size->valuedouble > (double)fs_asset_size_cap(name->valuestring))) {
        return FS_GH_BAD_ASSET;
    }
    out->has_digest = false;
    if (src->kind == FS_SRC_GITHUB && digest != NULL && !cJSON_IsNull(digest)) {
        if (!cJSON_IsString(digest) || !fs_digest_parse(digest->valuestring, out->asset_sha256)) {
            return FS_GH_BAD_ASSET;
        }
        out->has_digest = true;
    }
    strcpy(out->asset_name, name->valuestring);
    strcpy(out->asset_url, url->valuestring);
    out->asset_size = out->has_size ? (uint32_t)size->valuedouble : 0;
    return FS_GH_OK;
}

/* One release object -> out. Drafts are FS_GH_NO_RELEASE. */
static fs_github_result read_release(const cJSON *rel, const fs_source_t *src, shape_t shape, const char *pattern,
                                     fs_release_t *out)
{
    if (!cJSON_IsObject(rel)) {
        return FS_GH_BAD_JSON;
    }
    const cJSON *tag = cJSON_GetObjectItemCaseSensitive(rel, "tag_name");
    const cJSON *assets = cJSON_GetObjectItemCaseSensitive(rel, "assets");
    if (shape == SHAPE_GITLAB) {
        assets = cJSON_IsObject(assets) ? cJSON_GetObjectItemCaseSensitive(assets, "links") : NULL;
    }
    if (!cJSON_IsString(tag) || strlen(tag->valuestring) >= FS_TAG_MAX || !cJSON_IsArray(assets)) {
        return FS_GH_BAD_JSON;
    }
    if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(rel, "draft"))) {
        return FS_GH_NO_RELEASE;
    }
    memset(out, 0, sizeof(*out));
    strcpy(out->tag, tag->valuestring);
    out->prerelease = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(rel, "prerelease"));
    out->version_known = fs_version_parse(out->tag, &out->version);

    const cJSON *match = NULL;
    const cJSON *asset;
    cJSON_ArrayForEach(asset, assets)
    {
        const cJSON *name = cJSON_GetObjectItemCaseSensitive(asset, "name");
        if (cJSON_IsString(name) && fs_glob_match(pattern, name->valuestring)) {
            if (match != NULL) {
                return FS_GH_MANY_ASSETS;
            }
            match = asset;
        }
    }
    if (match == NULL) {
        return FS_GH_NO_ASSET;
    }
    return read_asset(match, src, shape, out);
}

fs_github_result fs_github_parse_release(const char *json, const char *asset_pattern, fs_release_t *out)
{
    cJSON *root = json ? cJSON_Parse(json) : NULL;
    if (root == NULL) {
        return FS_GH_BAD_JSON;
    }
    fs_github_result r = read_release(root, &GITHUB_SOURCE, SHAPE_GITHUB, asset_pattern, out);
    cJSON_Delete(root);
    return r;
}

/* A list of releases: choose by tag first (never list order or dates, which GM9 proves unreliable),
 * then read only the chosen release's files. GitLab has no draft or prerelease flag, only
 * `upcoming_release`. */
static const cJSON *choose_release(const cJSON *root, shape_t shape, bool include_prereleases)
{
    const cJSON *best = NULL, *first = NULL;
    fs_version_t best_v = {0, 0, 0, 0};
    const cJSON *rel;
    cJSON_ArrayForEach(rel, root)
    {
        const cJSON *tag = cJSON_GetObjectItemCaseSensitive(rel, "tag_name");
        if (!cJSON_IsObject(rel) || !cJSON_IsString(tag)) {
            continue;
        }
        if (shape == SHAPE_GITLAB) {
            if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(rel, "upcoming_release"))) {
                continue;
            }
        } else {
            if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(rel, "draft"))) {
                continue;
            }
            if (!include_prereleases && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(rel, "prerelease"))) {
                continue;
            }
        }
        if (first == NULL) {
            first = rel;
        }
        fs_version_t v;
        if (fs_version_parse(tag->valuestring, &v) && (best == NULL || fs_version_compare(&v, &best_v) > 0)) {
            best = rel;
            best_v = v;
        }
    }
    return best != NULL ? best : first;
}

static fs_github_result pick(const char *json, const fs_source_t *src, shape_t shape, const char *asset_pattern,
                             bool include_prereleases, fs_release_t *out)
{
    cJSON *root = json ? cJSON_Parse(json) : NULL;
    if (!cJSON_IsArray(root)) {
        cJSON_Delete(root);
        return FS_GH_BAD_JSON;
    }
    const cJSON *chosen = choose_release(root, shape, include_prereleases);
    fs_github_result r = chosen != NULL ? read_release(chosen, src, shape, asset_pattern, out) : FS_GH_NO_RELEASE;
    cJSON_Delete(root);
    return r;
}

fs_github_result fs_github_pick_release(const char *json, const char *asset_pattern, bool include_prereleases,
                                        fs_release_t *out)
{
    return pick(json, &GITHUB_SOURCE, SHAPE_GITHUB, asset_pattern, include_prereleases, out);
}

fs_github_result fs_forge_pick_release(const char *json, const fs_source_t *src, const char *asset_pattern,
                                       bool include_prereleases, fs_release_t *out)
{
    return pick(json, src, SHAPE_GITHUB, asset_pattern, include_prereleases, out);
}

fs_github_result fs_gitlab_pick_release(const char *json, const fs_source_t *src, const char *asset_pattern,
                                        fs_release_t *out)
{
    return pick(json, src, SHAPE_GITLAB, asset_pattern, false, out);
}

bool fs_udb_systems_include_3ds(const cJSON *systems)
{
    const cJSON *s;
    cJSON_ArrayForEach(s, systems)
    {
        if (cJSON_IsString(s) && strlen(s->valuestring) == 3 && (s->valuestring[0] == '3') &&
            (s->valuestring[1] == 'D' || s->valuestring[1] == 'd') && (s->valuestring[2] == 'S' || s->valuestring[2] == 's')) {
            return true;
        }
    }
    return false;
}

static fs_github_result udb_entry(const cJSON *entry, const fs_source_t *src, const char *pattern, fs_release_t *out)
{
    if (!fs_udb_systems_include_3ds(cJSON_GetObjectItemCaseSensitive(entry, "systems"))) {
        return FS_GH_NOT_3DS;
    }
    const cJSON *version = cJSON_GetObjectItemCaseSensitive(entry, "version");
    const cJSON *updated = cJSON_GetObjectItemCaseSensitive(entry, "updated");
    const cJSON *downloads = cJSON_GetObjectItemCaseSensitive(entry, "downloads");
    if ((version != NULL && !cJSON_IsNull(version) && (!cJSON_IsString(version) || strlen(version->valuestring) >= FS_TAG_MAX)) ||
        (updated != NULL && !cJSON_IsNull(updated) && (!cJSON_IsString(updated) || strlen(updated->valuestring) >= FS_UPDATED_MAX))) {
        return FS_GH_BAD_JSON;
    }
    memset(out, 0, sizeof(*out));
    strcpy(out->tag, cJSON_IsString(version) && version->valuestring[0] != '\0' ? version->valuestring : "?");
    out->version_known = fs_version_parse(out->tag, &out->version);
    if (cJSON_IsString(updated)) {
        strcpy(out->updated, updated->valuestring);
    }
    const cJSON *uids = cJSON_GetObjectItemCaseSensitive(entry, "unique_ids");
    if (cJSON_IsArray(uids) && cJSON_GetArraySize(uids) == 1) {
        const cJSON *u = cJSON_GetArrayItem(uids, 0);
        if (cJSON_IsNumber(u) && u->valuedouble >= 0 && u->valuedouble <= 16777215.0 && u->valuedouble == (double)(uint32_t)u->valuedouble) {
            out->has_unique_id = true;
            out->unique_id = (uint32_t)u->valuedouble;
        }
    }
    if (!cJSON_IsObject(downloads)) {
        return FS_GH_NO_ASSET;
    }
    const cJSON *match = NULL, *d;
    cJSON_ArrayForEach(d, downloads)
    {
        if (d->string != NULL && fs_glob_match(pattern, d->string)) {
            if (match != NULL) {
                return FS_GH_MANY_ASSETS;
            }
            match = d;
        }
    }
    if (match == NULL) {
        return FS_GH_NO_ASSET;
    }
    const cJSON *url = cJSON_GetObjectItemCaseSensitive(match, "url");
    const cJSON *size = cJSON_GetObjectItemCaseSensitive(match, "size");
    if (!safe_asset_name(match->string) || !cJSON_IsString(url) || !fs_source_download_url_ok(src, url->valuestring) ||
        !cJSON_IsNumber(size) || size->valuedouble < 1 || size->valuedouble > (double)fs_asset_size_cap(match->string)) {
        return FS_GH_BAD_ASSET;
    }
    strcpy(out->asset_name, match->string);
    strcpy(out->asset_url, url->valuestring);
    out->asset_size = (uint32_t)size->valuedouble;
    out->has_size = true;
    out->has_digest = false;
    return FS_GH_OK;
}

struct fs_udb {
    cJSON *root;
};

const struct cJSON *fs_udb_root(const fs_udb_t *db)
{
    return db->root;
}

fs_udb_t *fs_udb_parse(const char *json)
{
    cJSON *root = json ? cJSON_Parse(json) : NULL;
    if (!cJSON_IsArray(root)) {
        cJSON_Delete(root);
        return NULL;
    }
    fs_udb_t *db = malloc(sizeof(*db));
    if (db == NULL) {
        cJSON_Delete(root);
        return NULL;
    }
    db->root = root;
    return db;
}

void fs_udb_free(fs_udb_t *db)
{
    if (db != NULL) {
        cJSON_Delete(db->root);
        free(db);
    }
}

/* The entry of `src`. FS_GH_NO_ENTRY; FS_GH_DUP_ENTRY: the whole list is walked, a slug seen twice is an error, whichever copy comes first. */
static fs_github_result find_entry(const fs_udb_t *db, const fs_source_t *src, const cJSON **out)
{
    const cJSON *entry = NULL, *e;
    cJSON_ArrayForEach(e, db->root)
    {
        const cJSON *slug = cJSON_GetObjectItemCaseSensitive(e, "slug");
        if (cJSON_IsString(slug) && strcmp(slug->valuestring, src->path) == 0) {
            if (entry != NULL) {
                return FS_GH_DUP_ENTRY;
            }
            entry = e;
        }
    }
    *out = entry;
    return entry == NULL ? FS_GH_NO_ENTRY : FS_GH_OK;
}

fs_github_result fs_udb_lookup(const fs_udb_t *db, const fs_source_t *src, const char *asset_pattern, fs_release_t *out)
{
    const cJSON *entry = NULL;
    fs_github_result r = find_entry(db, src, &entry);
    return r == FS_GH_OK ? udb_entry(entry, src, asset_pattern, out) : r;
}

static fs_notes notes_field(const cJSON *obj, const char *key)
{
    const cJSON *t = cJSON_GetObjectItemCaseSensitive(obj, key);
    return fs_notes_copy(cJSON_IsString(t) ? t->valuestring : NULL);
}

fs_notes fs_udb_notes(const fs_udb_t *db, const fs_source_t *src)
{
    const cJSON *entry = NULL;
    return notes_field(find_entry(db, src, &entry) == FS_GH_OK ? entry : NULL, "update_notes_md");
}

fs_notes fs_release_notes(const char *json, const fs_source_t *src, bool list, bool include_prereleases)
{
    cJSON *root = json ? cJSON_Parse(json) : NULL;
    const shape_t shape = src->kind == FS_SRC_GITLAB ? SHAPE_GITLAB : SHAPE_GITHUB;
    const cJSON *rel = !list ? root : cJSON_IsArray(root) ? choose_release(root, shape, include_prereleases) : NULL;
    fs_notes n = notes_field(rel, shape == SHAPE_GITLAB ? "description" : "body");
    cJSON_Delete(root);
    return n;
}

/* Appends `name` (when it is a safe asset name) to `out`; a 17th match only sets `more`. */
static void choices_add(fs_asset_choices *out, const char *name, bool has_size, double size)
{
    if (!safe_asset_name(name)) {
        return;
    }
    if (out->n >= FS_CHOICES_MAX) {
        out->more = true;
        return;
    }
    fs_asset_choice *c = &out->items[out->n++];
    strcpy(c->name, name);
    c->has_size = has_size;
    c->size = has_size && size >= 0 && size <= (double)UINT32_MAX ? (uint32_t)size : 0;
}

fs_github_result fs_release_list_matches(const char *json, const fs_source_t *src, bool list, bool include_prereleases,
                                         const char *pattern, fs_asset_choices *out)
{
    cJSON *root = json ? cJSON_Parse(json) : NULL;
    shape_t shape = src->kind == FS_SRC_GITLAB ? SHAPE_GITLAB : SHAPE_GITHUB;
    const cJSON *rel = NULL;
    fs_github_result r = FS_GH_OK;
    if (list) {
        if (!cJSON_IsArray(root)) {
            r = FS_GH_BAD_JSON;
        } else {
            rel = choose_release(root, shape, include_prereleases);
            r = rel != NULL ? FS_GH_OK : FS_GH_NO_RELEASE;
        }
    } else if (cJSON_IsObject(root)) {
        rel = root;
    } else {
        r = FS_GH_BAD_JSON;
    }
    if (r == FS_GH_OK) {
        const cJSON *assets = cJSON_GetObjectItemCaseSensitive(rel, "assets");
        if (shape == SHAPE_GITLAB) {
            assets = cJSON_IsObject(assets) ? cJSON_GetObjectItemCaseSensitive(assets, "links") : NULL;
        }
        if (!cJSON_IsArray(assets)) {
            r = FS_GH_BAD_JSON;
        }
        const cJSON *asset;
        cJSON_ArrayForEach(asset, assets)
        {
            const cJSON *name = cJSON_GetObjectItemCaseSensitive(asset, "name");
            const cJSON *size = cJSON_GetObjectItemCaseSensitive(asset, "size");
            if (cJSON_IsString(name) && fs_glob_match(pattern, name->valuestring)) {
                bool has = shape != SHAPE_GITLAB && cJSON_IsNumber(size);
                choices_add(out, name->valuestring, has, has ? size->valuedouble : 0);
            }
        }
    }
    cJSON_Delete(root);
    return r;
}

fs_github_result fs_udb_list_matches(const fs_udb_t *db, const fs_source_t *src, const char *pattern, fs_asset_choices *out)
{
    const cJSON *entry = NULL, *e;
    cJSON_ArrayForEach(e, db->root)
    {
        const cJSON *slug = cJSON_GetObjectItemCaseSensitive(e, "slug");
        if (cJSON_IsString(slug) && strcmp(slug->valuestring, src->path) == 0) {
            if (entry != NULL) {
                return FS_GH_DUP_ENTRY;
            }
            entry = e;
        }
    }
    if (entry == NULL) {
        return FS_GH_NO_ENTRY;
    }
    if (!fs_udb_systems_include_3ds(cJSON_GetObjectItemCaseSensitive(entry, "systems"))) {
        return FS_GH_NOT_3DS;
    }
    const cJSON *downloads = cJSON_GetObjectItemCaseSensitive(entry, "downloads"), *d;
    cJSON_ArrayForEach(d, downloads)
    {
        if (d->string != NULL && fs_glob_match(pattern, d->string)) {
            const cJSON *size = cJSON_GetObjectItemCaseSensitive(d, "size");
            bool has = cJSON_IsNumber(size);
            choices_add(out, d->string, has, has ? size->valuedouble : 0);
        }
    }
    return FS_GH_OK;
}

fs_github_result fs_udb_find_release(const char *json, const fs_source_t *src, const char *asset_pattern,
                                     fs_release_t *out)
{
    fs_udb_t *db = fs_udb_parse(json);
    if (db == NULL) {
        return FS_GH_BAD_JSON;
    }
    fs_github_result r = fs_udb_lookup(db, src, asset_pattern, out);
    fs_udb_free(db);
    return r;
}

const char *fs_github_result_message(fs_github_result r, fs_lang lang)
{
    switch (r) {
    case FS_GH_OK:
        return FS_TR(lang, "GitHub answered correctly.",
                     "Respuesta de GitHub correcta.");
    case FS_GH_BAD_JSON:
        return FS_TR(lang, "GitHub sent a response that cannot be understood. Try again later.",
                     "GitHub ha devuelto una respuesta que no se entiende. Inténtalo más tarde.");
    case FS_GH_NO_RELEASE:
        return FS_TR(lang, "There is no usable published release.",
                     "No hay ninguna versión publicada que se pueda usar.");
    case FS_GH_NO_ASSET:
        return FS_TR(lang, "The release does not have the expected file.",
                     "La versión no trae el archivo esperado.");
    case FS_GH_MANY_ASSETS:
        return FS_TR(lang, "The release has several possible files: none is chosen.",
                     "La versión trae varios archivos posibles: no se elige ninguno.");
    case FS_GH_BAD_ASSET:
        return FS_TR(lang, "The release's file has an invalid name, link, size or hash.",
                     "El archivo de la versión tiene un nombre, enlace, tamaño o hash no válido.");
    case FS_GH_NO_ENTRY:
        return FS_TR(lang, "Universal-DB has no entry with that name.", "Universal-DB no tiene ninguna entrada con ese nombre.");
    case FS_GH_NOT_3DS:
        return FS_TR(lang, "This Universal-DB entry is not for the 3DS.", "Esta entrada de Universal-DB no es para la 3DS.");
    case FS_GH_DUP_ENTRY:
        return FS_TR(lang, "Universal-DB lists that name more than once.", "Universal-DB lista ese nombre más de una vez.");
    }
    return FS_TR(lang, "Unknown error with GitHub.", "Error desconocido con GitHub.");
}

static char repo_lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

bool fs_github_repo_equal(const char *a, const char *b)
{
    if (a == NULL || b == NULL) {
        return false;
    }
    for (; *a != '\0' && *b != '\0'; a++, b++) {
        if (repo_lower(*a) != repo_lower(*b)) {
            return false;
        }
    }
    return *a == *b;
}

const char *fs_source_result_message(fs_github_result r, fs_source_kind kind, fs_lang lang)
{
    if (r == FS_GH_BAD_JSON) {
        switch (kind) {
        case FS_SRC_CODEBERG:
            return FS_TR(lang, "Codeberg sent a response that cannot be understood. Try again later.", "Codeberg ha devuelto una respuesta que no se entiende. Inténtalo más tarde.");
        case FS_SRC_GITLAB:
            return FS_TR(lang, "GitLab sent a response that cannot be understood. Try again later.", "GitLab ha devuelto una respuesta que no se entiende. Inténtalo más tarde.");
        case FS_SRC_UDB:
            return FS_TR(lang, "Universal-DB sent a response that cannot be understood. Try again later.", "Universal-DB ha devuelto una respuesta que no se entiende. Inténtalo más tarde.");
        case FS_SRC_GITHUB:
            break;
        }
    }
    return fs_github_result_message(r, lang);
}
