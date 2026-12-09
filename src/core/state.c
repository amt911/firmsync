#include "core/state.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "cJSON.h"

void fs_state_init(fs_state_t *st)
{
    memset(st, 0, sizeof(*st));
}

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
                       const char *what, char *err, size_t errlen)
{
    if (!cJSON_IsObject(obj)) {
        return fail(err, errlen, "%s no es un objeto", what);
    }
    size_t n = 0;
    for (const cJSON *item = obj->child; item != NULL; item = item->next) {
        const char *path = item->string;
        if (n == FS_STATE_MAX_FILES) {
            return fail(err, errlen, "%s tiene más de %d archivos", what, FS_STATE_MAX_FILES);
        }
        bool path_ok = kind == RELATIVE_PATHS
                           ? fs_path_check_relative(path) == FS_PATH_OK
                           : (fs_path_check_sd(path) == FS_PATH_OK || fs_path_check_ctrnand(path) == FS_PATH_OK);
        if (!path_ok) {
            return fail(err, errlen, "%s: ruta no válida: %s", what, path);
        }
        for (size_t i = 0; i < n; i++) {
            if (strcmp(list[i].path, path) == 0) {
                return fail(err, errlen, "%s: %s aparece dos veces", what, path);
            }
        }
        if (!cJSON_IsString(item) || !fs_sha256_from_hex(item->valuestring, list[n].sha256)) {
            return fail(err, errlen, "%s: %s no tiene un SHA-256 válido", what, path);
        }
        strcpy(list[n].path, path); /* fits: the path check bounds it to FS_PATH_MAX - 1 */
        n++;
    }
    *count = n;
    return true;
}

static bool read_component(const cJSON *obj, const char *name, fs_component_state_t *comp, fs_state_t *st,
                           bool has_release, char *err, size_t errlen)
{
    if (!cJSON_IsObject(obj)) {
        return fail(err, errlen, "\"%s\" no es un objeto", name);
    }
    bool seen_tag = false, seen_files = false, seen_release = false;
    for (const cJSON *item = obj->child; item != NULL; item = item->next) {
        const char *key = item->string;
        if (strcmp(key, "tag") == 0 && !seen_tag) {
            seen_tag = true;
            if (!cJSON_IsString(item) || strlen(item->valuestring) >= FS_STATE_TAG_MAX) {
                return fail(err, errlen, "%s.tag no es un texto de menos de %d caracteres", name,
                            FS_STATE_TAG_MAX);
            }
            strcpy(comp->tag, item->valuestring);
        } else if (strcmp(key, "files") == 0 && !seen_files) {
            seen_files = true;
            if (!read_files(item, ABSOLUTE_PATHS, comp->files, &comp->nfiles, "files", err, errlen)) {
                return false;
            }
        } else if (has_release && strcmp(key, "gm9_release") == 0 && !seen_release) {
            seen_release = true;
            if (!read_files(item, RELATIVE_PATHS, st->gm9_release, &st->ngm9_release, "gm9_release", err,
                            errlen)) {
                return false;
            }
        } else {
            return fail(err, errlen, "%s: clave desconocida o repetida: %s", name, key);
        }
    }
    return true;
}

static bool parse_into(const cJSON *root, fs_state_t *st, char *err, size_t errlen)
{
    if (!cJSON_IsObject(root)) {
        return fail(err, errlen, "state.json no es un objeto JSON");
    }
    bool seen_schema = false, seen_luma = false, seen_gm9 = false;
    for (const cJSON *item = root->child; item != NULL; item = item->next) {
        const char *key = item->string;
        if (strcmp(key, "schema") == 0 && !seen_schema) {
            seen_schema = true;
            if (!cJSON_IsNumber(item) || item->valuedouble != (double)FS_STATE_SCHEMA) {
                return fail(err, errlen, "versión de state.json no soportada");
            }
        } else if (strcmp(key, "luma") == 0 && !seen_luma) {
            seen_luma = true;
            if (!read_component(item, "luma", &st->luma, st, false, err, errlen)) {
                return false;
            }
        } else if (strcmp(key, "godmode9") == 0 && !seen_gm9) {
            seen_gm9 = true;
            if (!read_component(item, "godmode9", &st->gm9, st, true, err, errlen)) {
                return false;
            }
        } else {
            return fail(err, errlen, "clave desconocida o repetida en state.json: %s", key);
        }
    }
    if (!seen_schema) {
        return fail(err, errlen, "state.json no dice su versión (schema)");
    }
    return true;
}

bool fs_state_parse(const char *json, fs_state_t *st, char *err, size_t errlen)
{
    fs_state_init(st);
    if (json == NULL) {
        return fail(err, errlen, "state.json vacío");
    }
    cJSON *root = cJSON_ParseWithOpts(json, NULL, 1);
    if (root == NULL) {
        return fail(err, errlen, "state.json no es JSON válido (¿archivo cortado?)");
    }
    bool ok = parse_into(root, st, err, errlen);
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
         add_files(gm9, "gm9_release", st->gm9_release, st->ngm9_release);

    char *text = ok ? cJSON_Print(root) : NULL;
    cJSON_Delete(root);
    return text;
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
