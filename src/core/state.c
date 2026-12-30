#include "core/state.h"

#include "core/cia.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "cJSON.h"

void fs_state_init(fs_state_t *st)
{
    memset(st, 0, sizeof(*st));
}

static bool fail(char *err, size_t errlen, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static bool fail(char *err, size_t errlen, const char *fmt, ...)
{
    if (errlen > 0) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(err, errlen, fmt, ap);
        va_end(ap);
    }
    return false;
}

typedef enum { ABSOLUTE_PATHS, RELATIVE_PATHS } path_kind;

/* Reads {"path": "<64 hex>", ...} into list. */
static bool read_files(const cJSON *obj, path_kind kind, fs_file_hash_t *list, size_t *count,
                       const char *what, fs_lang lang, char *err, size_t errlen)
{
    if (!cJSON_IsObject(obj)) {
        return fail(err, errlen, FS_TR(lang, "%s is not an object", "%s no es un objeto"), what);
    }
    size_t n = 0;
    for (const cJSON *item = obj->child; item != NULL; item = item->next) {
        const char *path = item->string;
        if (n == FS_STATE_MAX_FILES) {
            return fail(err, errlen, FS_TR(lang, "%s has more than %d files", "%s tiene más de %d archivos"), what,
                        FS_STATE_MAX_FILES);
        }
        bool path_ok = kind == RELATIVE_PATHS
                           ? fs_path_check_relative(path) == FS_PATH_OK
                           : (fs_path_check_sd(path) == FS_PATH_OK || fs_path_check_ctrnand(path) == FS_PATH_OK);
        if (!path_ok) {
            return fail(err, errlen, FS_TR(lang, "%s: invalid path: %s", "%s: ruta no válida: %s"), what, path);
        }
        for (size_t i = 0; i < n; i++) {
            if (strcmp(list[i].path, path) == 0) {
                return fail(err, errlen, FS_TR(lang, "%s: %s appears twice", "%s: %s aparece dos veces"), what, path);
            }
        }
        if (!cJSON_IsString(item) || !fs_sha256_from_hex(item->valuestring, list[n].sha256)) {
            return fail(err, errlen, FS_TR(lang, "%s: %s has no valid SHA-256", "%s: %s no tiene un SHA-256 válido"), what,
                        path);
        }
        strcpy(list[n].path, path); /* fits: the path check bounds it to FS_PATH_MAX - 1 */
        n++;
    }
    *count = n;
    return true;
}

static bool read_component(const cJSON *obj, const char *name, fs_component_state_t *comp, fs_state_t *st,
                           bool has_release, fs_lang lang, char *err, size_t errlen)
{
    if (!cJSON_IsObject(obj)) {
        return fail(err, errlen, FS_TR(lang, "\"%s\" is not an object", "\"%s\" no es un objeto"), name);
    }
    bool seen_tag = false, seen_files = false, seen_release = false, seen_aux = false;
    for (const cJSON *item = obj->child; item != NULL; item = item->next) {
        const char *key = item->string;
        if (strcmp(key, "tag") == 0 && !seen_tag) {
            seen_tag = true;
            if (!cJSON_IsString(item) || strlen(item->valuestring) >= FS_STATE_TAG_MAX) {
                return fail(err, errlen,
                            FS_TR(lang, "%s.tag is not a text shorter than %d characters",
                                  "%s.tag no es un texto de menos de %d caracteres"),
                            name, FS_STATE_TAG_MAX);
            }
            strcpy(comp->tag, item->valuestring);
        } else if (strcmp(key, "files") == 0 && !seen_files) {
            seen_files = true;
            if (!read_files(item, ABSOLUTE_PATHS, comp->files, &comp->nfiles, "files", lang, err, errlen)) {
                return false;
            }
        } else if (has_release && strcmp(key, "gm9_aux") == 0 && !seen_aux) {
            seen_aux = true;
            if (!read_files(item, ABSOLUTE_PATHS, st->gm9_aux, &st->ngm9_aux, "gm9_aux", lang, err, errlen)) {
                return false;
            }
        } else if (has_release && strcmp(key, "gm9_release") == 0 && !seen_release) {
            seen_release = true;
            if (!read_files(item, RELATIVE_PATHS, st->gm9_release, &st->ngm9_release, "gm9_release", lang, err,
                            errlen)) {
                return false;
            }
        } else {
            return fail(err, errlen, FS_TR(lang, "%s: unknown or repeated key: %s", "%s: clave desconocida o repetida: %s"), name,
                        key);
        }
    }
    return true;
}

/* Same file on FAT: names compare without case (ASCII). */
static bool same_file(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a - 'A' + 'a') : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b - 'A' + 'a') : *b;
        if (ca != cb) {
            return false;
        }
    }
    return *a == *b;
}

static bool app_path_ok(const char *path)
{
    return fs_path_check_sd(path) == FS_PATH_OK && fs_path_has_suffix(path, ".3dsx");
}

