#include "core/selfupdate.h"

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

/* https://github.com/<repo>/releases/download/ : the one place a release file of this repository lives. */
static bool url_is_repo_download(const char *url, const char *repo)
{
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
    if (rel.prerelease) {
        finish(out, FS_SELF_REFUSED, FS_SELF_WHY_PRERELEASE);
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
    switch (r) {
    case FS_GH_OK:
        break;
    case FS_GH_NO_ASSET:
        finish(out, FS_SELF_REFUSED, FS_SELF_WHY_NO_ASSET);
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
    if (repo == NULL || !url_is_repo_download(rel.asset_url, repo)) {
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
