#include "core/udb_icons.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "core/hash.h"

#define URL_PREFIX "https://db.universal-team.net/unistore/"
#define NAME_MAX_LEN 48

static bool fail(char *err, size_t errlen, const char *msg)
{
    if (err != NULL && errlen > 0) {
        snprintf(err, errlen, "%s", msg);
    }
    return false;
}

/* [A-Za-z0-9._-]{1,48}, ending in .t3x, no "..". */
static bool name_ok(const char *s)
{
    size_t len = strlen(s);
    if (len < 1 || len > NAME_MAX_LEN || len < 4 || strcmp(s + len - 4, ".t3x") != 0 || strstr(s, "..") != NULL) {
        return false;
    }
    for (size_t i = 0; i < len; i++) {
        char c = s[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' ||
                  c == '-';
        if (!ok) {
            return false;
        }
    }
    return true;
}

/* A JSON number that is a whole value in 0..max. */
static bool whole(const cJSON *item, double max, double *out)
{
    if (!cJSON_IsNumber(item)) {
        return false;
    }
    double v = item->valuedouble;
    if (!(v >= 0 && v <= max) || v != (double)(long)v) {
        return false;
    }
    *out = v;
    return true;
}

static cJSON *parse(fs_lang lang, const char *json, size_t len, char *err, size_t errlen)
{
    if (json == NULL) {
        fail(err, errlen, FS_TR(lang, "no data", "sin datos"));
        return NULL;
    }
    const char *end = NULL;
    cJSON *root = cJSON_ParseWithLengthOpts(json, len, &end, 0);
    /* the whole input must be one value: only white space may follow it */
    while (root != NULL && end != NULL && end < json + len && (*end == ' ' || *end == '\t' || *end == '\n' || *end == '\r')) {
        end++;
    }
    if (root != NULL && end != json + len) {
        cJSON_Delete(root);
        root = NULL;
    }
    if (root == NULL || !cJSON_IsObject(root)) {
        cJSON_Delete(root);
        fail(err, errlen, FS_TR(lang, "not a JSON object", "no es un objeto JSON"));
        return NULL;
    }
    return root;
}

bool fs_udb_info_parse(fs_lang lang, const char *json, size_t len, fs_udb_info *out, char *err, size_t errlen)
{
    cJSON *root = parse(lang, json, len, err, errlen);
    if (root == NULL) {
        return false;
    }
    bool ok = false;
    fs_udb_info info;
    memset(&info, 0, sizeof info);
    const cJSON *rev = cJSON_GetObjectItemCaseSensitive(root, "revision");
    const cJSON *urls = cJSON_GetObjectItemCaseSensitive(root, "sheetURL");
    double r;
    if (!whole(rev, 2147483647.0, &r)) {
        fail(err, errlen, FS_TR(lang, "revision is missing or not a whole number", "revision falta o no es un número entero"));
    } else if (!cJSON_IsArray(urls)) {
        fail(err, errlen, FS_TR(lang, "sheetURL is missing or not an array", "sheetURL falta o no es una lista"));
    } else {
        info.revision = (long)r;
        ok = true;
        for (const cJSON *u = urls->child; ok && u != NULL; u = u->next) {
            if (info.n == FS_UDB_SHEETS_MAX) {
                ok = fail(err, errlen, FS_TR(lang, "more sheets than allowed", "más hojas de las permitidas"));
            } else if (!cJSON_IsString(u) || strncmp(u->valuestring, URL_PREFIX, strlen(URL_PREFIX)) != 0) {
                ok = fail(err, errlen, FS_TR(lang, "a sheet URL is not under https://db.universal-team.net/unistore/", "una URL de hoja no está bajo https://db.universal-team.net/unistore/"));
            } else if (!name_ok(u->valuestring + strlen(URL_PREFIX))) {
                ok = fail(err, errlen, FS_TR(lang, "a sheet file name is not allowed", "el nombre de archivo de una hoja no está permitido"));
            } else {
                const char *name = u->valuestring + strlen(URL_PREFIX);
                for (int i = 0; ok && i < info.n; i++) {
                    if (strcmp(info.sheets[i].name, name) == 0) {
                        ok = fail(err, errlen, FS_TR(lang, "a sheet is listed twice", "una hoja aparece dos veces"));
                    }
                }
                if (ok) {
                    strcpy(info.sheets[info.n++].name, name); /* fits: name_ok bounds it to 48 */
                }
            }
        }
        if (ok && info.n == 0) {
            ok = fail(err, errlen, FS_TR(lang, "sheetURL is empty", "sheetURL está vacío"));
        }
    }
    cJSON_Delete(root);
    if (ok && out != NULL) {
        *out = info;
    }
    return ok;
}

static bool read_sheet(fs_lang lang, const cJSON *obj, fs_udb_sheets_rec *r, char *err, size_t errlen)
{
    if (!cJSON_IsObject(obj)) {
        return fail(err, errlen, FS_TR(lang, "a sheets entry is not an object", "una entrada de sheets no es un objeto"));
    }
    bool seen_name = false, seen_hash = false, seen_size = false;
    int i = r->n;
    for (const cJSON *item = obj->child; item != NULL; item = item->next) {
        const char *key = item->string;
        if (strcmp(key, "name") == 0 && !seen_name) {
            seen_name = true;
            if (!cJSON_IsString(item) || !name_ok(item->valuestring)) {
                return fail(err, errlen, FS_TR(lang, "a sheet name is not allowed", "el nombre de una hoja no está permitido"));
            }
            strcpy(r->sheets[i].name, item->valuestring); /* fits: name_ok bounds it */
        } else if (strcmp(key, "sha256") == 0 && !seen_hash) {
            seen_hash = true;
            if (!cJSON_IsString(item) || !fs_sha256_from_hex(item->valuestring, r->sheets[i].sha256)) {
                return fail(err, errlen, FS_TR(lang, "a sheet has no valid SHA-256", "una hoja no tiene un SHA-256 válido"));
            }
        } else if (strcmp(key, "size") == 0 && !seen_size) {
            seen_size = true;
            double v;
            if (!whole(item, (double)FS_UDB_SHEET_BYTES_MAX, &v)) {
                return fail(err, errlen, FS_TR(lang, "a sheet size is not a whole number up to 4 MiB", "el tamaño de una hoja no es un entero de hasta 4 MiB"));
            }
            r->sheets[i].size = (uint32_t)v;
        } else {
            return fail(err, errlen, FS_TR(lang, "a sheets entry has an unknown or repeated key", "una entrada de sheets tiene una clave desconocida o repetida"));
        }
    }
    if (!seen_name || !seen_hash || !seen_size) {
        return fail(err, errlen, FS_TR(lang, "a sheets entry is missing name, sha256 or size", "a una entrada de sheets le falta name, sha256 o size"));
    }
    for (int j = 0; j < i; j++) {
        if (strcmp(r->sheets[j].name, r->sheets[i].name) == 0) {
            return fail(err, errlen, FS_TR(lang, "a sheet is listed twice", "una hoja aparece dos veces"));
        }
    }
    r->n++;
    return true;
}

bool fs_udb_sheets_read(fs_lang lang, const char *json, size_t len, fs_udb_sheets_rec *out, char *err, size_t errlen)
{
    cJSON *root = parse(lang, json, len, err, errlen);
    if (root == NULL) {
        return false;
    }
    fs_udb_sheets_rec rec;
    memset(&rec, 0, sizeof rec);
    bool seen_rev = false, seen_sheets = false;
    bool ok = true;
    for (const cJSON *item = root->child; ok && item != NULL; item = item->next) {
        const char *key = item->string;
        if (strcmp(key, "revision") == 0 && !seen_rev) {
            seen_rev = true;
            double v;
            if (!whole(item, 2147483647.0, &v)) {
                ok = fail(err, errlen, FS_TR(lang, "revision is not a whole number", "revision no es un número entero"));
            } else {
                rec.revision = (long)v;
            }
        } else if (strcmp(key, "sheets") == 0 && !seen_sheets) {
            seen_sheets = true;
            if (!cJSON_IsArray(item)) {
                ok = fail(err, errlen, FS_TR(lang, "sheets is not an array", "sheets no es una lista"));
                continue;
            }
            for (const cJSON *s = item->child; ok && s != NULL; s = s->next) {
                if (rec.n == FS_UDB_SHEETS_MAX) {
                    ok = fail(err, errlen, FS_TR(lang, "more sheets than allowed", "más hojas de las permitidas"));
                } else {
                    ok = read_sheet(lang, s, &rec, err, errlen);
                }
            }
        } else {
            ok = fail(err, errlen, FS_TR(lang, "unknown or repeated key", "clave desconocida o repetida"));
        }
    }
    if (ok && (!seen_rev || !seen_sheets)) {
        ok = fail(err, errlen, FS_TR(lang, "revision or sheets is missing", "falta revision o sheets"));
    }
    cJSON_Delete(root);
    if (ok && out != NULL) {
        *out = rec;
    }
    return ok;
}

int fs_udb_sheets_write(const fs_udb_sheets_rec *r, char *buf, size_t n)
{
    if (r->n < 0 || r->n > FS_UDB_SHEETS_MAX) {
        return -1;
    }
    for (int i = 0; i < r->n; i++) {
        if (!name_ok(r->sheets[i].name) || r->sheets[i].size > FS_UDB_SHEET_BYTES_MAX) {
            return -1;
        }
    }
    cJSON *root = cJSON_CreateObject();
    cJSON *arr = root != NULL ? cJSON_AddArrayToObject(root, "sheets") : NULL;
    bool ok = arr != NULL && cJSON_AddNumberToObject(root, "revision", (double)r->revision) != NULL;
    for (int i = 0; ok && i < r->n; i++) {
        char hex[FS_SHA256_HEX_SIZE];
        fs_sha256_to_hex(r->sheets[i].sha256, hex);
        cJSON *e = cJSON_CreateObject();
        ok = e != NULL;
        if (ok) {
            cJSON_AddItemToArray(arr, e);
            ok = cJSON_AddStringToObject(e, "name", r->sheets[i].name) != NULL &&
                 cJSON_AddStringToObject(e, "sha256", hex) != NULL &&
                 cJSON_AddNumberToObject(e, "size", (double)r->sheets[i].size) != NULL;
        }
    }
    char *text = ok ? cJSON_PrintUnformatted(root) : NULL;
    cJSON_Delete(root);
    int result = -1;
    if (text != NULL) {
        size_t len = strlen(text);
        if (len < n && len <= (size_t)INT_MAX) {
            memcpy(buf, text, len + 1);
            result = (int)len;
        }
        free(text);
    }
    return result;
}

bool fs_udb_sheets_current(const fs_udb_sheets_rec *have, const fs_udb_info *latest)
{
    if (have->revision != latest->revision || have->n != latest->n) {
        return false;
    }
    for (int i = 0; i < have->n; i++) {
        if (strcmp(have->sheets[i].name, latest->sheets[i].name) != 0) {
            return false;
        }
    }
    return true;
}

bool fs_udb_icon_locate(int index, const int *counts, int nsheets, int *sheet, int *sub)
{
    if (index < 0 || counts == NULL) {
        return false;
    }
    int rest = index;
    for (int s = 0; s < nsheets; s++) {
        if (rest < counts[s]) {
            *sheet = s;
            *sub = rest;
            return true;
        }
        rest -= counts[s] > 0 ? counts[s] : 0;
    }
    return false;
}

bool fs_udb_parse_color(const char *s, uint32_t *rgb)
{
    if (s == NULL || strlen(s) != 7 || s[0] != '#') {
        return false;
    }
    uint32_t v = 0;
    for (int i = 1; i < 7; i++) {
        char c = s[i];
        uint32_t d;
        if (c >= '0' && c <= '9') {
            d = (uint32_t)(c - '0');
        } else if (c >= 'a' && c <= 'f') {
            d = (uint32_t)(c - 'a' + 10);
        } else if (c >= 'A' && c <= 'F') {
            d = (uint32_t)(c - 'A' + 10);
        } else {
            return false;
        }
        v = (v << 4) | d;
    }
    *rgb = v;
    return true;
}