/* "apps": {"sdmc:/x.3dsx": {"repo": "o/n", "tag": "v1", "sha256": "<hex>"}, ...} */
static bool read_apps(const cJSON *obj, fs_state_t *st, fs_lang lang, char *err, size_t errlen)
{
    if (!cJSON_IsObject(obj)) {
        return fail(err, errlen, FS_TR(lang, "%s is not an object", "%s no es un objeto"), "apps");
    }
    for (const cJSON *entry = obj->child; entry != NULL; entry = entry->next) {
        const char *path = entry->string;
        if (st->napps == FS_APPS_MAX) {
            return fail(err, errlen, FS_TR(lang, "apps: more than %d apps", "apps: más de %d apps"), FS_APPS_MAX);
        }
        if (!app_path_ok(path)) {
            return fail(err, errlen, FS_TR(lang, "apps: invalid path: %s", "apps: ruta no válida: %s"), path);
        }
        if (fs_state_find_app(st, path) != NULL) {
            return fail(err, errlen, FS_TR(lang, "apps: %s appears twice", "apps: %s aparece dos veces"), path);
        }
        if (!cJSON_IsObject(entry)) {
            return fail(err, errlen, FS_TR(lang, "apps: %s is not an object", "apps: %s no es un objeto"), path);
        }
        fs_app_record_t *r = &st->apps[st->napps];
        bool seen_repo = false, seen_tag = false, seen_hash = false, seen_updated = false;
        for (const cJSON *item = entry->child; item != NULL; item = item->next) {
            const char *key = item->string;
            const char *v = cJSON_IsString(item) ? item->valuestring : NULL;
            if (strcmp(key, "repo") == 0 && !seen_repo) {
                seen_repo = true;
                fs_source_t src;
                if (v == NULL || !fs_source_parse(v, lang, &src, NULL, 0) || strlen(v) >= FS_REPO_MAX) {
                    return fail(err, errlen, FS_TR(lang, "apps: %s: invalid repo", "apps: %s: repo no válido"), path);
                }
                strcpy(r->repo, v); /* fits: bounded just above */
            } else if (strcmp(key, "updated") == 0 && !seen_updated) {
                seen_updated = true;
                if (v == NULL || strlen(v) >= FS_UPDATED_MAX) {
                    return fail(err, errlen, FS_TR(lang, "apps: %s: updated is not a short text", "apps: %s: updated no es un texto corto"), path);
                }
                strcpy(r->updated, v);
            } else if (strcmp(key, "tag") == 0 && !seen_tag) {
                seen_tag = true;
                if (v == NULL || strlen(v) >= FS_STATE_TAG_MAX) {
                    return fail(err, errlen,
                                FS_TR(lang, "apps: %s: tag is not a text shorter than %d characters",
                                      "apps: %s: tag no es un texto de menos de %d caracteres"),
                                path, FS_STATE_TAG_MAX);
                }
                strcpy(r->tag, v);
            } else if (strcmp(key, "sha256") == 0 && !seen_hash) {
                seen_hash = true;
                if (v == NULL || !fs_sha256_from_hex(v, r->sha256)) {
                    return fail(err, errlen, FS_TR(lang, "apps: %s has no valid SHA-256", "apps: %s no tiene un SHA-256 válido"),
                                path);
                }
            } else {
                return fail(err, errlen, FS_TR(lang, "apps: %s: unknown or repeated key: %s", "apps: %s: clave desconocida o repetida: %s"),
                            path, key);
            }
        }
        const char *missing = !seen_repo ? "repo" : !seen_tag ? "tag" : !seen_hash ? "sha256" : NULL;
        if (missing != NULL) {
            return fail(err, errlen, FS_TR(lang, "apps: %s: %s is missing", "apps: %s: falta %s"), path, missing);
        }
        strcpy(r->path, path); /* fits: the path check bounds it to FS_PATH_MAX - 1 */
        st->napps++;
    }
    return true;
}

static bool parse_title_id(const char *s, uint64_t *out)
{
    if (s == NULL || strlen(s) != 16) {
        return false;
    }
    uint64_t v = 0;
    for (int i = 0; i < 16; i++) {
        char c = s[i];
        int d = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : -1;
        if (d < 0) {
            return false;
        }
        v = v << 4 | (uint64_t)d;
    }
    *out = v;
    return true;
}

/* A release file's name as FirmSync stores it: a plain safe name, no wildcard. */
static bool asset_name_ok(const char *name)
{
    return fs_github_asset_pattern_valid(name) && strchr(name, '*') == NULL;
}

/* "zip_files": [{"app": "Nimbus", "path": "sdmc:/3ds/x", "sha256": "<hex>", "tag": "2.2.0"}, ...] */
static bool read_zip_files(const cJSON *arr, fs_state_t *st, fs_lang lang, char *err, size_t errlen)
{
    if (!cJSON_IsArray(arr)) {
        return fail(err, errlen, FS_TR(lang, "%s is not a list", "%s no es una lista"), "zip_files");
    }
    for (const cJSON *entry = arr->child; entry != NULL; entry = entry->next) {
        if (st->nzip == FS_STATE_MAX_ZIPFILES) {
            return fail(err, errlen, FS_TR(lang, "zip_files: more than %d files", "zip_files: más de %d archivos"), FS_STATE_MAX_ZIPFILES);
        }
        if (!cJSON_IsObject(entry)) {
            return fail(err, errlen, FS_TR(lang, "zip_files: an entry is not an object", "zip_files: una entrada no es un objeto"));
        }
        const char *app = NULL, *path = NULL, *tag = NULL, *updated = "";
        uint8_t sha[FS_SHA256_SIZE];
        bool seen_app = false, seen_path = false, seen_tag = false, seen_hash = false, seen_updated = false;
        for (const cJSON *item = entry->child; item != NULL; item = item->next) {
            const char *key = item->string;
            const char *v = cJSON_IsString(item) ? item->valuestring : NULL;
            if (strcmp(key, "app") == 0 && !seen_app) {
                seen_app = true;
                app = v;
            } else if (strcmp(key, "path") == 0 && !seen_path) {
                seen_path = true;
                path = v;
            } else if (strcmp(key, "tag") == 0 && !seen_tag) {
                seen_tag = true;
                tag = v;
            } else if (strcmp(key, "updated") == 0 && !seen_updated) {
                seen_updated = true;
                if (v == NULL) {
                    return fail(err, errlen, FS_TR(lang, "zip_files: updated is not a text", "zip_files: updated no es un texto"));
                }
                updated = v;
            } else if (strcmp(key, "sha256") == 0 && !seen_hash) {
                seen_hash = true;
                if (v == NULL || !fs_sha256_from_hex(v, sha)) {
                    return fail(err, errlen, FS_TR(lang, "zip_files: no valid SHA-256", "zip_files: SHA-256 no válido"));
                }
            } else {
                return fail(err, errlen, FS_TR(lang, "zip_files: unknown or repeated key: %s", "zip_files: clave desconocida o repetida: %s"), key);
            }
        }
        if (!seen_app || !seen_path || !seen_tag || !seen_hash) {
            return fail(err, errlen, FS_TR(lang, "zip_files: an entry misses app, path, sha256 or tag", "zip_files: a una entrada le falta app, path, sha256 o tag"));
        }
        if (path != NULL && fs_state_find_zip_file(st, path) != NULL) {
            return fail(err, errlen, FS_TR(lang, "zip_files: %s appears twice", "zip_files: %s aparece dos veces"), path);
        }
        if (!fs_state_set_zip_file(st, app != NULL ? app : "", path != NULL ? path : "", sha, tag, updated)) {
            return fail(err, errlen, FS_TR(lang, "zip_files: invalid app, path or tag", "zip_files: app, ruta o tag no válidos"));
        }
    }
    return true;
}

/* "zip_pending": ["Nimbus", ...] */
static bool read_zip_pending(const cJSON *arr, fs_state_t *st, fs_lang lang, char *err, size_t errlen)
{
    if (!cJSON_IsArray(arr)) {
        return fail(err, errlen, FS_TR(lang, "%s is not a list", "%s no es una lista"), "zip_pending");
    }
    for (const cJSON *entry = arr->child; entry != NULL; entry = entry->next) {
        const size_t had = st->nzip_pending;
        if (!cJSON_IsString(entry) || !fs_state_zip_begin(st, entry->valuestring) || st->nzip_pending == had) {
            return fail(err, errlen, "%s", FS_TR(lang, "zip_pending: an invalid or repeated name, or too many", "zip_pending: un nombre no válido o repetido, o demasiados"));
        }
    }
    return true;
}

