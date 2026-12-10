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

/* The release against what FirmSync recorded (tag, and for Universal-DB the date). `digest_matters`: when the
 * tag is the same but the release has a digest, the bytes may have changed since, so offer it (only a .3dsx can
 * be compared by hash). */
static fs_app_status release_vs_record(const fs_app_entry_t *app, const char *rtag, const char *rupdated,
                                       const fs_release_t *latest, bool digest_matters)
{
    fs_version_t installed;
    if (app->source.kind == FS_SRC_UDB) {
        /* Universal-DB: its versions are free text ("git"), the date of the entry is the signal. Up to date
         * only with a date on both sides, the same date and the same version; an entry with no date
         * says nothing, whatever its version looks like. */
        if (latest->updated[0] == '\0') {
            return FS_APP_UNKNOWN_VERSION;
        }
        return rupdated[0] != '\0' && strcmp(rupdated, latest->updated) == 0 && strcmp(rtag, latest->tag) == 0 ? FS_APP_UP_TO_DATE
                                                                                                             : FS_APP_UPDATE;
    }
    if (strcmp(rtag, latest->tag) == 0) {
        /* Same tag: up to date, unless GitHub's digest says the asset changed since. */
        return latest->has_digest && digest_matters ? FS_APP_UPDATE : FS_APP_UP_TO_DATE;
    }
    if (latest->version_known && fs_version_parse(rtag, &installed)) {
        return fs_version_compare(&latest->version, &installed) > 0 ? FS_APP_UPDATE : FS_APP_UP_TO_DATE;
    }
    return FS_APP_UPDATE; /* tags that cannot be ordered: offer it, the user decides */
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
        s = release_vs_record(app, r->tag, r->updated, latest, true);
    } else {
        s = FS_APP_UNKNOWN_VERSION;
    }
    if (installed_tag != NULL) {
        *installed_tag = tag;
    }
    return s;
}

uint64_t fs_cia_status_title(const fs_cia_record_t *rec, const fs_release_t *latest)
{
    if (rec != NULL) {
        return rec->title_id;
    }
    return latest != NULL && latest->has_unique_id ? fs_cia_title_id_from_unique(latest->unique_id) : 0;
}

fs_app_status fs_cia_status_of(const fs_app_entry_t *app, const fs_cia_record_t *rec, const fs_release_t *latest,
                               const fs_am_title *am, const char **installed_tag)
{
    const char *tag = "";
    fs_app_status s;
    if (!am->queried || fs_cia_status_title(rec, latest) == 0) {
        s = FS_APP_UNKNOWN_VERSION; /* AM could not be asked, or there is no title ID to ask about */
    } else if (!am->installed) {
        s = FS_APP_NOT_INSTALLED;
    } else if (rec == NULL || rec->title_version != am->version) {
        s = FS_APP_UNKNOWN_VERSION; /* installed by someone else, or changed since FirmSync wrote it */
    } else {
        tag = rec->tag;
        s = release_vs_record(app, rec->tag, rec->updated, latest, false); /* the installed bytes are AM's: no digest to compare */
    }
    if (installed_tag != NULL) {
        *installed_tag = tag;
    }
    return s;
}

fs_app_status fs_app_combine_status(fs_part_status dsx, fs_part_status cia)
{
    if (!dsx.present && !cia.present) {
        return FS_APP_NOT_INSTALLED;
    }
    if (!cia.present) {
        return dsx.status;
    }
    if (!dsx.present) {
        return cia.status;
    }
    /* UPDATE, then UNKNOWN, then UP_TO_DATE: a part that was never installed counts only when both were not. */
    if (dsx.status == FS_APP_UPDATE || cia.status == FS_APP_UPDATE) {
        return FS_APP_UPDATE;
    }
    if (dsx.status == FS_APP_UNKNOWN_VERSION || cia.status == FS_APP_UNKNOWN_VERSION) {
        return FS_APP_UNKNOWN_VERSION;
    }
    if (dsx.status == FS_APP_UP_TO_DATE || cia.status == FS_APP_UP_TO_DATE) {
        return FS_APP_UP_TO_DATE;
    }
    return FS_APP_NOT_INSTALLED;
}

bool fs_app_part_offered(fs_part_status part, fs_part_status other)
{
    if (!part.present) {
        return false;
    }
    switch (part.status) {
    case FS_APP_UPDATE:
    case FS_APP_UNKNOWN_VERSION:
        return true;
    case FS_APP_NOT_INSTALLED:
        return !other.present || other.status == FS_APP_NOT_INSTALLED;
    case FS_APP_UP_TO_DATE:
        break;
    }
    return false;
}

size_t fs_apps_missing(const fs_app_status *status, const bool *eligible, size_t n, size_t *out, size_t outmax)
{
    size_t count = 0;
    for (size_t i = 0; i < n; i++) {
        if (eligible[i] && status[i] == FS_APP_NOT_INSTALLED) {
            if (count < outmax) {
                out[count] = i;
            }
            count++;
        }
    }
    return count;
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
