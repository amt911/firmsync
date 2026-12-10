#include "core/selfupdate.h"

#include <stdio.h>
#include <string.h>

static char lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

bool fs_self_is_release_version(const char *version)
{
    if (version == NULL || version[0] < '0' || version[0] > '9') {
        return false;
    }
    fs_version_t v;
    if (!fs_version_parse(version, &v)) { /* a suffix ("-dev", "-rc1") fails here */
        return false;
    }
    return v.major != 0 || v.minor != 0 || v.patch != 0;
}

const char *fs_self_asset_name(bool as_cia)
{
    return as_cia ? FS_SELF_ASSET_CIA : FS_SELF_ASSET_3DSX;
}

/* https://github.com/<repo>/releases/download/<tag>/<asset> and nothing else: one tag segment, then the exact asset name at
 * the very end. No "..", "%", "?", "#", "\\", control or blank characters, no extra "/". (Redirects after this first hop
 * may go to another https host: the digest and the size are what bind the bytes.) */
bool fs_self_url_ok(const char *url, const char *repo, const char *asset)
{
    if (url == NULL || repo == NULL || asset == NULL) {
        return false;
    }
    static const char host[] = "https://github.com/";
    static const char tail[] = "/releases/download/";
    const char *parts[3] = {host, repo, tail};
    for (int i = 0; i < 3; i++) {
        for (const char *p = parts[i]; *p != '\0'; p++, url++) {
            if (lower(*p) != lower(*url)) {
                return false;
            }
        }
    }
    const char *slash = strchr(url, '/');
    if (slash == NULL || slash == url || strcmp(slash + 1, asset) != 0) {
        return false;
    }
    for (const char *p = url; *p != '\0'; p++) {
        unsigned char c = (unsigned char)*p;
        if (c <= 0x20 || c >= 0x7f || c == '%' || c == '?' || c == '#' || c == '\\') {
            return false;
        }
    }
    size_t taglen = (size_t)(slash - url);
    if ((taglen == 1 && url[0] == '.') || strstr(url, "..") != NULL || strchr(slash + 1, '/') != NULL) {
        return false;
    }
    return true;
}

static void finish(fs_self_check *out, fs_self_state state, fs_self_why why)
{
    out->state = state;
    out->why = why;
}

void fs_self_decide(const char *running, bool as_cia, const char *repo, const char *json, fs_self_check *out)
{
    memset(out, 0, sizeof(*out));
    const bool dev = !fs_self_is_release_version(running);
    if (json == NULL) {
        finish(out, dev ? FS_SELF_DEV : FS_SELF_NO_RELEASE, FS_SELF_WHY_NONE);
        return;
    }
    fs_release_t rel;
    memset(&rel, 0, sizeof(rel));
    fs_github_result r = fs_github_parse_release(json, fs_self_asset_name(as_cia), &rel);
    if (r == FS_GH_BAD_JSON) {
        finish(out, dev ? FS_SELF_DEV : FS_SELF_REFUSED, dev ? FS_SELF_WHY_NONE : FS_SELF_WHY_BAD_JSON);
        return;
    }
    if (r == FS_GH_NO_RELEASE) {
        finish(out, dev ? FS_SELF_DEV : FS_SELF_NO_RELEASE, FS_SELF_WHY_NONE);
        return;
    }
    out->have_release = true;
    out->release = rel;
    if (dev) { /* shown, never installed */
        finish(out, FS_SELF_DEV, FS_SELF_WHY_NONE);
        return;
    }
    fs_version_t mine;
    if (!rel.version_known || !fs_version_parse(running, &mine)) {
        finish(out, FS_SELF_REFUSED, FS_SELF_WHY_TAG);
        return;
    }
    if (fs_version_compare(&rel.version, &mine) <= 0) {
        finish(out, FS_SELF_UP_TO_DATE, FS_SELF_WHY_NONE);
        return;
    }
    if (rel.prerelease) { /* only a newer one matters, so an older prerelease never reaches this */
        finish(out, FS_SELF_REFUSED, FS_SELF_WHY_PRERELEASE);
        return;
    }
    switch (r) {
    case FS_GH_OK:
        break;
    case FS_GH_NO_ASSET:
        finish(out, FS_SELF_PUBLISHING, FS_SELF_WHY_NO_ASSET);
        return;
    case FS_GH_MANY_ASSETS:
        finish(out, FS_SELF_REFUSED, FS_SELF_WHY_MANY_ASSETS);
        return;
    default:
        finish(out, FS_SELF_REFUSED, FS_SELF_WHY_BAD_ASSET);
        return;
    }
    if (strcmp(rel.asset_name, fs_self_asset_name(as_cia)) != 0 || !rel.has_size) {
        finish(out, FS_SELF_REFUSED, FS_SELF_WHY_BAD_ASSET);
        return;
    }
    if (!rel.has_digest) {
        finish(out, FS_SELF_REFUSED, FS_SELF_WHY_NO_DIGEST);
        return;
    }
    if (repo == NULL || !fs_self_url_ok(rel.asset_url, repo, fs_self_asset_name(as_cia))) {
        finish(out, FS_SELF_REFUSED, FS_SELF_WHY_BAD_URL);
        return;
    }
    finish(out, FS_SELF_AVAILABLE, FS_SELF_WHY_NONE);
}