/* "kept": [{"path": "sdmc:/3ds/Cloudpoint/user.key", "sha256": "<hex>"}, ...] */
static bool read_kept(const cJSON *arr, fs_state_t *st, fs_lang lang, char *err, size_t errlen)
{
    if (!cJSON_IsArray(arr)) {
        return fail(err, errlen, FS_TR(lang, "%s is not a list", "%s no es una lista"), "kept");
    }
    for (const cJSON *entry = arr->child; entry != NULL; entry = entry->next) {
        if (st->nkept == FS_STATE_MAX_KEPT) {
            return fail(err, errlen, FS_TR(lang, "kept: more than %d files", "kept: más de %d archivos"), FS_STATE_MAX_KEPT);
        }
        if (!cJSON_IsObject(entry)) {
            return fail(err, errlen, FS_TR(lang, "kept: an entry is not an object", "kept: una entrada no es un objeto"));
        }
        const char *path = NULL;
        uint8_t sha[FS_SHA256_SIZE];
        bool seen_path = false, seen_hash = false;
        for (const cJSON *item = entry->child; item != NULL; item = item->next) {
            const char *key = item->string;
            const char *v = cJSON_IsString(item) ? item->valuestring : NULL;
            if (strcmp(key, "path") == 0 && !seen_path) {
                seen_path = true;
                path = v;
            } else if (strcmp(key, "sha256") == 0 && !seen_hash) {
                seen_hash = true;
                if (v == NULL || !fs_sha256_from_hex(v, sha)) {
                    return fail(err, errlen, FS_TR(lang, "kept: no valid SHA-256", "kept: SHA-256 no válido"));
                }
            } else {
                return fail(err, errlen, FS_TR(lang, "kept: unknown or repeated key: %s", "kept: clave desconocida o repetida: %s"), key);
            }
        }
        if (!seen_path || !seen_hash) {
            return fail(err, errlen, FS_TR(lang, "kept: an entry misses path or sha256", "kept: a una entrada le falta path o sha256"));
        }
        if (path == NULL || fs_state_kept_hash(st, path) != NULL) {
            return fail(err, errlen, FS_TR(lang, "kept: invalid or repeated path", "kept: ruta no válida o repetida"));
        }
        if (!fs_state_set_kept(st, path, sha)) {
            return fail(err, errlen, FS_TR(lang, "kept: invalid path: %s", "kept: ruta no válida: %s"), path);
        }
    }
    return true;
}

/* "cia_heads": {"o/n": {"asset": "x.cia", "tag": "v1", "updated": "...", "title_id": "000400000f800100", "title_version": 2145}} */
static bool read_cia_heads(const cJSON *obj, fs_state_t *st, fs_lang lang, char *err, size_t errlen)
{
    if (!cJSON_IsObject(obj)) {
        return fail(err, errlen, FS_TR(lang, "%s is not an object", "%s no es un objeto"), "cia_heads");
    }
    for (const cJSON *entry = obj->child; entry != NULL; entry = entry->next) {
        const char *repo = entry->string;
        fs_source_t src;
        if (st->ncia_heads == FS_APPS_MAX) {
            return fail(err, errlen, FS_TR(lang, "cia_heads: more than %d repos", "cia_heads: más de %d repos"), FS_APPS_MAX);
        }
        if (strlen(repo) >= FS_REPO_MAX || !fs_source_parse(repo, lang, &src, NULL, 0)) {
            return fail(err, errlen, FS_TR(lang, "cia_heads: invalid repo: %s", "cia_heads: repo no válido: %s"), repo);
        }
        for (size_t i = 0; i < st->ncia_heads; i++) {
            if (fs_github_repo_equal(st->cia_heads[i].repo, repo)) {
                return fail(err, errlen, FS_TR(lang, "cia_heads: %s appears twice", "cia_heads: %s aparece dos veces"), repo);
            }
        }
        if (!cJSON_IsObject(entry)) {
            return fail(err, errlen, FS_TR(lang, "cia_heads: %s is not an object", "cia_heads: %s no es un objeto"), repo);
        }
        fs_cia_head_record_t *r = &st->cia_heads[st->ncia_heads];
        strcpy(r->repo, repo);
        bool seen_asset = false, seen_tag = false, seen_updated = false, seen_id = false, seen_ver = false;
        for (const cJSON *item = entry->child; item != NULL; item = item->next) {
            const char *key = item->string;
            const char *v = cJSON_IsString(item) ? item->valuestring : NULL;
            if (strcmp(key, "asset") == 0 && !seen_asset) {
                seen_asset = true;
                if (v == NULL || v[0] == '\0' || strlen(v) >= FS_ASSET_NAME_MAX) {
                    return fail(err, errlen, FS_TR(lang, "cia_heads: %s: asset is not a file name", "cia_heads: %s: asset no es un nombre de archivo"), repo);
                }
                strcpy(r->asset, v);
            } else if (strcmp(key, "tag") == 0 && !seen_tag) {
                seen_tag = true;
                if (v == NULL || strlen(v) >= FS_STATE_TAG_MAX) {
                    return fail(err, errlen, FS_TR(lang, "cia_heads: %s: tag is not a short text", "cia_heads: %s: tag no es un texto corto"), repo);
                }
                strcpy(r->tag, v);
            } else if (strcmp(key, "updated") == 0 && !seen_updated) {
                seen_updated = true;
                if (v == NULL || strlen(v) >= FS_UPDATED_MAX) {
                    return fail(err, errlen, FS_TR(lang, "cia_heads: %s: updated is not a short text", "cia_heads: %s: updated no es un texto corto"), repo);
                }
                strcpy(r->updated, v);
            } else if (strcmp(key, "title_id") == 0 && !seen_id) {
                seen_id = true;
                if (v == NULL || !parse_title_id(v, &r->title_id)) {
                    return fail(err, errlen, FS_TR(lang, "cia_heads: %s: invalid title ID", "cia_heads: %s: ID de título no válido"), repo);
                }
            } else if (strcmp(key, "title_version") == 0 && !seen_ver) {
                seen_ver = true;
                if (!cJSON_IsNumber(item) || item->valuedouble < 0 || item->valuedouble > 65535 ||
                    item->valuedouble != (double)(int)item->valuedouble) {
                    return fail(err, errlen, FS_TR(lang, "cia_heads: %s: title_version is not a number from 0 to 65535", "cia_heads: %s: title_version no es un número de 0 a 65535"), repo);
                }
                r->title_version = (uint16_t)item->valuedouble;
            } else {
                return fail(err, errlen, FS_TR(lang, "cia_heads: %s: unknown or repeated key: %s", "cia_heads: %s: clave desconocida o repetida: %s"), repo, key);
            }
        }
        const char *missing = !seen_asset ? "asset" : !seen_tag ? "tag" : !seen_id ? "title_id" : !seen_ver ? "title_version" : NULL;
        if (missing != NULL) {
            return fail(err, errlen, FS_TR(lang, "cia_heads: %s: %s is missing", "cia_heads: %s: falta %s"), repo, missing);
        }
        st->ncia_heads++;
    }
    return true;
}

