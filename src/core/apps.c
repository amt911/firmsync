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

bool fs_cia_head_from_bytes(const uint8_t *bytes, size_t len, uint64_t file_len, fs_cia_head *out)
{
    fs_cia_info info;
    memset(out, 0, sizeof(*out));
    if (bytes == NULL || fs_cia_parse_head(bytes, len, file_len, &info) != FS_CIA_OK) {
        return false;
    }
    out->known = true;
    out->title_id = info.title_id;
    out->title_version = info.title_version;
    return true;
}

uint64_t fs_cia_head_file_len(bool has_size, uint32_t asset_size, uint64_t reported, bool complete, size_t got)
{
    if (has_size) {
        return asset_size;
    }
    if (reported > 0) {
        return reported;
    }
    return complete ? got : 0;
}

bool fs_cia_head_wanted(const fs_cia_record_t *rec, const fs_am_title *am)
{
    if (rec == NULL) {
        return true;
    }
    return am != NULL && am->queried && am->installed && am->version != rec->title_version;
}

uint64_t fs_cia_status_title(const fs_cia_record_t *rec, const fs_release_t *latest, const fs_cia_head *head)
{
    if (rec != NULL) {
        return rec->title_id;
    }
    if (head != NULL && head->known) {
        return head->title_id;
    }
    return latest != NULL && latest->has_unique_id ? fs_cia_title_id_from_unique(latest->unique_id) : 0;
}

fs_app_status fs_cia_status_of(const fs_app_entry_t *app, const fs_cia_record_t *rec, const fs_release_t *latest,
                               const fs_cia_head *head, const fs_am_title *am, const char **installed_tag)
{
    const char *tag = "";
    fs_app_status s;
    uint64_t id = fs_cia_status_title(rec, latest, head);
    if (!am->queried || id == 0) {
        s = FS_APP_UNKNOWN_VERSION; /* AM could not be asked, or there is no title ID to ask about */
    } else if (!am->installed) {
        s = FS_APP_NOT_INSTALLED;
    } else if (rec != NULL && rec->title_version == am->version) {
        tag = rec->tag;
        s = release_vs_record(app, rec->tag, rec->updated, latest, false); /* the installed bytes are AM's: no digest to compare */
    } else if (head != NULL && head->known && head->title_id == id) {
        /* installed by another tool, or changed since FirmSync wrote it: AM's version against the release's */
        if (am->version < head->title_version) {
            s = FS_APP_UPDATE;
        } else {
            s = FS_APP_UP_TO_DATE;
            tag = am->version == head->title_version ? latest->tag : "";
        }
    } else {
        s = FS_APP_UNKNOWN_VERSION; /* installed by someone else, and nothing says which version the release has */
    }
    if (installed_tag != NULL) {
        *installed_tag = tag;
    }
    return s;
}

bool fs_zip_head_wanted(const fs_app_entry_t *app, const fs_cia_record_t *rec, const fs_am_title *am, size_t nfiles,
                        size_t sections, const fs_release_t *latest)
{
    if (app->payload[0] != '\0' || !latest->has_size || latest->asset_size > FS_ZIP_HEAD_MAX || (rec == NULL && nfiles > 0) || sections != 1) {
        return false;
    }
    return fs_cia_head_wanted(rec, am);
}

/* Is the cached head's file the one this section installs? A plain .cia is never a zip app's, whatever the pattern. */
static bool head_is_of(const fs_app_entry_t *e, const char *asset)
{
    if (e->format != FS_APP_FMT_ZIP) {
        return fs_glob_match(e->cia_asset, asset);
    }
    return !fs_glob_match("*.cia", asset) && fs_glob_match(e->zip_asset, asset);
}