const char *fs_self_why_message(fs_self_why why, fs_lang lang)
{
    switch (why) {
    case FS_SELF_WHY_BAD_JSON:
        return FS_TR(lang, "the release data is not valid", "los datos de la versión no son válidos");
    case FS_SELF_WHY_PRERELEASE:
        return FS_TR(lang, "the latest release is a prerelease", "la última versión es una preversión");
    case FS_SELF_WHY_TAG:
        return FS_TR(lang, "the release tag is not a version", "la etiqueta de la versión no es un número de versión");
    case FS_SELF_WHY_NO_ASSET:
        return FS_TR(lang, "the release has no file for this build", "la versión no tiene el archivo de esta compilación");
    case FS_SELF_WHY_MANY_ASSETS:
        return FS_TR(lang, "the release lists the file more than once", "la versión lista el archivo más de una vez");
    case FS_SELF_WHY_BAD_ASSET:
        return FS_TR(lang, "the release file is not acceptable (name, size or checksum)", "el archivo de la versión no es aceptable (nombre, tamaño o suma)");
    case FS_SELF_WHY_NO_DIGEST:
        return FS_TR(lang, "GitHub gives no SHA-256 for the file: no checksum, no update", "GitHub no da el SHA-256 del archivo: sin suma no hay actualización");
    case FS_SELF_WHY_BAD_URL:
        return FS_TR(lang, "the file is not from this repository's releases", "el archivo no es de las versiones de este repositorio");
    case FS_SELF_WHY_NONE:
    default:
        return "";
    }
}

uint64_t fs_self_title_id(uint32_t unique_id)
{
    return fs_cia_title_id_from_unique(unique_id);
}

fs_cia_refusal fs_self_cia_check(uint64_t title_id, uint32_t self_unique_id)
{
    return fs_cia_title_check(title_id, self_unique_id, true);
}

fs_self_verify_result fs_self_verify_digest(uint64_t len, const uint8_t sha256[FS_SHA256_SIZE], const fs_release_t *rel)
{
    if (!rel->has_size || len != (uint64_t)rel->asset_size) {
        return FS_SELF_VERIFY_SIZE;
    }
    if (!rel->has_digest || memcmp(sha256, rel->asset_sha256, FS_SHA256_SIZE) != 0) {
        return FS_SELF_VERIFY_DIGEST;
    }
    return FS_SELF_VERIFY_OK;
}

fs_self_verify_result fs_self_verify_buffer(const uint8_t *data, size_t len, const fs_release_t *rel)
{
    uint8_t d[FS_SHA256_SIZE];
    fs_sha256(data, len, d);
    return fs_self_verify_digest(len, d, rel);
}

const char *fs_self_verify_message(fs_self_verify_result r, fs_lang lang)
{
    switch (r) {
    case FS_SELF_VERIFY_SIZE:
        return FS_TR(lang, "the downloaded size does not match GitHub's.", "el tamaño descargado no coincide con el de GitHub.");
    case FS_SELF_VERIFY_DIGEST:
        return FS_TR(lang, "the downloaded SHA-256 does not match GitHub's.", "el SHA-256 descargado no coincide con el de GitHub.");
    case FS_SELF_VERIFY_OK:
    default:
        return "";
    }
}

size_t fs_self_download_cap(const fs_release_t *rel)
{
    size_t generic = fs_asset_size_cap(rel->asset_name);
    return rel->has_size && rel->asset_size < generic ? (size_t)rel->asset_size : generic;
}

bool fs_self_normalize_argv0(const char *argv0, char *out, size_t cap)
{
    static const char prefix[] = "sdmc:/";
    if (cap > 0) {
        out[0] = '\0';
    }
    if (argv0 == NULL || strlen(argv0) >= cap) {
        return false;
    }
    for (size_t i = 0; prefix[i] != '\0'; i++) {
        if (lower(argv0[i]) != prefix[i]) {
            return false;
        }
    }
    memcpy(out, "sdmc:", 5);
    strcpy(out + 5, argv0 + 5);
    return true;
}