/* "cias": {"000400000f800100": {"repo": "o/n", "tag": "v1", "title_version": 2145, "updated": "..."}, ...} */
static bool read_cias(const cJSON *obj, fs_state_t *st, fs_lang lang, char *err, size_t errlen)
{
    if (!cJSON_IsObject(obj)) {
        return fail(err, errlen, FS_TR(lang, "%s is not an object", "%s no es un objeto"), "cias");
    }
    for (const cJSON *entry = obj->child; entry != NULL; entry = entry->next) {
        uint64_t id;
        if (st->ncias == FS_APPS_MAX) {
            return fail(err, errlen, FS_TR(lang, "cias: more than %d titles", "cias: más de %d títulos"), FS_APPS_MAX);
        }
        if (!parse_title_id(entry->string, &id)) {
            return fail(err, errlen, FS_TR(lang, "cias: invalid title ID: %s", "cias: ID de título no válido: %s"), entry->string);
        }
        if (fs_state_find_cia(st, id) != NULL) {
            return fail(err, errlen, FS_TR(lang, "cias: %s appears twice", "cias: %s aparece dos veces"), entry->string);
        }
        if (!cJSON_IsObject(entry)) {
            return fail(err, errlen, FS_TR(lang, "cias: %s is not an object", "cias: %s no es un objeto"), entry->string);
        }
        fs_cia_record_t *r = &st->cias[st->ncias];
        r->title_id = id;
        bool seen_repo = false, seen_tag = false, seen_ver = false, seen_updated = false, seen_asset = false;
        for (const cJSON *item = entry->child; item != NULL; item = item->next) {
            const char *key = item->string;
            const char *v = cJSON_IsString(item) ? item->valuestring : NULL;
            if (strcmp(key, "asset") == 0 && !seen_asset) {
                seen_asset = true;
                if (v == NULL || !asset_name_ok(v)) {
                    return fail(err, errlen, FS_TR(lang, "cias: %s: asset is not a file name", "cias: %s: asset no es un nombre de archivo"), entry->string);
                }
                strcpy(r->asset, v);
            } else if (strcmp(key, "repo") == 0 && !seen_repo) {
                seen_repo = true;
                fs_source_t src;
                if (v == NULL || strlen(v) >= FS_REPO_MAX || !fs_source_parse(v, lang, &src, NULL, 0)) {
                    return fail(err, errlen, FS_TR(lang, "cias: %s: invalid repo", "cias: %s: repo no válido"), entry->string);
                }
                strcpy(r->repo, v);
            } else if (strcmp(key, "tag") == 0 && !seen_tag) {
                seen_tag = true;
                if (v == NULL || strlen(v) >= FS_STATE_TAG_MAX) {
                    return fail(err, errlen, FS_TR(lang, "cias: %s: tag is not a short text", "cias: %s: tag no es un texto corto"), entry->string);
                }
                strcpy(r->tag, v);
            } else if (strcmp(key, "updated") == 0 && !seen_updated) {
                seen_updated = true;
                if (v == NULL || strlen(v) >= FS_UPDATED_MAX) {
                    return fail(err, errlen, FS_TR(lang, "cias: %s: updated is not a short text", "cias: %s: updated no es un texto corto"), entry->string);
                }
                strcpy(r->updated, v);
            } else if (strcmp(key, "title_version") == 0 && !seen_ver) {
                seen_ver = true;
                if (!cJSON_IsNumber(item) || item->valuedouble < 0 || item->valuedouble > 65535 ||
                    item->valuedouble != (double)(int)item->valuedouble) {
                    return fail(err, errlen, FS_TR(lang, "cias: %s: title_version is not a number from 0 to 65535", "cias: %s: title_version no es un número de 0 a 65535"), entry->string);
                }
                r->title_version = (uint16_t)item->valuedouble;
            } else {
                return fail(err, errlen, FS_TR(lang, "cias: %s: unknown or repeated key: %s", "cias: %s: clave desconocida o repetida: %s"), entry->string, key);
            }
        }
        const char *missing = !seen_repo ? "repo" : !seen_tag ? "tag" : !seen_ver ? "title_version" : NULL;
        if (missing != NULL) {
            return fail(err, errlen, FS_TR(lang, "cias: %s: %s is missing", "cias: %s: falta %s"), entry->string, missing);
        }
        st->ncias++;
    }
    return true;
}

static bool parse_into(const cJSON *root, fs_state_t *st, fs_lang lang, char *err, size_t errlen)
{
    if (!cJSON_IsObject(root)) {
        return fail(err, errlen, "%s", FS_TR(lang, "state.json is not a JSON object", "state.json no es un objeto JSON"));
    }
    bool seen_schema = false, seen_luma = false, seen_gm9 = false, seen_apps = false, seen_cias = false, seen_zip = false, seen_pending = false, seen_heads = false, seen_kept = false;
    for (const cJSON *item = root->child; item != NULL; item = item->next) {
        const char *key = item->string;
        if (strcmp(key, "schema") == 0 && !seen_schema) {
            seen_schema = true;
            if (!cJSON_IsNumber(item) || item->valuedouble != (double)FS_STATE_SCHEMA) {
                return fail(err, errlen, "%s",
                            FS_TR(lang, "unsupported state.json version", "versión de state.json no soportada"));
            }
        } else if (strcmp(key, "luma") == 0 && !seen_luma) {
            seen_luma = true;
            if (!read_component(item, "luma", &st->luma, st, false, lang, err, errlen)) {
                return false;
            }
        } else if (strcmp(key, "godmode9") == 0 && !seen_gm9) {
            seen_gm9 = true;
            if (!read_component(item, "godmode9", &st->gm9, st, true, lang, err, errlen)) {
                return false;
            }
        } else if (strcmp(key, "apps") == 0 && !seen_apps) {
            seen_apps = true;
            if (!read_apps(item, st, lang, err, errlen)) {
                return false;
            }
        } else if (strcmp(key, "cias") == 0 && !seen_cias) {
            seen_cias = true;
            if (!read_cias(item, st, lang, err, errlen)) {
                return false;
            }
        } else if (strcmp(key, "cia_heads") == 0 && !seen_heads) {
            seen_heads = true;
            if (!read_cia_heads(item, st, lang, err, errlen)) {
                return false;
            }
        } else if (strcmp(key, "kept") == 0 && !seen_kept) {
            seen_kept = true;
            if (!read_kept(item, st, lang, err, errlen)) {
                return false;
            }
        } else if (strcmp(key, "zip_files") == 0 && !seen_zip) {
            seen_zip = true;
            if (!read_zip_files(item, st, lang, err, errlen)) {
                return false;
            }
        } else if (strcmp(key, "zip_pending") == 0 && !seen_pending) {
            seen_pending = true;
            if (!read_zip_pending(item, st, lang, err, errlen)) {
                return false;
            }
        } else {
            return fail(err, errlen,
                        FS_TR(lang, "unknown or repeated key in state.json: %s", "clave desconocida o repetida en state.json: %s"),
                        key);
        }
    }
    if (!seen_schema) {
        return fail(err, errlen, "%s",
                    FS_TR(lang, "state.json does not say its version (schema)", "state.json no dice su versión (schema)"));
    }
    return true;
}

