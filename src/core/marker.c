#include "core/marker.h"

#include <stdio.h>
#include <string.h>

#include "cJSON.h"

static bool word_ok(const char *s, size_t max)
{
    size_t n = s != NULL ? strlen(s) : 0;
    if (n == 0 || n >= max) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x21 || c > 0x7e || c == '"' || c == '\\') {
            return false;
        }
    }
    return true;
}

bool fs_marker_init(fs_ready_marker *m, const char *component, const char *tag)
{
    memset(m, 0, sizeof(*m));
    if (!word_ok(component, sizeof(m->component)) || !word_ok(tag, sizeof(m->tag))) {
        return false;
    }
    strcpy(m->component, component);
    strcpy(m->tag, tag);
    return true;
}

const uint8_t *fs_marker_find(const fs_ready_marker *m, const char *relpath)
{
    for (size_t i = 0; i < m->nfiles; i++) {
        if (strcmp(m->files[i].path, relpath) == 0) {
            return m->files[i].sha256;
        }
    }
    return NULL;
}

bool fs_marker_add(fs_ready_marker *m, const char *relpath, const uint8_t sha256[FS_SHA256_SIZE])
{
    if (m->nfiles >= FS_MARKER_MAX_FILES || relpath == NULL || fs_path_check_relative(relpath) != FS_PATH_OK ||
        fs_marker_find(m, relpath) != NULL) {
        return false;
    }
    fs_file_hash_t *f = &m->files[m->nfiles++];
    snprintf(f->path, sizeof(f->path), "%s", relpath);
    memcpy(f->sha256, sha256, FS_SHA256_SIZE);
    return true;
}

char *fs_marker_serialize(const fs_ready_marker *m)
{
    if (!word_ok(m->component, sizeof(m->component)) || !word_ok(m->tag, sizeof(m->tag))) {
        return NULL;
    }
    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return NULL;
    }
    cJSON *files = cJSON_AddObjectToObject(root, "files"); /* attached at once: Delete(root) frees it */
    bool ok = files != NULL && cJSON_AddNumberToObject(root, "schema", FS_MARKER_SCHEMA) != NULL &&
              cJSON_AddStringToObject(root, "component", m->component) != NULL &&
              cJSON_AddStringToObject(root, "tag", m->tag) != NULL;
    for (size_t i = 0; ok && i < m->nfiles; i++) {
        char hex[FS_SHA256_HEX_SIZE];
        fs_sha256_to_hex(m->files[i].sha256, hex);
        ok = cJSON_AddStringToObject(files, m->files[i].path, hex) != NULL;
    }
    char *text = ok ? cJSON_Print(root) : NULL;
    cJSON_Delete(root);
    return text;
}

static bool fail(char *err, size_t errlen, const char *msg)
{
    if (errlen > 0) {
        snprintf(err, errlen, "%s", msg);
    }
    return false;
}

bool fs_marker_parse(const char *json, fs_lang lang, fs_ready_marker *m, char *err, size_t errlen)
{
    memset(m, 0, sizeof(*m));
    cJSON *root = json != NULL ? cJSON_Parse(json) : NULL;
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return fail(err, errlen, FS_TR(lang, "The ready marker is not valid JSON.", "La marca de listo no es JSON válido."));
    }
    bool seen_schema = false, seen_component = false, seen_tag = false, seen_files = false;
    const char *bad = NULL;
    for (const cJSON *it = root->child; bad == NULL && it != NULL; it = it->next) {
        const char *key = it->string;
        if (strcmp(key, "schema") == 0 && !seen_schema) {
            seen_schema = true;
            if (!cJSON_IsNumber(it) || it->valuedouble != FS_MARKER_SCHEMA) {
                bad = FS_TR(lang, "The ready marker has another schema.", "La marca de listo tiene otro esquema.");
            }
        } else if (strcmp(key, "component") == 0 && !seen_component) {
            seen_component = true;
            if (!cJSON_IsString(it) || !word_ok(it->valuestring, sizeof(m->component))) {
                bad = FS_TR(lang, "The ready marker has no valid component.", "La marca de listo no tiene un componente válido.");
            } else {
                strcpy(m->component, it->valuestring);
            }
        } else if (strcmp(key, "tag") == 0 && !seen_tag) {
            seen_tag = true;
            if (!cJSON_IsString(it) || !word_ok(it->valuestring, sizeof(m->tag))) {
                bad = FS_TR(lang, "The ready marker has no valid tag.", "La marca de listo no tiene una etiqueta válida.");
            } else {
                strcpy(m->tag, it->valuestring);
            }
        } else if (strcmp(key, "files") == 0 && !seen_files) {
            seen_files = true;
            if (!cJSON_IsObject(it)) {
                bad = FS_TR(lang, "The ready marker has no file list.", "La marca de listo no tiene lista de archivos.");
            }
            for (const cJSON *f = cJSON_IsObject(it) ? it->child : NULL; bad == NULL && f != NULL; f = f->next) {
                uint8_t sha[FS_SHA256_SIZE];
                if (!cJSON_IsString(f) || !fs_sha256_from_hex(f->valuestring, sha) || !fs_marker_add(m, f->string, sha)) {
                    bad = FS_TR(lang, "The ready marker has a bad or repeated file entry.", "La marca de listo tiene una entrada de archivo mala o repetida.");
                }
            }
        } else {
            bad = FS_TR(lang, "The ready marker has an unknown or repeated key.", "La marca de listo tiene una clave desconocida o repetida.");
        }
    }
    cJSON_Delete(root);
    if (bad == NULL && !(seen_schema && seen_component && seen_tag && seen_files)) {
        bad = FS_TR(lang, "The ready marker lacks a required key.", "A la marca de listo le falta una clave necesaria.");
    }
    if (bad != NULL) {
        memset(m, 0, sizeof(*m));
        return fail(err, errlen, bad);
    }
    return true;
}

bool fs_marker_file_name(const char *component, const char *tag, char *out, size_t cap)
{
    char safe[FS_STATE_TAG_MAX];
    size_t j = 0;
    if (!word_ok(component, FS_MARKER_COMPONENT_MAX) || tag == NULL || tag[0] == '\0') {
        return false;
    }
    for (size_t i = 0; tag[i] != '\0' && j + 1 < sizeof(safe); i++) {
        char c = tag[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_';
        safe[j++] = ok ? c : '_';
    }
    safe[j] = '\0';
    int n = snprintf(out, cap, "%s-%s.ready.json", component, safe);
    return n > 0 && (size_t)n < cap;
}
