#include "core/apps.h"

#include <string.h>

static char lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

bool fs_app_is_running_binary(const char *app_path, const char *self)
{
    if (app_path == NULL || self == NULL || self[0] == '\0') {
        return false;
    }
    for (; *app_path && *self; app_path++, self++) {
        if (lower(*app_path) != lower(*self)) {
            return false;
        }
    }
    return *app_path == *self;
}

fs_app_status fs_app_status_of(const fs_app_entry_t *app, bool present, const uint8_t file_sha256[FS_SHA256_SIZE],
                               const fs_state_t *st, const fs_release_t *latest, const char **installed_tag)
{
    const char *tag = "";
    fs_app_status s;
    const fs_app_record_t *r = st != NULL ? fs_state_find_app(st, app->path) : NULL;
    if (!present) {
        s = FS_APP_NOT_INSTALLED;
    } else if (latest->has_digest && memcmp(latest->asset_sha256, file_sha256, FS_SHA256_SIZE) == 0) {
        s = FS_APP_UP_TO_DATE; /* the very bytes of the latest release */
        tag = latest->tag;
    } else if (r != NULL && fs_github_repo_equal(r->repo, app->repo) && memcmp(r->sha256, file_sha256, FS_SHA256_SIZE) == 0) {
        tag = r->tag;
        fs_version_t installed;
        if (app->source.kind == FS_SRC_UDB) {
            /* Universal-DB: its versions are free text ("git"), the date of the entry is the signal. Up to date
             * only with a date on both sides, the same date and the same version; an entry with no date
             * says nothing, whatever its version looks like. */
            if (latest->updated[0] == '\0') {
                s = FS_APP_UNKNOWN_VERSION;
            } else if (r->updated[0] != '\0' && strcmp(r->updated, latest->updated) == 0 && strcmp(r->tag, latest->tag) == 0) {
                s = FS_APP_UP_TO_DATE;
            } else {
                s = FS_APP_UPDATE;
            }
        } else if (strcmp(r->tag, latest->tag) == 0) {
            /* Same tag: up to date, unless GitHub's digest says the asset changed since. */
            s = latest->has_digest ? FS_APP_UPDATE : FS_APP_UP_TO_DATE;
        } else if (latest->version_known && fs_version_parse(r->tag, &installed)) {
            s = fs_version_compare(&latest->version, &installed) > 0 ? FS_APP_UPDATE : FS_APP_UP_TO_DATE;
        } else {
            s = FS_APP_UPDATE; /* tags that cannot be ordered: offer it, the user decides */
        }
    } else {
        s = FS_APP_UNKNOWN_VERSION;
    }
    if (installed_tag != NULL) {
        *installed_tag = tag;
    }
    return s;
}

const char *fs_app_status_message(fs_app_status s, fs_lang lang)
{
    switch (s) {
    case FS_APP_NOT_INSTALLED:
        return FS_TR(lang, "Not installed", "No instalada");
    case FS_APP_UP_TO_DATE:
        return FS_TR(lang, "Up to date", "Al día");
    case FS_APP_UPDATE:
        return FS_TR(lang, "Update available", "Actualización disponible");
    case FS_APP_UNKNOWN_VERSION:
        return FS_TR(lang, "Version unknown", "Versión desconocida");
    }
    return FS_TR(lang, "Unknown status", "Estado desconocido");
}