bool fs_state_parse(const char *json, fs_lang lang, fs_state_t *st, char *err, size_t errlen)
{
    fs_state_init(st);
    if (json == NULL) {
        return fail(err, errlen, "%s", FS_TR(lang, "state.json is empty", "state.json vacío"));
    }
    cJSON *root = cJSON_ParseWithOpts(json, NULL, 1);
    if (root == NULL) {
        return fail(err, errlen, "%s",
                    FS_TR(lang, "state.json is not valid JSON (cut short?)", "state.json no es JSON válido (¿archivo cortado?)"));
    }
    bool ok = parse_into(root, st, lang, err, errlen);
    cJSON_Delete(root);
    if (!ok) {
        fs_state_init(st);
    }
    return ok;
}

static bool add_files(cJSON *parent, const char *name, const fs_file_hash_t *list, size_t n)
{
    cJSON *obj = cJSON_AddObjectToObject(parent, name);
    if (obj == NULL) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        char hex[FS_SHA256_HEX_SIZE];
        fs_sha256_to_hex(list[i].sha256, hex);
        if (cJSON_AddStringToObject(obj, list[i].path, hex) == NULL) {
            return false;
        }
    }
    return true;
}

char *fs_state_serialize(const fs_state_t *st)
{
    cJSON *root = cJSON_CreateObject();
    bool ok = root != NULL && cJSON_AddNumberToObject(root, "schema", FS_STATE_SCHEMA) != NULL;

    cJSON *luma = ok ? cJSON_AddObjectToObject(root, "luma") : NULL;
    ok = ok && luma != NULL && cJSON_AddStringToObject(luma, "tag", st->luma.tag) != NULL &&
         add_files(luma, "files", st->luma.files, st->luma.nfiles);

    cJSON *gm9 = ok ? cJSON_AddObjectToObject(root, "godmode9") : NULL;
    ok = ok && gm9 != NULL && cJSON_AddStringToObject(gm9, "tag", st->gm9.tag) != NULL &&
         add_files(gm9, "files", st->gm9.files, st->gm9.nfiles) &&
         add_files(gm9, "gm9_release", st->gm9_release, st->ngm9_release) &&
         (st->ngm9_aux == 0 || add_files(gm9, "gm9_aux", st->gm9_aux, st->ngm9_aux)); /* absent when empty: old readers are unaffected */

    cJSON *apps = ok ? cJSON_AddObjectToObject(root, "apps") : NULL;
    ok = ok && apps != NULL;
    for (size_t i = 0; ok && i < st->napps; i++) {
        const fs_app_record_t *r = &st->apps[i];
        char hex[FS_SHA256_HEX_SIZE];
        fs_sha256_to_hex(r->sha256, hex);
        cJSON *entry = cJSON_AddObjectToObject(apps, r->path);
        ok = entry != NULL && cJSON_AddStringToObject(entry, "repo", r->repo) != NULL &&
             cJSON_AddStringToObject(entry, "tag", r->tag) != NULL &&
             (r->updated[0] == '\0' || cJSON_AddStringToObject(entry, "updated", r->updated) != NULL) &&
             cJSON_AddStringToObject(entry, "sha256", hex) != NULL;
    }

    cJSON *cias = ok && st->ncias > 0 ? cJSON_AddObjectToObject(root, "cias") : NULL; /* absent when empty: old readers are unaffected */
    ok = ok && (st->ncias == 0 || cias != NULL);
    for (size_t i = 0; ok && i < st->ncias; i++) {
        const fs_cia_record_t *r = &st->cias[i];
        char hex[17];
        fs_cia_title_hex(r->title_id, hex);
        cJSON *entry = cJSON_AddObjectToObject(cias, hex);
        ok = entry != NULL && cJSON_AddStringToObject(entry, "repo", r->repo) != NULL &&
             cJSON_AddStringToObject(entry, "tag", r->tag) != NULL &&
             cJSON_AddNumberToObject(entry, "title_version", r->title_version) != NULL &&
             (r->updated[0] == '\0' || cJSON_AddStringToObject(entry, "updated", r->updated) != NULL) &&
             (r->asset[0] == '\0' || cJSON_AddStringToObject(entry, "asset", r->asset) != NULL);
    }

    cJSON *zips = ok && st->nzip > 0 ? cJSON_AddArrayToObject(root, "zip_files") : NULL; /* absent when empty */
    ok = ok && (st->nzip == 0 || zips != NULL);
    for (size_t i = 0; ok && i < st->nzip; i++) {
        const fs_zip_file_record_t *r = &st->zip[i];
        char hex[FS_SHA256_HEX_SIZE];
        fs_sha256_to_hex(r->sha256, hex);
        cJSON *entry = cJSON_CreateObject();
        ok = entry != NULL;
        if (ok) {
            cJSON_AddItemToArray(zips, entry);
            ok = cJSON_AddStringToObject(entry, "app", r->app) != NULL && cJSON_AddStringToObject(entry, "path", r->path) != NULL &&
                 cJSON_AddStringToObject(entry, "sha256", hex) != NULL && cJSON_AddStringToObject(entry, "tag", r->tag) != NULL &&
                 (r->updated[0] == '\0' || cJSON_AddStringToObject(entry, "updated", r->updated) != NULL);
        }
    }

    cJSON *pending = ok && st->nzip_pending > 0 ? cJSON_AddArrayToObject(root, "zip_pending") : NULL; /* absent when empty */
    ok = ok && (st->nzip_pending == 0 || pending != NULL);
    for (size_t i = 0; ok && i < st->nzip_pending; i++) {
        cJSON *name = cJSON_CreateString(st->zip_pending[i]);
        ok = name != NULL && cJSON_AddItemToArray(pending, name);
    }

    cJSON *kept = ok && st->nkept > 0 ? cJSON_AddArrayToObject(root, "kept") : NULL; /* absent when empty */
    ok = ok && (st->nkept == 0 || kept != NULL);
    for (size_t i = 0; ok && i < st->nkept; i++) {
        char hex[FS_SHA256_HEX_SIZE];
        fs_sha256_to_hex(st->kept[i].sha256, hex);
        cJSON *entry = cJSON_CreateObject();
        ok = entry != NULL;
        if (ok) {
            cJSON_AddItemToArray(kept, entry);
            ok = cJSON_AddStringToObject(entry, "path", st->kept[i].path) != NULL && cJSON_AddStringToObject(entry, "sha256", hex) != NULL;
        }
    }

    cJSON *heads = ok && st->ncia_heads > 0 ? cJSON_AddObjectToObject(root, "cia_heads") : NULL; /* absent when empty */
    ok = ok && (st->ncia_heads == 0 || heads != NULL);
    for (size_t i = 0; ok && i < st->ncia_heads; i++) {
        const fs_cia_head_record_t *r = &st->cia_heads[i];
        char hex[17];
        fs_cia_title_hex(r->title_id, hex);
        cJSON *entry = cJSON_AddObjectToObject(heads, r->repo);
        ok = entry != NULL && cJSON_AddStringToObject(entry, "asset", r->asset) != NULL &&
             cJSON_AddStringToObject(entry, "tag", r->tag) != NULL &&
             (r->updated[0] == '\0' || cJSON_AddStringToObject(entry, "updated", r->updated) != NULL) &&
             cJSON_AddStringToObject(entry, "title_id", hex) != NULL &&
             cJSON_AddNumberToObject(entry, "title_version", r->title_version) != NULL;
    }

    char *text = ok ? cJSON_Print(root) : NULL;
    cJSON_Delete(root);
    return text;
}