fs_app_status fs_zip_status_of(const fs_app_entry_t *app, const fs_zip_installed *in, const fs_release_t *latest,
                               const char **installed_tag)
{
    const char *tag = "";
    fs_app_status s;
    if (in->cia != NULL || (in->nfiles == 0 && in->head != NULL && in->head->known)) {
        s = fs_cia_status_of(app, in->cia, latest, in->head, in->am, &tag);
    } else if (in->nfiles == 0) {
        s = FS_APP_NOT_INSTALLED;
    } else if (!in->files_intact) {
        s = FS_APP_UNKNOWN_VERSION; /* a file FirmSync wrote has changed since */
    } else {
        tag = in->files_tag != NULL ? in->files_tag : "";
        s = release_vs_record(app, tag, in->files_updated != NULL ? in->files_updated : "", latest, false);
    }
    if (in->files_partial && s == FS_APP_UP_TO_DATE) {
        s = FS_APP_UNKNOWN_VERSION;
        tag = "";
    }
    if (installed_tag != NULL) {
        *installed_tag = tag;
    }
    return s;
}

size_t fs_apps_cia_sections(const fs_config_t *cfg, const char *repo)
{
    size_t n = 0;
    for (size_t j = 0; j < cfg->napps; j++) {
        n += fs_app_pinned_pattern(&cfg->apps[j]) != NULL && fs_github_repo_equal(cfg->apps[j].repo, repo) ? 1 : 0;
    }
    return n;
}

uint64_t fs_apps_installed_title(const fs_config_t *cfg, const fs_state_t *st, size_t app, uint64_t checked)
{
    if (app >= cfg->napps) {
        return 0;
    }
    const fs_app_entry_t *e = &cfg->apps[app];
    const bool zip = e->format == FS_APP_FMT_ZIP;
    const fs_cia_record_t *rec = fs_state_find_cia_for(st, e->repo, zip ? e->zip_asset : e->cia_asset, fs_apps_cia_sections(cfg, e->repo) == 1);
    if (rec == NULL && checked != 0) {
        return checked;
    }
    fs_cia_head head = {false, 0, 0};
    for (size_t i = 0; i < st->ncia_heads; i++) {
        const fs_cia_head_record_t *c = &st->cia_heads[i];
        if (fs_github_repo_equal(c->repo, e->repo) && head_is_of(e, c->asset)) {
            head = (fs_cia_head){true, c->title_id, c->title_version};
        }
    }
    return fs_cia_status_title(rec, NULL, &head);
}

int fs_apps_title_owner(const fs_config_t *cfg, const fs_state_t *st, size_t app, uint64_t title_id)
{
    if (st == NULL || app >= cfg->napps) {
        return -1;
    }
    const fs_cia_record_t *rec = fs_state_find_cia(st, title_id);
    if (rec == NULL) {
        return -1;
    }
    for (size_t j = 0; j < cfg->napps; j++) {
        const char *pat = fs_app_pinned_pattern(&cfg->apps[j]);
        if (pat == NULL || !fs_github_repo_equal(rec->repo, cfg->apps[j].repo)) {
            continue;
        }
        /* a record that names its file belongs to the section whose file it is; one that does not, to the first section of the repo */
        if (rec->asset[0] == '\0' || fs_glob_match(pat, rec->asset)) {
            if (j != app) {
                return (int)j;
            }
            if (rec->asset[0] == '\0') {
                return -1; /* the first section is the app itself: its own title */
            }
        }
    }
    return -1;
}

fs_pick_action fs_pick_decide(fs_github_result r, bool can_ask)
{
    if (r != FS_GH_MANY_ASSETS) {
        return FS_PICK_NONE;
    }
    return can_ask ? FS_PICK_ASK : FS_PICK_SKIP;
}

const char *fs_pick_needed_message(fs_lang lang)
{
    return FS_TR(lang, "Choose a file first: the release has several (press X on the app).",
                 "Elige un archivo primero: la versión trae varios (pulsa X en la app).");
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

size_t fs_apps_with_status(const fs_app_status *status, const bool *eligible, size_t n, fs_app_status want, size_t *out, size_t outmax)
{
    size_t count = 0;
    for (size_t i = 0; i < n; i++) {
        if (eligible[i] && status[i] == want) {
            if (count < outmax) {
                out[count] = i;
            }
            count++;
        }
    }
    return count;
}

bool fs_app_update_all_ok(fs_part_status dsx, fs_part_status cia)
{
    return !(dsx.present && dsx.status == FS_APP_UNKNOWN_VERSION) && !(cia.present && cia.status == FS_APP_UNKNOWN_VERSION);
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