fs_self_mode fs_self_pick_mode(bool have_title, uint64_t title_id, uint32_t self_unique_id, const char *norm_argv0)
{
    if (have_title && title_id == fs_self_title_id(self_unique_id)) {
        return FS_SELF_MODE_CIA;
    }
    if (norm_argv0 != NULL && fs_path_has_suffix(norm_argv0, ".3dsx")) {
        return FS_SELF_MODE_3DSX;
    }
    return FS_SELF_MODE_NONE;
}

const char *fs_self_no_mode_message(fs_lang lang)
{
    return FS_TR(lang, "FirmSync could not tell how it was installed (not its own CIA, and no .3dsx path from the launcher)",
                 "FirmSync no pudo saber cómo se instaló (no es su propio CIA y el lanzador no dio ruta de .3dsx)");
}

static void plan_off(fs_self_plan *p, const char *why)
{
    p->enabled = false;
    snprintf(p->off, sizeof(p->off), "%s", why);
}

void fs_self_plan_make(fs_self_plan *p, const char *repo, bool have_title, uint64_t title_id, uint32_t self_unique_id, const char *argv0, const fs_config_t *cfg, fs_lang lang)
{
    memset(p, 0, sizeof(*p));
    char norm[FS_PATH_MAX];
    if (!fs_self_normalize_argv0(argv0, norm, sizeof(norm))) {
        norm[0] = '\0';
    }
    p->mode = fs_self_pick_mode(have_title, title_id, self_unique_id, norm);
    if (!fs_github_repo_valid(repo)) {
        plan_off(p, FS_TR(lang, "this build's update repository is not valid", "el repositorio de actualización de esta compilación no es válido"));
        return;
    }
    if (p->mode == FS_SELF_MODE_NONE) {
        plan_off(p, fs_self_no_mode_message(lang));
        return;
    }
    if (p->mode == FS_SELF_MODE_3DSX) {
        fs_config_error_t e = {0, ""};
        if (cfg == NULL) {
            plan_off(p, FS_TR(lang, "config.ini did not load", "config.ini no se cargó"));
            return;
        }
        if (!fs_config_check_self_destination(cfg, norm, lang, &e)) {
            plan_off(p, e.message);
            return;
        }
        snprintf(p->dest, sizeof(p->dest), "%s", norm);
    }
    p->enabled = true;
}

fs_self_line_kind fs_self_status_line(bool attempted, bool checked, const char *error, bool enabled, const char *off, const fs_self_check *check,
                                      fs_lang lang, char *out, size_t cap)
{
    if (cap == 0) {
        return FS_SELF_LINE_NONE;
    }
    out[0] = '\0';
    if (attempted && !checked) {
        snprintf(out, cap, FS_TR(lang, "FirmSync: could not check (%s).", "FirmSync: no se pudo comprobar (%s)."),
                 error != NULL && error[0] != '\0' ? error : FS_TR(lang, "unknown error", "error desconocido"));
        return FS_SELF_LINE_ERROR;
    }
    if (!checked || check == NULL) {
        return FS_SELF_LINE_NONE;
    }
    switch (check->state) {
    case FS_SELF_REFUSED:
        snprintf(out, cap, FS_TR(lang, "FirmSync %s was not offered: %s.", "No se ofrece FirmSync %s: %s."), check->release.tag, fs_self_why_message(check->why, lang));
        return FS_SELF_LINE_ERROR;
    case FS_SELF_PUBLISHING:
        snprintf(out, cap, FS_TR(lang, "FirmSync %s is being published; try again in a few minutes.", "FirmSync %s se está publicando; inténtalo de nuevo en unos minutos."), check->release.tag);
        return FS_SELF_LINE_NEUTRAL;
    case FS_SELF_AVAILABLE:
        if (enabled) {
            return FS_SELF_LINE_NONE; /* counted as an update */
        }
        snprintf(out, cap, FS_TR(lang, "FirmSync %s is available, but self-update is off: %s.", "FirmSync %s está disponible, pero la autoactualización está desactivada: %s."), check->release.tag,
                 off != NULL ? off : "");
        return FS_SELF_LINE_NEUTRAL;
    case FS_SELF_UP_TO_DATE:
    case FS_SELF_DEV:
    case FS_SELF_NO_RELEASE:
    default:
        return FS_SELF_LINE_NONE;
    }
}