const uint8_t *fs_state_kept_hash(const fs_state_t *st, const char *path)
{
    for (size_t i = 0; i < st->nkept; i++) {
        if (same_file(st->kept[i].path, path)) {
            return st->kept[i].sha256;
        }
    }
    return NULL;
}

bool fs_state_set_kept(fs_state_t *st, const char *path, const uint8_t sha[FS_SHA256_SIZE])
{
    if (fs_path_check_sd(path) != FS_PATH_OK) {
        return false;
    }
    for (size_t i = 0; i < st->nkept; i++) {
        if (same_file(st->kept[i].path, path)) {
            memcpy(st->kept[i].sha256, sha, FS_SHA256_SIZE);
            return true;
        }
    }
    if (st->nkept == FS_STATE_MAX_KEPT) {
        return false;
    }
    strcpy(st->kept[st->nkept].path, path); /* fits: fs_path_check_sd bounds it to FS_PATH_MAX - 1 */
    memcpy(st->kept[st->nkept].sha256, sha, FS_SHA256_SIZE);
    st->nkept++;
    return true;
}

bool fs_state_drop_kept(fs_state_t *st, const char *path)
{
    for (size_t i = 0; i < st->nkept; i++) {
        if (same_file(st->kept[i].path, path)) {
            memmove(&st->kept[i], &st->kept[i + 1], (st->nkept - i - 1) * sizeof(st->kept[0]));
            st->nkept--;
            memset(&st->kept[st->nkept], 0, sizeof(st->kept[0]));
            return true;
        }
    }
    return false;
}

const uint8_t *fs_state_gm9_aux_hash(const fs_state_t *st, const char *path)
{
    for (size_t i = 0; i < st->ngm9_aux; i++) {
        if (same_file(st->gm9_aux[i].path, path)) {
            return st->gm9_aux[i].sha256;
        }
    }
    return NULL;
}

bool fs_state_set_gm9_aux(fs_state_t *st, const char *path, const uint8_t sha256[FS_SHA256_SIZE])
{
    if (fs_path_check_sd(path) != FS_PATH_OK) {
        return false;
    }
    for (size_t i = 0; i < st->ngm9_aux; i++) {
        if (same_file(st->gm9_aux[i].path, path)) {
            memcpy(st->gm9_aux[i].sha256, sha256, FS_SHA256_SIZE);
            return true;
        }
    }
    if (st->ngm9_aux == FS_STATE_MAX_FILES) {
        return false;
    }
    strcpy(st->gm9_aux[st->ngm9_aux].path, path); /* fits: fs_path_check_sd bounds it to FS_PATH_MAX - 1 */
    memcpy(st->gm9_aux[st->ngm9_aux].sha256, sha256, FS_SHA256_SIZE);
    st->ngm9_aux++;
    return true;
}

const uint8_t *fs_state_gm9_release_hash(const fs_state_t *st, const char *relpath)
{
    for (size_t i = 0; i < st->ngm9_release; i++) {
        if (strcmp(st->gm9_release[i].path, relpath) == 0) {
            return st->gm9_release[i].sha256;
        }
    }
    return NULL;
}

const fs_app_record_t *fs_state_find_app(const fs_state_t *st, const char *path)
{
    for (size_t i = 0; i < st->napps; i++) {
        if (same_file(st->apps[i].path, path)) {
            return &st->apps[i];
        }
    }
    return NULL;
}

bool fs_state_set_app_updated(fs_state_t *st, const char *path, const char *repo, const char *tag, const char *updated,
                              const uint8_t sha256[FS_SHA256_SIZE])
{
    fs_source_t src;
    if (updated == NULL) {
        updated = "";
    }
    if (!app_path_ok(path) || strlen(repo) >= FS_REPO_MAX || !fs_source_parse(repo, FS_LANG_EN, &src, NULL, 0) ||
        strlen(tag) >= FS_STATE_TAG_MAX || strlen(updated) >= FS_UPDATED_MAX) {
        return false;
    }
    fs_app_record_t *r = (fs_app_record_t *)fs_state_find_app(st, path);
    if (r == NULL) {
        if (st->napps == FS_APPS_MAX) {
            return false;
        }
        r = &st->apps[st->napps++];
    }
    memset(r, 0, sizeof(*r));
    strcpy(r->path, path);
    strcpy(r->repo, repo);
    strcpy(r->tag, tag);
    strcpy(r->updated, updated);
    memcpy(r->sha256, sha256, FS_SHA256_SIZE);
    return true;
}

bool fs_state_set_ctrnand_file(fs_component_state_t *c, const char *path, const uint8_t sha256[FS_SHA256_SIZE])
{
    if (fs_path_check_ctrnand(path) != FS_PATH_OK) {
        return false;
    }
    for (size_t i = 0; i < c->nfiles; i++) {
        if (strcmp(c->files[i].path, path) == 0) {
            memcpy(c->files[i].sha256, sha256, FS_SHA256_SIZE);
            return true;
        }
    }
    if (c->nfiles == FS_STATE_MAX_FILES) {
        return false;
    }
    strcpy(c->files[c->nfiles].path, path); /* fits: fs_path_check_ctrnand bounds it to FS_PATH_MAX - 1 */
    memcpy(c->files[c->nfiles].sha256, sha256, FS_SHA256_SIZE);
    c->nfiles++;
    return true;
}

