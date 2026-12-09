#include "core/github.h"

#include <string.h>

#include "cJSON.h"

#define GITHUB_URL_PREFIX "https://github.com/"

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

static fs_github_result read_asset(const cJSON *asset, fs_release_t *out)
{
    const cJSON *name = cJSON_GetObjectItemCaseSensitive(asset, "name");
    const cJSON *url = cJSON_GetObjectItemCaseSensitive(asset, "browser_download_url");
    const cJSON *size = cJSON_GetObjectItemCaseSensitive(asset, "size");
    const cJSON *digest = cJSON_GetObjectItemCaseSensitive(asset, "digest");

    if (!cJSON_IsString(name) || !safe_asset_name(name->valuestring)) {
        return FS_GH_BAD_ASSET;
    }
    if (!cJSON_IsString(url) || strncmp(url->valuestring, GITHUB_URL_PREFIX, strlen(GITHUB_URL_PREFIX)) != 0 ||
        strlen(url->valuestring) >= FS_URL_MAX) {
        return FS_GH_BAD_ASSET;
    }
    if (!cJSON_IsNumber(size) || size->valuedouble < 1 || size->valuedouble > (double)FS_ASSET_MAX_SIZE) {
        return FS_GH_BAD_ASSET;
    }
    out->has_digest = false;
    if (digest != NULL && !cJSON_IsNull(digest)) {
        if (!cJSON_IsString(digest) || !fs_digest_parse(digest->valuestring, out->asset_sha256)) {
            return FS_GH_BAD_ASSET;
        }
        out->has_digest = true;
    }
    strcpy(out->asset_name, name->valuestring);
    strcpy(out->asset_url, url->valuestring);
    out->asset_size = (uint32_t)size->valuedouble;
    return FS_GH_OK;
}

/* One release object -> out. Drafts are FS_GH_NO_RELEASE. */
static fs_github_result read_release(const cJSON *rel, const char *pattern, fs_release_t *out)
{
    if (!cJSON_IsObject(rel)) {
        return FS_GH_BAD_JSON;
    }
    const cJSON *tag = cJSON_GetObjectItemCaseSensitive(rel, "tag_name");
    const cJSON *assets = cJSON_GetObjectItemCaseSensitive(rel, "assets");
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
    return read_asset(match, out);
}

fs_github_result fs_github_parse_release(const char *json, const char *asset_pattern, fs_release_t *out)
{
    cJSON *root = json ? cJSON_Parse(json) : NULL;
    if (root == NULL) {
        return FS_GH_BAD_JSON;
    }
    fs_github_result r = read_release(root, asset_pattern, out);
    cJSON_Delete(root);
    return r;
}

fs_github_result fs_github_pick_release(const char *json, const char *asset_pattern, bool include_prereleases,
                                        fs_release_t *out)
{
    cJSON *root = json ? cJSON_Parse(json) : NULL;
    if (!cJSON_IsArray(root)) {
        cJSON_Delete(root);
        return FS_GH_BAD_JSON;
    }
    /* Choose by tag first, then read only the chosen release's assets. */
    const cJSON *best = NULL, *first = NULL;
    fs_version_t best_v = {0, 0, 0, 0};
    const cJSON *rel;
    cJSON_ArrayForEach(rel, root)
    {
        const cJSON *tag = cJSON_GetObjectItemCaseSensitive(rel, "tag_name");
        if (!cJSON_IsObject(rel) || !cJSON_IsString(tag) ||
            cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(rel, "draft"))) {
            continue;
        }
        if (!include_prereleases && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(rel, "prerelease"))) {
            continue;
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
    fs_github_result r = FS_GH_NO_RELEASE;
    if (best != NULL || first != NULL) {
        r = read_release(best != NULL ? best : first, asset_pattern, out);
    }
    cJSON_Delete(root);
    return r;
}

const char *fs_github_result_message(fs_github_result r, fs_lang lang)
{
    switch (r) {
    case FS_GH_OK:
        return FS_TR(lang, "GitHub answered correctly.",
                     "Respuesta de GitHub correcta.");
    case FS_GH_BAD_JSON:
        return FS_TR(lang, "GitHub sent a response that cannot be understood.",
                     "GitHub ha devuelto una respuesta que no se entiende.");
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