bool fs_state_set_app(fs_state_t *st, const char *path, const char *repo, const char *tag,
                      const uint8_t sha256[FS_SHA256_SIZE])
{
    return fs_state_set_app_updated(st, path, repo, tag, NULL, sha256);
}

void fs_state_prune_apps(fs_state_t *st, const fs_config_t *cfg)
{
    size_t kept = 0;
    for (size_t i = 0; i < st->napps; i++) {
        bool named = false;
        for (size_t j = 0; j < cfg->napps && !named; j++) {
            named = same_file(st->apps[i].path, cfg->apps[j].path);
        }
        if (named) {
            if (kept != i) {
                st->apps[kept] = st->apps[i];
            }
            kept++;
        }
    }
    for (size_t i = kept; i < st->napps; i++) {
        memset(&st->apps[i], 0, sizeof(st->apps[i]));
    }
    st->napps = kept;
}

const fs_cia_record_t *fs_state_find_cia(const fs_state_t *st, uint64_t title_id)
{
    for (size_t i = 0; i < st->ncias; i++) {
        if (st->cias[i].title_id == title_id) {
            return &st->cias[i];
        }
    }
    return NULL;
}

const fs_cia_record_t *fs_state_find_cia_by_repo(const fs_state_t *st, const char *repo)
{
    for (size_t i = 0; i < st->ncias; i++) {
        if (fs_github_repo_equal(st->cias[i].repo, repo)) {
            return &st->cias[i];
        }
    }
    return NULL;
}

bool fs_state_set_cia(fs_state_t *st, uint64_t title_id, uint16_t title_version, const char *repo, const char *tag,
                      const char *updated)
{
    return fs_state_set_cia_for(st, title_id, title_version, repo, tag, updated, NULL);
}

bool fs_state_set_cia_for(fs_state_t *st, uint64_t title_id, uint16_t title_version, const char *repo, const char *tag,
                          const char *updated, const char *asset_pattern)
{
    fs_source_t src;
    if (updated == NULL) {
        updated = "";
    }
    if (strlen(repo) >= FS_REPO_MAX || !fs_source_parse(repo, FS_LANG_EN, &src, NULL, 0) || strlen(tag) >= FS_STATE_TAG_MAX ||
        strlen(updated) >= FS_UPDATED_MAX) {
        return false;
    }
    /* one record per repo: a title that changed its ID leaves no stale record behind */
    for (size_t i = 0; i < st->ncias;) {
        bool stale = asset_pattern == NULL || st->cias[i].asset[0] == '\0' || fs_glob_match(asset_pattern, st->cias[i].asset);
        if (stale && st->cias[i].title_id != title_id && fs_github_repo_equal(st->cias[i].repo, repo)) {
            memmove(&st->cias[i], &st->cias[i + 1], (st->ncias - i - 1) * sizeof(st->cias[0]));
            memset(&st->cias[--st->ncias], 0, sizeof(st->cias[0]));
        } else {
            i++;
        }
    }
    fs_cia_record_t *r = (fs_cia_record_t *)fs_state_find_cia(st, title_id);
    if (r == NULL) {
        if (st->ncias == FS_APPS_MAX) {
            return false;
        }
        r = &st->cias[st->ncias++];
    }
    memset(r, 0, sizeof(*r));
    r->title_id = title_id;
    r->title_version = title_version;
    strcpy(r->repo, repo);
    strcpy(r->tag, tag);
    strcpy(r->updated, updated);
    return true;
}

const fs_cia_record_t *fs_state_find_cia_for(const fs_state_t *st, const char *repo, const char *asset_pattern, bool legacy_ok)
{
    for (size_t i = 0; i < st->ncias; i++) {
        const fs_cia_record_t *r = &st->cias[i];
        if (fs_github_repo_equal(r->repo, repo) && (r->asset[0] == '\0' ? legacy_ok : fs_glob_match(asset_pattern, r->asset))) {
            return r;
        }
    }
    return NULL;
}

bool fs_state_set_cia_asset(fs_state_t *st, uint64_t title_id, const char *asset)
{
    fs_cia_record_t *r = (fs_cia_record_t *)fs_state_find_cia(st, title_id);
    if (r == NULL || asset == NULL || !asset_name_ok(asset)) {
        return false;
    }
    strcpy(r->asset, asset); /* fits: asset_name_ok bounds it below FS_ASSET_NAME_MAX */
    return true;
}

const fs_zip_file_record_t *fs_state_find_zip_file(const fs_state_t *st, const char *path)
{
    for (size_t i = 0; i < st->nzip; i++) {
        if (same_file(st->zip[i].path, path)) {
            return &st->zip[i];
        }
    }
    return NULL;
}

/* Where the mark of `app` is; nzip_pending when it has none. */
static size_t pending_at(const fs_state_t *st, const char *app)
{
    size_t i = 0;
    while (i < st->nzip_pending && strcasecmp(st->zip_pending[i], app) != 0) {
        i++;
    }
    return i;
}

bool fs_state_zip_begin(fs_state_t *st, const char *app)
{
    if (app == NULL || app[0] == '\0' || strlen(app) >= FS_APP_NAME_MAX) {
        return false;
    }
    if (pending_at(st, app) < st->nzip_pending) {
        return true;
    }
    if (st->nzip_pending == FS_APPS_MAX) {
        return false;
    }
    strcpy(st->zip_pending[st->nzip_pending++], app);
    return true;
}

static void drop_pending(fs_state_t *st, size_t i)
{
    st->nzip_pending--;
    memmove(st->zip_pending + i, st->zip_pending + i + 1, (st->nzip_pending - i) * sizeof(st->zip_pending[0]));
}

void fs_state_zip_cancel(fs_state_t *st, const char *app)
{
    const size_t i = pending_at(st, app);
    if (i < st->nzip_pending) {
        drop_pending(st, i);
    }
}

bool fs_state_zip_partial(const fs_state_t *st, const char *app)
{
    if (pending_at(st, app) < st->nzip_pending) {
        return true;
    }
    for (size_t i = 0; i < st->nzip; i++) {
        if (strcasecmp(st->zip[i].app, app) == 0 && st->zip[i].tag[0] == '\0') {
            return true;
        }
    }
    return false;
}

/* The first `kept` records stay; the freed slots are zeroed. */
static void cut_zip(fs_state_t *st, size_t kept)
{
    memset(&st->zip[kept], 0, (st->nzip - kept) * sizeof(st->zip[0]));
    st->nzip = kept;
}

void fs_state_zip_complete(fs_state_t *st, const char *app, const char *tag, const char *updated, const char *const *paths, size_t n)
{
    fs_state_zip_cancel(st, app);
    size_t kept = 0;
    for (size_t i = 0; i < st->nzip; i++) {
        if (strcasecmp(st->zip[i].app, app) == 0) {
            size_t k = 0;
            while (k < n && !same_file(paths[k], st->zip[i].path)) {
                k++;
            }
            if (k == n) {
                continue;
            }
            snprintf(st->zip[i].tag, sizeof(st->zip[i].tag), "%s", tag); /* same bounds as the release's own fields */
            snprintf(st->zip[i].updated, sizeof(st->zip[i].updated), "%s", updated);
        }
        if (kept != i) {
            st->zip[kept] = st->zip[i];
        }
        kept++;
    }
    cut_zip(st, kept);
}

bool fs_state_set_zip_file(fs_state_t *st, const char *app, const char *path, const uint8_t sha256[FS_SHA256_SIZE], const char *tag,
                           const char *updated)
{
    if (updated == NULL) {
        updated = "";
    }
    if (app == NULL || path == NULL || tag == NULL || app[0] == '\0' || strlen(app) >= FS_APP_NAME_MAX ||
        strlen(tag) >= FS_STATE_TAG_MAX || strlen(updated) >= FS_UPDATED_MAX || fs_path_check_sd(path) != FS_PATH_OK) {
        return false;
    }
    fs_zip_file_record_t *r = (fs_zip_file_record_t *)fs_state_find_zip_file(st, path);
    if (r == NULL) {
        if (st->nzip == FS_STATE_MAX_ZIPFILES) {
            return false;
        }
        r = &st->zip[st->nzip++];
    }
    memset(r, 0, sizeof(*r));
    strcpy(r->app, app);
    strcpy(r->path, path); /* fits: the path check bounds it to FS_PATH_MAX - 1 */
    memcpy(r->sha256, sha256, FS_SHA256_SIZE);
    strcpy(r->tag, tag);
    strcpy(r->updated, updated);
    return true;
}

size_t fs_state_zip_count(const fs_state_t *st, const char *app)
{
    size_t n = 0;
    for (size_t i = 0; i < st->nzip; i++) {
        n += same_file(st->zip[i].app, app) ? 1 : 0;
    }
    return n;
}

bool fs_state_zip_fits(const fs_state_t *st, const char *const *paths, size_t n)
{
    size_t fresh = 0;
    for (size_t i = 0; i < n; i++) {
        fresh += fs_state_find_zip_file(st, paths[i]) == NULL ? 1 : 0;
    }
    return st->nzip + fresh <= FS_STATE_MAX_ZIPFILES;
}

static bool zip_section(const fs_config_t *cfg, const char *app)
{
    for (size_t j = 0; j < cfg->napps; j++) {
        if (cfg->apps[j].format == FS_APP_FMT_ZIP && same_file(app, cfg->apps[j].name)) {
            return true;
        }
    }
    return false;
}

void fs_state_prune_zip(fs_state_t *st, const fs_config_t *cfg)
{
    size_t kept = 0;
    for (size_t i = 0; i < st->nzip; i++) {
        if (zip_section(cfg, st->zip[i].app)) {
            if (kept != i) {
                st->zip[kept] = st->zip[i];
            }
            kept++;
        }
    }
    cut_zip(st, kept);
    for (size_t i = st->nzip_pending; i-- > 0;) {
        if (!zip_section(cfg, st->zip_pending[i])) {
            drop_pending(st, i);
        }
    }
}

const fs_cia_head_record_t *fs_state_find_cia_head(const fs_state_t *st, const char *repo, const char *asset, const char *tag,
                                                   const char *updated)
{
    if (updated == NULL) {
        updated = "";
    }
    for (size_t i = 0; i < st->ncia_heads; i++) {
        const fs_cia_head_record_t *r = &st->cia_heads[i];
        if (fs_github_repo_equal(r->repo, repo)) {
            bool same = strcmp(r->asset, asset) == 0 && strcmp(r->tag, tag) == 0 && strcmp(r->updated, updated) == 0;
            return same ? r : NULL;
        }
    }
    return NULL;
}

bool fs_state_set_cia_head(fs_state_t *st, const char *repo, const char *asset, const char *tag, const char *updated,
                           uint64_t title_id, uint16_t title_version)
{
    fs_source_t src;
    if (updated == NULL) {
        updated = "";
    }
    if (strlen(repo) >= FS_REPO_MAX || !fs_source_parse(repo, FS_LANG_EN, &src, NULL, 0) || asset[0] == '\0' ||
        strlen(asset) >= FS_ASSET_NAME_MAX || strlen(tag) >= FS_STATE_TAG_MAX || strlen(updated) >= FS_UPDATED_MAX) {
        return false;
    }
    fs_cia_head_record_t *r = NULL;
    for (size_t i = 0; i < st->ncia_heads && r == NULL; i++) {
        if (fs_github_repo_equal(st->cia_heads[i].repo, repo)) {
            r = &st->cia_heads[i];
        }
    }
    if (r == NULL) {
        if (st->ncia_heads == FS_APPS_MAX) {
            return false;
        }
        r = &st->cia_heads[st->ncia_heads++];
    }
    memset(r, 0, sizeof(*r));
    strcpy(r->repo, repo);
    strcpy(r->asset, asset);
    strcpy(r->tag, tag);
    strcpy(r->updated, updated);
    r->title_id = title_id;
    r->title_version = title_version;
    return true;
}

void fs_state_prune_cia_heads(fs_state_t *st, const fs_config_t *cfg)
{
    size_t kept = 0;
    for (size_t i = 0; i < st->ncia_heads; i++) {
        bool named = false;
        for (size_t j = 0; j < cfg->napps && !named; j++) {
            named = cfg->apps[j].format != FS_APP_FMT_3DSX && fs_github_repo_equal(st->cia_heads[i].repo, cfg->apps[j].repo);
        }
        if (named) {
            if (kept != i) {
                st->cia_heads[kept] = st->cia_heads[i];
            }
            kept++;
        }
    }
    for (size_t i = kept; i < st->ncia_heads; i++) {
        memset(&st->cia_heads[i], 0, sizeof(st->cia_heads[i]));
    }
    st->ncia_heads = kept;
}

void fs_state_prune_cias(fs_state_t *st, const fs_config_t *cfg)
{
    size_t kept = 0;
    for (size_t i = 0; i < st->ncias; i++) {
        bool named = false;
        for (size_t j = 0; j < cfg->napps && !named; j++) {
            named = cfg->apps[j].format != FS_APP_FMT_3DSX && fs_github_repo_equal(st->cias[i].repo, cfg->apps[j].repo);
        }
        if (named) {
            if (kept != i) {
                st->cias[kept] = st->cias[i];
            }
            kept++;
        }
    }
    for (size_t i = kept; i < st->ncias; i++) {
        memset(&st->cias[i], 0, sizeof(st->cias[i]));
    }
    st->ncias = kept;
}
