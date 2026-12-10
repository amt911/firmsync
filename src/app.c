#include "app.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "core/msgfmt.h"
#include "core/appslist.h"
#include "core/content.h"
#include "core/extras.h"
#include "core/marker.h"
#include "core/ui_view_gm9.h"
#include "core/ratelimit.h"
#include "fsutil.h"
#include "log.h"
#include "luma.h"
#include "version.h"
#include "zip_reader.h"

#define API_BASE "https://api.github.com/repos/"
#define API_MAX (1024u * 1024u)
#define UDB_MAX (6u * 1024u * 1024u) /* data/full.json: 2.3 MB raw today */

static void say(fs_app *app, bool error, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static bool save_state(fs_app *app, char *err, size_t errlen);

static void say(fs_app *app, bool error, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(app->message, sizeof(app->message), fmt, ap);
    va_end(ap);
    app->message_is_error = error;
    app->message_seq++;
    fs_log("%s%s", error ? "ERROR: " : "", app->message);
}

/* "errno 2", "larger than allowed", ...: why fs_read_file_ex failed, in the app's language. */
static const char *why_text(const fs_app *app, const fs_io_fail *f, char *buf, size_t n)
{
    fs_io_fail_text(f, app->lang, buf, n);
    return buf;
}

static void read_sd_versions(fs_app *app)
{
    fs_comp *luma = &app->comps[0], *gm9 = &app->comps[1];
    luma->have_sd = fs_file_version(app->cfg.luma.sd_path, "Luma3DS v", &luma->sd);
    gm9->have_sd = fs_file_version(app->cfg.gm9.sd_payload_path, "GodMode9 v", &gm9->sd);
}

static void load_config(fs_app *app)
{
    uint8_t *text = NULL;
    size_t len = 0;
    fs_config_error_t cerr;
    app->cfg_ok = false;
    if (!fs_file_exists(FS_CONFIG_PATH)) {
        char buf[2048];
        size_t n = fs_config_default_text(buf, sizeof(buf));
        char err[FS_MSG_MAX] = "";
        fs_write_req req = {FS_CONFIG_PATH, (const uint8_t *)buf, n, FS_KIND_FILE, NULL, false, app->lang};
        if (n >= sizeof(buf) || !fs_safe_write(&req, err, sizeof(err))) {
            snprintf(app->cfg_error, sizeof(app->cfg_error), FS_TR(app->lang, "Could not create %s: %s", "No se pudo crear %s: %s"),
                     FS_CONFIG_PATH, err);
            return;
        }
        fs_log(FS_TR(app->lang, "created %s with the defaults", "creado %s con los valores por defecto"), FS_CONFIG_PATH);
    }
    fs_io_fail why;
    char wbuf[48];
    if (!fs_read_file_ex(FS_CONFIG_PATH, 64 * 1024, &text, &len, &why)) {
        snprintf(app->cfg_error, sizeof(app->cfg_error), FS_TR(app->lang, "Could not read %s (%s). Check the SD card.", "No se pudo leer %s (%s). Revisa la SD."), FS_CONFIG_PATH, why_text(app, &why, wbuf, sizeof(wbuf)));
        return;
    }
    app->lang = fs_config_peek_language((const char *)text, len); /* errors below already in it */
    app->cfg_ok = fs_config_parse((const char *)text, len, app->lang, &app->cfg, &cerr);
    free(text);
    if (!app->cfg_ok) {
        snprintf(app->cfg_error, sizeof(app->cfg_error), FS_TR(app->lang, "config.ini, line %d: %s", "config.ini, línea %d: %s"), cerr.line,
                 cerr.message);
    }
}

/* apps.ini after config.ini: absent = no apps; a broken one drops the apps and keeps the message for
 * the Apps page (Luma and GodMode9 carry on). */
static void load_apps(fs_app *app)
{
    uint8_t *text = NULL;
    size_t len = 0;
    app->cfg.napps = 0;
    app->apps_error[0] = '\0';
    if (!fs_file_exists(FS_APPS_PATH)) {
        return;
    }
    fs_io_fail why;
    char wbuf[48];
    if (!fs_read_file_ex(FS_APPS_PATH, 64 * 1024, &text, &len, &why)) {
        snprintf(app->apps_error, sizeof(app->apps_error), FS_TR(app->lang, "Could not read %s (%s). Check the SD card.", "No se pudo leer %s (%s). Revisa la SD."), FS_APPS_PATH, why_text(app, &why, wbuf, sizeof(wbuf)));
        fs_log("ERROR %s", app->apps_error);
        return;
    }
    fs_config_error_t cerr = {0, ""};
    if (fs_config_parse_apps((const char *)text, len, app->lang, &app->cfg, &cerr)) {
        fs_log(FS_TR(app->lang, "apps.ini: %d apps", "apps.ini: %d apps"), (int)app->cfg.napps);
    } else if (cerr.line > 0) {
        snprintf(app->apps_error, sizeof(app->apps_error), FS_TR(app->lang, "apps.ini, line %d: %s", "apps.ini, línea %d: %s"), cerr.line, cerr.message);
        fs_log("ERROR %s", app->apps_error);
    } else {
        snprintf(app->apps_error, sizeof(app->apps_error), "apps.ini: %s", cerr.message);
        fs_log("ERROR %s", app->apps_error);
    }
    free(text);
}

/* state.json: missing = empty and fine. Unreadable, too big, broken, newer schema or out of memory: a
 * warning in the log, empty in memory and state_ok false, so nothing ever overwrites the file (it may hold
 * the Luma and GodMode9 records) until the user fixes it. */
static void load_state(fs_app *app)
{
    uint8_t *text = NULL;
    size_t len = 0;
    fs_state_init(&app->state);
    app->state_ok = true;
    if (!fs_file_exists(FS_STATE_PATH)) {
        return;
    }
    app->state_ok = false;
    fs_io_fail why;
    char wbuf[48];
    if (!fs_read_file_ex(FS_STATE_PATH, 256 * 1024, &text, &len, &why)) {
        fs_log(FS_TR(app->lang, "WARNING: could not read %s (%s); state.json will not be written", "AVISO: no se pudo leer %s (%s); no se escribirá state.json"), FS_STATE_PATH, why_text(app, &why, wbuf, sizeof(wbuf)));
        return;
    }
    char *json = malloc(len + 1);
    if (json == NULL) {
        fs_log(FS_TR(app->lang, "WARNING: out of memory reading %s; state.json will not be written", "AVISO: sin memoria al leer %s; no se escribirá state.json"), FS_STATE_PATH);
    } else {
        memcpy(json, text, len);
        json[len] = '\0';
        char err[FS_MSG_MAX] = "";
        if (fs_state_parse(json, app->lang, &app->state, err, sizeof(err))) {
            app->state_ok = true;
        } else {
            fs_log(FS_TR(app->lang, "WARNING: %s is unusable (%s); treated as empty and not overwritten", "AVISO: %s no se puede usar (%s); se trata como vacío y no se sobrescribe"), FS_STATE_PATH, err);
        }
        free(json);
    }
    free(text);
}

static void refresh_app_file(fs_app *app, int i);

void fs_app_init(fs_app *app)
{
    memset(app, 0, sizeof(*app));
    app->lang = FS_LANG_EN;
    app->rate_remaining = -1;
    fs_comp *luma = &app->comps[0], *gm9 = &app->comps[1];
    *luma = (fs_comp){.name = "Luma3DS", .kind = FS_COMPONENT_LUMA, .repo = "LumaTeam/Luma3DS",
                      .pattern = "Luma3DSv*.zip"};
    *gm9 = (fs_comp){.name = "GodMode9", .kind = FS_COMPONENT_GM9, .repo = "d0k3/GodMode9",
                     .pattern = "GodMode9-*.zip"};
    fs_make_parents(FS_APP_DIR "/x");
    bool rotated = fs_log_rotate();
    if (rotated) {
        fs_log("log rotated: the previous log is log.old.txt");
    }
    fs_log("FirmSync v%s", FIRMSYNC_VERSION);
    load_config(app);
    app->luma_running = fs_luma_running_version(&app->running);
    if (!app->cfg_ok) {
        say(app, true, "%s", app->cfg_error);
        return;
    }
    luma->enabled = app->cfg.luma.enabled;
    gm9->enabled = app->cfg.gm9.enabled;
    read_sd_versions(app);
    load_apps(app);
    load_state(app);
    char err[FS_MSG_MAX] = "";
    app->net_ready = fs_net_init(app->lang, err, sizeof(err));
    if (!app->net_ready) {
        say(app, true, "%s", err);
    }
}

static void free_udb(fs_app *app);

void fs_app_exit(fs_app *app)
{
    free_udb(app);
    if (app->net_ready) {
        fs_net_exit();
    }
    fs_log("%s", FS_TR(app->lang, "FirmSync exits", "FirmSync sale"));
}

/* A limit answer: say when it resets (the console's own clock added to the server's countdown). */
void fs_app_explain_http(fs_lang lang, fs_source_kind kind, long status, const fs_rate_info *info, bool limited,
                         char *out, size_t outlen)
{
    if (limited && info->wait_s >= 0) {
        time_t now = time(NULL);
        const struct tm *tmv = gmtime(&now); /* the 3DS RTC holds local time */
        int h = tmv ? tmv->tm_hour : -1, m = tmv ? tmv->tm_min : -1;
        fs_rate_limit_message_for(fs_source_label(kind), info->wait_s, h, m, lang, out, outlen);
        return;
    }
    snprintf(out, outlen, FS_TR(lang, "%s answered HTTP %ld.", "%s respondió HTTP %ld."), fs_source_label(kind), status);
}

#ifdef FIRMSYNC_FAKE_LUMA_RELEASE
/* Emulator tests only (refused by make cia, drawn as TEST BUILD): Luma3DS's release JSON and its archive come from
 * sdmc:/3ds/firmsync/fake-luma/ instead of GitHub, and GodMode9's from fake-gm9/ when that folder has a release.json
 * (without it GodMode9 uses the network as usual). Everything after the fetch (size, digest, zip, plan, marker, the
 * install) is the real code. */
#define FAKE_LUMA_DIR FS_APP_DIR "/fake-luma"
#define FAKE_GM9_DIR FS_APP_DIR "/fake-gm9"
static bool fake_get(const char *dir, const char *file, size_t max_len, fs_net_response *resp)
{
    char path[FS_PATH_MAX];
    uint8_t *data = NULL;
    size_t len = 0;
    memset(resp, 0, sizeof(*resp));
    if (snprintf(path, sizeof(path), "%s/%s", dir, file) >= (int)sizeof(path) || !fs_read_file(path, max_len, &data, &len)) {
        return false;
    }
    resp->body = realloc(data, len + 1);
    if (resp->body == NULL) {
        free(data);
        return false;
    }
    resp->body[len] = '\0';
    resp->len = len;
    resp->status = 200;
    return true;
}

static bool fake_gm9_on(void)
{
    return fs_file_exists(FAKE_GM9_DIR "/release.json");
}
#endif

typedef enum { FETCH_OK, FETCH_FAIL, FETCH_RATE_LIMITED } fetch_result;

static void log_check_error(const fs_app *app, const char *name, const char *err)
{
    fs_log(FS_TR(app->lang, "ERROR checking %s: %s", "ERROR comprobando %s: %s"), name, err);
}

static void free_udb(fs_app *app)
{
    fs_udb_free(app->udb);
    app->udb = NULL;
    app->udb_state = 0;
    app->udb_error[0] = '\0';
}

/* Universal-DB is one static file for all its apps: downloaded once per check (gzip when curl has it),
 * kept for the apps that follow and freed when the check ends. */
static bool fetch_udb(fs_app *app, const fs_source_t *src, const char *name, fs_net_progress progress, void *pctx, char *err, size_t errlen)
{
    if (app->udb_state == 0) {
        char url[128], neterr[200] = "";
        fs_net_response resp;
        app->udb_state = 2;
        if (!fs_source_api_url(src, url, sizeof(url))) {
            snprintf(app->udb_error, sizeof(app->udb_error), "%s", FS_TR(app->lang, "Address too long.", "Dirección demasiado larga."));
        } else if (!fs_net_get(url, "application/json", true, UDB_MAX, progress, pctx, &resp, app->lang, neterr, sizeof(neterr))) {
            snprintf(app->udb_error, sizeof(app->udb_error), "%s", neterr);
        } else if (resp.status != 200) {
            snprintf(app->udb_error, sizeof(app->udb_error), FS_TR(app->lang, "%s answered HTTP %ld.", "%s respondió HTTP %ld."),
                     fs_source_label(FS_SRC_UDB), resp.status);
            fs_net_free(&resp);
        } else {
            /* parsed once, here; the raw text is not kept */
            app->udb = fs_udb_parse((const char *)resp.body);
            if (app->udb == NULL) {
                snprintf(app->udb_error, sizeof(app->udb_error), "%s",
                         fs_source_result_message(FS_GH_BAD_JSON, FS_SRC_UDB, app->lang));
            } else {
                app->udb_state = 1;
                fs_log(FS_TR(app->lang, "Universal-DB: data file downloaded (%zu bytes)", "Universal-DB: archivo de datos descargado (%zu bytes)"), resp.len);
            }
            fs_net_free(&resp);
        }
    }
    if (app->udb_state != 1) {
        snprintf(err, errlen, "%s", app->udb_error);
        log_check_error(app, name, err);
        return false;
    }
    return true;
}

/* One release object of the answer for one asset pattern (NULL pattern: not asked, FS_GH_NO_ASSET). */
static fs_github_result parse_one(const fs_app *app, const fs_source_t *src, const char *body, bool list, const char *pattern,
                                  fs_release_t *out)
{
    if (pattern == NULL) {
        return FS_GH_NO_ASSET;
    }
    if (src->kind == FS_SRC_GITLAB) {
        return fs_gitlab_pick_release(body, src, pattern, out);
    }
    if (src->kind == FS_SRC_CODEBERG) {
        return fs_forge_pick_release(body, src, pattern, app->cfg.include_prereleases, out);
    }
    return list ? fs_github_pick_release(body, pattern, app->cfg.include_prereleases, out)
                : fs_github_parse_release(body, pattern, out);
}

/* The one request of a check, for Luma, GodMode9 and every app. GitHub: `list` asks for the last five
 * releases (prereleases, apps), otherwise only /releases/latest. The answer is read for up to two asset patterns
 * (the .3dsx and the .cia of an app): gr[0] / gr[1] say what each found, in out / cia_out. FETCH_OK means the
 * site answered, not that the patterns were found. On failure `err` says why. */
static fetch_result fetch_releases(fs_app *app, const char *name, const fs_source_t *src, const char *pattern,
                                   const char *cia_pattern, bool list, fs_release_t *out, fs_release_t *cia_out,
                                   fs_github_result gr[2], char *err, size_t errlen)
{
    gr[0] = gr[1] = FS_GH_NO_ASSET;
    if (src->kind == FS_SRC_UDB) {
        if (!fetch_udb(app, src, name, NULL, NULL, err, errlen)) {
            return FETCH_FAIL;
        }
        gr[0] = pattern != NULL ? fs_udb_lookup(app->udb, src, pattern, out) : FS_GH_NO_ASSET;
        gr[1] = cia_pattern != NULL ? fs_udb_lookup(app->udb, src, cia_pattern, cia_out) : FS_GH_NO_ASSET;
        return FETCH_OK;
    }
    char url[300], neterr[200] = "";
    if (src->kind == FS_SRC_GITHUB && !list) {
        snprintf(url, sizeof(url), API_BASE "%s/releases/latest", src->path);
    } else if (!fs_source_api_url(src, url, sizeof(url))) {
        snprintf(err, errlen, "%s", FS_TR(app->lang, "Address too long.", "Dirección demasiado larga."));
        return FETCH_FAIL;
    }
    fs_net_response resp;
#ifdef FIRMSYNC_FAKE_LUMA_RELEASE
    if (strcmp(name, "Luma3DS") == 0 || (strcmp(name, "GodMode9") == 0 && fake_gm9_on())) {
        if (!fake_get(strcmp(name, "Luma3DS") == 0 ? FAKE_LUMA_DIR : FAKE_GM9_DIR, "release.json", API_MAX, &resp)) {
            snprintf(err, errlen, "%s", "fake release.json missing");
            return FETCH_FAIL;
        }
        gr[0] = parse_one(app, src, (const char *)resp.body, list, pattern, out);
        fs_net_free(&resp);
        return FETCH_OK;
    }
#endif
    if (!fs_net_get(url, src->kind == FS_SRC_GITHUB ? "application/vnd.github+json" : "application/json", false, API_MAX, NULL,
                    NULL, &resp, app->lang, neterr, sizeof(neterr))) {
        snprintf(err, errlen, "%s", neterr);
        log_check_error(app, name, neterr);
        return FETCH_FAIL;
    }
    fs_rate_info info;
    fs_rate_limit_read(resp.headers, src->kind, &info);
    if (src->kind == FS_SRC_GITHUB && info.remaining >= 0) {
        app->rate_remaining = (int)info.remaining; /* the footer counts GitHub's requests only */
    }
    if (resp.status != 200) {
        bool limited = fs_rate_info_limited(resp.status, &info);
        fs_app_explain_http(app->lang, src->kind, resp.status, &info, limited, err, errlen);
        log_check_error(app, name, err);
        fs_net_free(&resp);
        return limited ? FETCH_RATE_LIMITED : FETCH_FAIL;
    }
    const char *body = (const char *)resp.body;
    gr[0] = parse_one(app, src, body, list, pattern, out);
    gr[1] = parse_one(app, src, body, list, cia_pattern, cia_out);
    fs_net_free(&resp);
    return FETCH_OK;
}

/* The same for Luma, GodMode9: one pattern, anything but a match is an error. */
static fetch_result fetch_latest(fs_app *app, const char *name, const fs_source_t *src, const char *pattern, bool list,
                                 fs_release_t *out, char *err, size_t errlen)
{
    fs_github_result gr[2];
    fs_release_t unused;
    fetch_result r = fetch_releases(app, name, src, pattern, NULL, list, out, &unused, gr, err, errlen);
    if (r != FETCH_OK) {
        return r;
    }
    if (gr[0] != FS_GH_OK) {
        snprintf(err, errlen, "%s", fs_source_result_message(gr[0], src->kind, app->lang));
        log_check_error(app, name, err);
        return FETCH_FAIL;
    }
    return FETCH_OK;
}

static fetch_result check_one(fs_app *app, fs_comp *c)
{
    c->checked = false;
    c->status = FS_CS_ERROR;
    fs_source_t gh = {FS_SRC_GITHUB, ""};
    snprintf(gh.path, sizeof(gh.path), "%s", c->repo);
    fetch_result r = fetch_latest(app, c->name, &gh, c->pattern, app->cfg.include_prereleases, &c->latest, c->error,
                                  sizeof(c->error));
    if (r != FETCH_OK) {
        return r;
    }
    c->checked = true;
    bool newer = !c->latest.version_known || !c->have_sd || fs_version_compare(&c->latest.version, &c->sd) > 0;
    c->status = newer ? FS_CS_UPDATE : FS_CS_UP_TO_DATE;
    c->error[0] = '\0';
    fs_log(FS_TR(app->lang, "%s: latest %s%s, on the SD %s", "%s: última %s%s, en la SD %s"), c->name, c->latest.tag,
           c->latest.version_known ? "" : FS_TR(app->lang, " (unknown)", " (desconocida)"),
           c->have_sd ? FS_TR(app->lang, "present", "presente") : FS_TR(app->lang, "not found", "no encontrada"));
    return FETCH_OK;
}

/* Reads the file of app `i`: present, its SHA-256, and the tag state.json knows for it. */
static void refresh_app_file(fs_app *app, int i)
{
    const fs_app_entry_t *e = &app->cfg.apps[i];
    fs_app_rt *rt = &app->apps[i];
    uint8_t *data = NULL;
    size_t len = 0;
    memset(rt->sha256, 0, sizeof(rt->sha256));
    rt->installed_tag[0] = '\0';
    rt->present = fs_file_exists(e->path);
    if (rt->present && fs_read_file(e->path, FS_ASSET_MAX_SIZE, &data, &len)) {
        fs_sha256(data, len, rt->sha256);
        const fs_app_record_t *rec = fs_state_find_app(&app->state, e->path);
        if (rec != NULL && fs_github_repo_equal(rec->repo, e->repo) && memcmp(rec->sha256, rt->sha256, FS_SHA256_SIZE) == 0) {
            snprintf(rt->installed_tag, sizeof(rt->installed_tag), "%s", rec->tag);
        }
    }
    free(data);
}

/* The head of a release's .cia: its first bytes, up to the end of the TMD, are enough for the title ID and version (an app
 * installed by FBI or Universal-Updater has no record of FirmSync's, and Universal-DB's `unique_ids` give no version). */
#define CIA_HEAD_FETCH_MAX (64u * 1024u)

typedef struct {
    uint8_t *buf;
    size_t len;
    uint64_t total; /* Content-Length, as curl reports it: the file length when the source gives no size */
} cia_head_sink;

static bool cia_head_chunk(void *ctx, const uint8_t *data, size_t n)
{
    cia_head_sink *s = ctx;
    size_t take = n < CIA_HEAD_FETCH_MAX - s->len ? n : CIA_HEAD_FETCH_MAX - s->len;
    memcpy(s->buf + s->len, data, take);
    s->len += take;
    return s->len < CIA_HEAD_FETCH_MAX; /* enough: stop the download here */
}

static bool cia_head_progress(void *ctx, uint64_t done, uint64_t total)
{
    (void)done;
    cia_head_sink *s = ctx;
    if (total > s->total) {
        s->total = total;
    }
    return true;
}

/* What the head of `lc`'s .cia says: from state.json when this release was read before, else fetched (64 KiB at most, never
 * written to the SD) and cached. Not known when it cannot be fetched or parsed: the status then stays "Version unknown". */
static fs_cia_head cia_head_of(fs_app *app, const fs_app_entry_t *e, const fs_release_t *lc)
{
    fs_cia_head h = {false, 0, 0};
    const fs_cia_head_record_t *c = fs_state_find_cia_head(&app->state, e->repo, lc->asset_name, lc->tag, lc->updated);
    if (c != NULL) {
        h.known = true;
        h.title_id = c->title_id;
        h.title_version = c->title_version;
        return h;
    }
    cia_head_sink s = {malloc(CIA_HEAD_FETCH_MAX), 0, 0};
    if (s.buf == NULL) {
        fs_log(FS_TR(app->lang, "%s: no memory to read the .cia header", "%s: sin memoria para leer la cabecera del .cia"), e->name);
        return h;
    }
    char err[FS_MSG_MAX];
    size_t got = 0;
    bool done = fs_net_download(lc->asset_url, fs_asset_size_cap(lc->asset_name), cia_head_progress, &s, cia_head_chunk, &s, &got, app->lang, err,
                                sizeof(err));
    uint64_t file_len = fs_cia_head_file_len(lc->has_size, lc->asset_size, s.total, done, s.len);
    if (!done && s.len < CIA_HEAD_FETCH_MAX) {
        fs_log(FS_TR(app->lang, "%s: could not read the .cia header: %s", "%s: no se pudo leer la cabecera del .cia: %s"), e->name, err);
    } else if (file_len == 0) {
        fs_log(FS_TR(app->lang, "%s: the size of the .cia of %s is not known, so its header cannot be checked", "%s: no se sabe el tamaño del .cia de %s, así que su cabecera no se puede comprobar"),
               e->name, lc->tag);
    } else if (!fs_cia_head_from_bytes(s.buf, s.len, file_len, &h)) {
        fs_log(FS_TR(app->lang, "%s: the .cia header of %s does not say its title (not a valid CIA head)", "%s: la cabecera del .cia de %s no dice su título (no es una cabecera de CIA válida)"),
               e->name, lc->tag);
    } else {
        char hex[17];
        fs_cia_title_hex(h.title_id, hex);
        fs_log(FS_TR(app->lang, "%s: the .cia of %s is title %s, version %u", "%s: el .cia de %s es el título %s, versión %u"), e->name, lc->tag, hex,
               (unsigned)h.title_version);
        if (app->state_ok) {
            fs_state_prune_cia_heads(&app->state, &app->cfg);
            if (fs_state_set_cia_head(&app->state, e->repo, lc->asset_name, lc->tag, lc->updated, h.title_id, h.title_version)) {
                app->cia_heads_dirty = true;
            }
        }
    }
    free(s.buf);
    return h;
}

static fetch_result check_app(fs_app *app, int i)
{
    const fs_app_entry_t *e = &app->cfg.apps[i];
    fs_app_rt *rt = &app->apps[i];
    if (rt->blocked) {
        return FETCH_OK; /* never offered: nothing to ask GitHub */
    }
    rt->checked = false;
    rt->failed = true;
    rt->has_3dsx = rt->has_cia = false;
    bool want3 = e->format != FS_APP_FMT_CIA, wantc = e->format != FS_APP_FMT_3DSX;
    fs_github_result g[2];
    fs_release_t l3, lc;
    memset(&l3, 0, sizeof(l3));
    memset(&lc, 0, sizeof(lc));
    fetch_result r = fetch_releases(app, e->name, &e->source, want3 ? e->asset : NULL, wantc ? e->cia_asset : NULL, true, &l3, &lc, g,
                                    rt->error, sizeof(rt->error));
    if (r != FETCH_OK) {
        return r;
    }
    bool has3 = want3 && g[0] == FS_GH_OK, hasc = wantc && g[1] == FS_GH_OK;
    if (e->format == FS_APP_FMT_BOTH && has3 != hasc) {
        /* "both" installs every format the release has: the other one just is not there (or not usable) */
        fs_github_result why = has3 ? g[1] : g[0];
        fs_log(FS_TR(app->lang, "%s: the release has no usable %s (%s); installing the %s only", "%s: la versión no trae un %s utilizable (%s); se instala solo el %s"),
               e->name, has3 ? ".cia" : ".3dsx", fs_source_result_message(why, e->source.kind, app->lang), has3 ? ".3dsx" : ".cia");
    }
    if (!has3 && !hasc) {
        fs_github_result why = FS_GH_NO_ASSET;
        if (want3 && g[0] != FS_GH_NO_ASSET) {
            why = g[0];
        } else if (wantc && g[1] != FS_GH_NO_ASSET) {
            why = g[1];
        }
        if (why == FS_GH_NO_ASSET && e->format == FS_APP_FMT_BOTH) {
            snprintf(rt->error, sizeof(rt->error), "%s", FS_TR(app->lang, "The release has neither a .3dsx nor a .cia.", "La versión no trae ni .3dsx ni .cia."));
        } else {
            snprintf(rt->error, sizeof(rt->error), "%s", fs_source_result_message(why, e->source.kind, app->lang));
        }
        log_check_error(app, e->name, rt->error);
        return FETCH_FAIL;
    }
    rt->has_3dsx = has3;
    rt->has_cia = hasc;
    rt->latest = has3 ? l3 : lc;
    rt->latest_cia = lc;
    refresh_app_file(app, i);
    const char *tag3 = "", *tagc = "";
    fs_part_status p3 = {has3, FS_APP_NOT_INSTALLED}, pc = {hasc, FS_APP_NOT_INSTALLED};
    if (has3) {
        p3.status = fs_app_status_of(e, rt->present, rt->sha256, &app->state, &l3, &tag3);
    }
    if (hasc) {
        const fs_cia_record_t *rec = fs_state_find_cia_by_repo(&app->state, e->repo);
        uint64_t id = fs_cia_status_title(rec, &lc, NULL);
        fs_am_title am = {false, false, 0};
        if (id != 0) {
            am = fs_am_query_title(id);
        }
        fs_cia_head head = {false, 0, 0};
        if (fs_cia_head_wanted(rec, &am)) {
            head = cia_head_of(app, e, &lc);
            uint64_t hid = fs_cia_status_title(rec, &lc, &head);
            if (hid != id && hid != 0) { /* no record: the head's ID is the one to ask AM about */
                id = hid;
                am = fs_am_query_title(id);
            }
        }
        pc.status = fs_cia_status_of(e, rec, &lc, &head, &am, &tagc);
    }
    rt->part3 = p3;
    rt->part_cia = pc;
    rt->status = fs_app_combine_status(p3, pc);
    const char *tag = has3 && p3.status != FS_APP_NOT_INSTALLED ? tag3 : tagc;
    snprintf(rt->installed_tag, sizeof(rt->installed_tag), "%s", tag);
    rt->checked = true;
    rt->failed = false;
    rt->error[0] = '\0';
    fs_log(FS_TR(app->lang, "%s: latest %s, %s%s%s", "%s: última %s, %s%s%s"), e->name, rt->latest.tag, fs_app_status_message(rt->status, app->lang),
           has3 && hasc ? FS_TR(app->lang, " (.3dsx and .cia)", " (.3dsx y .cia)") : "", !has3 ? FS_TR(app->lang, " (.cia)", " (.cia)") : "");
    return FETCH_OK;
}

bool fs_app_install_offered(const fs_app *app, int i)
{
    if (i < 0 || (size_t)i >= app->cfg.napps) {
        return false;
    }
    const fs_app_rt *rt = &app->apps[i];
    return app->cfg.apps[i].enabled && !rt->blocked && rt->checked && !rt->failed &&
           (rt->status == FS_APP_NOT_INSTALLED || rt->status == FS_APP_UPDATE || rt->status == FS_APP_UNKNOWN_VERSION);
}

void fs_app_check(fs_app *app)
{
    if (!app->cfg_ok || !app->net_ready) {
        say(app, true, "%s", app->cfg_ok ? FS_TR(app->lang, "The network is not available. Turn Wi-Fi on and try again.", "La red no está disponible. Activa el Wi-Fi e inténtalo de nuevo.") : app->cfg_error);
        return;
    }
    /* Once a site says "rate limited", its other requests would only fail the same way; the other sites go on. */
    bool limited[4] = {false, false, false, false};
    char limit_msg[4][200] = {"", "", "", ""};
    free_udb(app);
    for (int i = 0; i < 2 && !limited[FS_SRC_GITHUB]; i++) {
        if (app->comps[i].enabled && check_one(app, &app->comps[i]) == FETCH_RATE_LIMITED) {
            limited[FS_SRC_GITHUB] = true;
            snprintf(limit_msg[FS_SRC_GITHUB], sizeof(limit_msg[0]), "%s", app->comps[i].error);
        }
    }
    for (size_t i = 0; i < app->cfg.napps; i++) {
        if (!app->cfg.apps[i].enabled) {
            continue;
        }
        fs_source_kind kind = app->cfg.apps[i].source.kind;
        fs_app_rt *rt = &app->apps[i];
        if (limited[kind]) {
            rt->checked = false;
            rt->failed = true;
            snprintf(rt->error, sizeof(rt->error), "%s", limit_msg[kind]);
        } else if (check_app(app, (int)i) == FETCH_RATE_LIMITED) {
            limited[kind] = true;
            snprintf(limit_msg[kind], sizeof(limit_msg[0]), "%s", rt->error);
        }
    }
    free_udb(app);
    if (app->cia_heads_dirty && !app->cfg.dry_run) {
        /* the .cia headers read in this check, so the next one does not fetch them again (a dry run keeps them in memory) */
        char serr[FS_MSG_MAX];
        if (!save_state(app, serr, sizeof(serr))) {
            fs_log(FS_TR(app->lang, "The .cia headers read were not saved to state.json: %s", "Las cabeceras de .cia leídas no se guardaron en state.json: %s"), serr);
        }
        app->cia_heads_dirty = false;
    }
    app->self.attempted = false;
    app->self.checked = false;
    if (!limited[FS_SRC_GITHUB]) {
        fs_app_self_check(app); /* FirmSync's own release: the same press, one more request */
    }
    bool answered = false;
    int updates = 0, errors = 0;
    for (int i = 0; i < 2; i++) {
        answered = answered || app->comps[i].checked;
        updates += app->comps[i].enabled && app->comps[i].status == FS_CS_UPDATE;
        errors += app->comps[i].enabled && app->comps[i].status == FS_CS_ERROR;
    }
    for (size_t i = 0; i < app->cfg.napps; i++) {
        const fs_app_rt *rt = &app->apps[i];
        if (!app->cfg.apps[i].enabled) {
            continue;
        }
        answered = answered || rt->checked;
        updates += rt->checked && (rt->status == FS_APP_UPDATE || rt->status == FS_APP_UNKNOWN_VERSION);
        errors += rt->failed && !rt->blocked;
    }
    if (app->self.checked) {
        answered = true;
        updates += fs_app_self_available(app);
    }
    char self_line[300];
    const fs_self_line_kind self_kind = fs_self_status_line(app->self.attempted, app->self.checked, app->self.error, app->self.enabled, app->self.off, &app->self.check,
                                                            app->lang, self_line, sizeof(self_line));
    const bool self_failed = app->self.attempted && !app->self.checked; /* a failed check is an error like any other */
    errors += self_failed;
    if (answered) {
        app->last_check = time(NULL);
    }
    if (errors > 0) {
        if (self_failed && errors == 1) { /* only FirmSync's own check failed: name it */
            say(app, true, "%s", self_line);
        } else {
            say(app, true, "%s", FS_TR(app->lang, "Could not check everything: see the log.", "No se pudo comprobar todo: mira el registro."));
        }
    } else if (updates > 0) {
        if (updates == 1) {
            say(app, false, "%s", FS_TR(app->lang, "1 update available.", "Hay 1 actualización disponible."));
        } else {
            say(app, false, FS_TR(app->lang, "%d updates available.", "Hay %d actualizaciones disponibles."), updates);
        }
    } else if (self_kind != FS_SELF_LINE_NONE) {
        say(app, self_kind == FS_SELF_LINE_ERROR, "%s", self_line);
    } else {
        say(app, false, "%s", FS_TR(app->lang, "Everything is up to date.", "Todo está al día."));
    }
}

/* Tags go into a directory name: keep [A-Za-z0-9._-]. */
static void dir_safe(const char *in, char *out, size_t n)
{
    size_t j = 0;
    for (size_t i = 0; in[i] != '\0' && j + 1 < n; i++) {
        char ch = in[i];
        bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '.' ||
                  ch == '-' || ch == '_';
        out[j++] = ok ? ch : '_';
    }
    out[j] = '\0';
}

static bool fail(fs_app *app, fs_comp *c, const char *what)
{
    c->status = FS_CS_ERROR;
    snprintf(c->error, sizeof(c->error), "%s", what);
    say(app, true, "%s: %s", c->name, what);
    return false;
}

bool fs_app_download(fs_app *app, int i, fs_net_progress progress, void *ctx)
{
    fs_comp *c = &app->comps[i];
    char err[FS_MSG_MAX] = "";
    if (!c->checked) {
        return fail(app, c, FS_TR(app->lang, "check for updates first.", "comprueba antes las actualizaciones."));
    }
    if (!c->latest.version_known) {
        fs_log(FS_TR(app->lang, "%s: version %s is not understood; downloaded at the user's request", "%s: la versión %s no se entiende; se descarga a petición del usuario"), c->name,
               c->latest.tag);
    }

    /* 0. A marker from an earlier unpack says nothing about this one: drop it first (no marker = "download again"). */
    char marker_path[FS_PATH_MAX] = "";
    const char *mcomp = c->kind == FS_COMPONENT_LUMA ? "luma" : "gm9";
    {
        char mname[FS_PATH_MAX];
        if (!fs_marker_file_name(mcomp, c->latest.tag, mname, sizeof(mname)) ||
            snprintf(marker_path, sizeof(marker_path), FS_TMP_DIR "/%s", mname) >= (int)sizeof(marker_path)) {
            return fail(app, c, FS_TR(app->lang, "the release tag cannot be used in a file name. Press A to check again.", "la etiqueta de la versión no sirve para un nombre de archivo. Pulsa A para comprobar de nuevo."));
        }
        if (fs_file_exists(marker_path) && !fs_remove_tmp_file(marker_path)) {
            return fail(app, c, FS_TR(app->lang, "could not delete the old ready marker in sdmc:/3ds/firmsync/tmp/. Is the SD card locked?", "no se pudo borrar la marca de listo anterior de sdmc:/3ds/firmsync/tmp/. ¿La SD está bloqueada?"));
        }
    }

    /* 1. Download and check size and GitHub's digest. */
    fs_net_response resp;
#ifdef FIRMSYNC_FAKE_LUMA_RELEASE
    if (c->kind == FS_COMPONENT_LUMA || fake_gm9_on()) {
        if (!fake_get(c->kind == FS_COMPONENT_LUMA ? FAKE_LUMA_DIR : FAKE_GM9_DIR, c->latest.asset_name, FS_ASSET_MAX_SIZE, &resp)) {
            return fail(app, c, "fake release archive missing");
        }
    } else
#endif
    if (!fs_net_get(c->latest.asset_url, NULL, false, FS_ASSET_MAX_SIZE, progress, ctx, &resp, app->lang, err, sizeof(err))) {
        return fail(app, c, err);
    }
    if (resp.status != 200) {
        snprintf(err, sizeof(err), FS_TR(app->lang, "the download answered HTTP %ld.", "la descarga respondió HTTP %ld."), resp.status);
        fs_net_free(&resp);
        return fail(app, c, err);
    }
    if (resp.len != c->latest.asset_size) {
        fs_net_free(&resp);
        return fail(app, c, FS_TR(app->lang, "the downloaded size does not match GitHub's.", "el tamaño descargado no coincide con el de GitHub."));
    }
    uint8_t digest[FS_SHA256_SIZE];
    fs_sha256(resp.body, resp.len, digest);
    if (c->latest.has_digest && memcmp(digest, c->latest.asset_sha256, FS_SHA256_SIZE) != 0) {
        fs_net_free(&resp);
        return fail(app, c, FS_TR(app->lang, "the downloaded SHA-256 does not match GitHub's.", "el SHA-256 descargado no coincide con el de GitHub."));
    }

    /* 2. Keep the archive in tmp/. */
    char tag[FS_TAG_MAX], path[FS_PATH_MAX];
    dir_safe(c->latest.tag, tag, sizeof(tag));
    if (!c->latest.has_digest) { /* older releases: only TLS and the size vouch for the archive */
        fs_log(FS_TR(app->lang, "%s %s: GitHub gives no SHA-256 for %s; checked by size and TLS only", "%s %s: GitHub no da SHA-256 de %s; solo se comprueba el tamaño y TLS"), c->name, c->latest.tag,
               c->latest.asset_name);
    }
    snprintf(path, sizeof(path), FS_TMP_DIR "/%s", c->latest.asset_name);
    fs_write_req zreq = {path, resp.body, resp.len, FS_KIND_FILE, c->latest.has_digest ? c->latest.asset_sha256 : NULL,
                         false, app->lang};
    if (!fs_safe_write(&zreq, err, sizeof(err))) {
        fs_net_free(&resp);
        return fail(app, c, err);
    }

    /* 3. Look inside before unpacking anything. */
    fs_zip_listing list;
    if (!fs_zip_list(resp.body, resp.len, &list, app->lang, err, sizeof(err))) {
        fs_net_free(&resp);
        return fail(app, c, err);
    }
    fs_plan_options opt = {app->cfg.luma.update_boot3dsx, app->cfg.luma.update_cacert, app->cfg.gm9.update_gm9_folder};
    fs_release_plan *plan = malloc(sizeof(*plan)); /* 33 KB: kept off the stack */
    char detail[FS_PATH_MAX] = "";
    fs_plan_result pr = plan ? fs_release_plan_build(c->kind, list.entries, list.n, &opt, plan, detail, sizeof(detail))
                             : FS_PLAN_TOO_MANY;
    if (pr != FS_PLAN_OK) {
        snprintf(err, sizeof(err), "%s (%s)", plan ? fs_plan_result_message(pr, app->lang) : FS_TR(app->lang, "Out of memory.", "Sin memoria."), detail);
        free(plan);
        fs_zip_free_listing(&list);
        fs_net_free(&resp);
        return fail(app, c, err);
    }

    /* 4. Unpack and validate every kept file into tmp/<component>-<tag>/. */
    int dn = snprintf(c->tmp_dir, sizeof(c->tmp_dir), FS_TMP_DIR "/%s-%s", c->kind == FS_COMPONENT_LUMA ? "luma" : "gm9",
                      tag);
    uint8_t *firm = NULL, *sha = NULL;
    size_t firm_len = 0, sha_len = 0;
    bool ok = true;
    fs_ready_marker *marker = malloc(sizeof(*marker)); /* 37 KB: kept off the 3DS stack */
    bool marker_ok = marker != NULL && fs_marker_init(marker, mcomp, c->latest.tag);
    c->files = 0;
    for (size_t k = 0; ok && k < plan->n; k++) {
        const fs_plan_item *it = &plan->items[k];
        uint32_t size = list.entries[it->index].size;
        uint8_t *data = NULL;
        if (!fs_zip_extract(resp.body, resp.len, it->index, size, &data, app->lang, err, sizeof(err))) {
            ok = false;
            break;
        }
        int pn = snprintf(path, sizeof(path), "%s/%s", c->tmp_dir, it->path);
        if (dn < 0 || (size_t)dn >= sizeof(c->tmp_dir) || pn < 0 || (size_t)pn >= sizeof(path)) {
            /* A cut path would name a different file: refuse instead. */
            snprintf(err, sizeof(err), FS_TR(app->lang, "Path too long inside the archive: %.120s", "Ruta demasiado larga dentro del archivo: %.120s"),
                     it->path);
            free(data);
            ok = false;
            break;
        }
        fs_write_req req = {path, data, size, it->kind, NULL, false, app->lang};
        ok = fs_safe_write(&req, err, sizeof(err));
        if (ok) {
            c->files++;
            uint8_t h[FS_SHA256_SIZE];
            fs_sha256(data, size, h);
            if (!marker_ok || !fs_marker_add(marker, it->path, h)) {
                snprintf(err, sizeof(err), "%s", FS_TR(app->lang, "could not record a file in the ready marker (out of memory). Close other apps and try again.", "no se pudo anotar un archivo en la marca de listo (sin memoria). Cierra otras apps e inténtalo de nuevo."));
                ok = false;
            }
        }
        if (it->kind == FS_KIND_FIRM && c->kind == FS_COMPONENT_GM9 && firm == NULL) {
            firm = data;
            firm_len = size;
        } else if (it->kind == FS_KIND_SHA && sha == NULL) {
            sha = data;
            sha_len = size;
        } else {
            free(data);
        }
    }
    if (ok && c->kind == FS_COMPONENT_GM9 && !fs_check_gm9_sha(firm, firm_len, sha, sha_len)) {
        snprintf(err, sizeof(err), "%s",
                 FS_TR(app->lang, "GodMode9.firm does not match its GodMode9.firm.sha.", "GodMode9.firm no coincide con su GodMode9.firm.sha."));
        ok = false;
    }
    free(firm);
    free(sha);
    free(plan);
    fs_zip_free_listing(&list);
    fs_net_free(&resp);
    if (!ok) {
        free(marker);
        return fail(app, c, err);
    }
    /* 5. LAST: the marker. Without it an install refuses ("download again"), so a half unpack is never installed. */
    {
        char *json = marker_ok ? fs_marker_serialize(marker) : NULL;
        free(marker);
        if (json == NULL) {
            return fail(app, c, FS_TR(app->lang, "out of memory writing the ready marker.", "sin memoria al escribir la marca de listo."));
        }
        fs_write_req mreq = {marker_path, (const uint8_t *)json, strlen(json), FS_KIND_FILE, NULL, false, app->lang};
        bool wrote = fs_safe_write(&mreq, err, sizeof(err));
        free(json);
        if (!wrote) {
            return fail(app, c, err);
        }
    }
#ifdef FIRMSYNC_FAKE_LUMA_RELEASE
    /* Emulator test: when fake-luma/tamper-after-download exists, one byte of the unpacked boot.3dsx changes AFTER the marker
     * was written, to show that the install notices (through fs_safe_write, like every write). */
    if (c->kind == FS_COMPONENT_LUMA && fs_file_exists(FAKE_LUMA_DIR "/tamper-after-download")) {
        char tp[FS_PATH_MAX];
        uint8_t *td = NULL;
        size_t tl = 0;
        snprintf(tp, sizeof(tp), "%s/boot.3dsx", c->tmp_dir);
        if (fs_read_file(tp, FS_ARCHIVE_MAX_FILE, &td, &tl) && tl > 0) {
            td[tl - 1] ^= 0xFF;
            fs_write_req treq = {tp, td, tl, FS_KIND_FILE, NULL, false, app->lang};
            char terr[160];
            fs_safe_write(&treq, terr, sizeof(terr));
            fs_log("TEST BUILD: tampered with %s after the unpack", tp);
        }
        free(td);
    }
#endif
    c->status = FS_CS_DOWNLOADED;
    say(app, false, FS_TR(app->lang, "%s %s: %d files downloaded and verified.", "%s %s: %d archivos descargados y verificados."), c->name,
        c->latest.tag, c->files); /* the screen's one line stays short; the full path goes to the log */
    fs_log(FS_TR(app->lang, "%s: files kept in %s", "%s: archivos guardados en %s"), c->name, c->tmp_dir);
    return true;
}

static bool app_fail_k(fs_app *app, const fs_app_entry_t *e, fs_fail_kind kind, const char *what)
{
    app->fail_kind = kind;
    say(app, true, "%s: %s", e->name, what);
    return false;
}

static bool app_fail(fs_app *app, const fs_app_entry_t *e, const char *what)
{
    return app_fail_k(app, e, FS_FAIL_APP, what);
}

/* state.json as it is in memory, through the safe-write function; never over one that could not be read. */
static bool save_state(fs_app *app, char *err, size_t errlen)
{
    err[0] = '\0';
    if (!app->state_ok) {
        snprintf(err, errlen, "%s", FS_TR(app->lang, "state.json is unreadable and was left alone.", "state.json no se puede leer y no se tocó."));
        return false;
    }
    char *json = fs_state_serialize(&app->state);
    if (json == NULL) {
        snprintf(err, errlen, "%s", FS_TR(app->lang, "could not build state.json (out of memory). Close other apps and try again.", "no se pudo crear state.json (sin memoria). Cierra otras apps e inténtalo de nuevo."));
        return false;
    }
    fs_write_req sreq = {FS_STATE_PATH, (const uint8_t *)json, strlen(json), FS_KIND_FILE, NULL, false, app->lang};
    bool saved = fs_safe_write(&sreq, err, errlen);
    free(json);
    return saved;
}

/* ===== Luma3DS on the SD (milestone 5) ================================================================== */

void fs_app_luma_job_free(fs_luma_job *job)
{
    for (int i = 0; i < FS_LUMA_NFILES; i++) {
        free(job->data[i]);
        job->data[i] = NULL;
    }
    memset(job, 0, sizeof(*job));
}

static bool luma_fail(fs_app *app, const char *what)
{
    say(app, true, "Luma3DS: %s", what);
    return false;
}

bool fs_app_luma_prepare(fs_app *app, bool force_not_luma, fs_luma_job *job)
{
    memset(job, 0, sizeof(*job));
    fs_comp *c = &app->comps[0];
    if (!c->checked || c->latest.tag[0] == '\0') {
        return luma_fail(app, FS_TR(app->lang, "check for updates first.", "comprueba antes las actualizaciones."));
    }
    job->force_not_luma = force_not_luma;
    char dir[FS_PATH_MAX], tag[FS_TAG_MAX], mname[FS_PATH_MAX], mpath[FS_PATH_MAX];
    dir_safe(c->latest.tag, tag, sizeof(tag));
    if (snprintf(dir, sizeof(dir), FS_TMP_DIR "/luma-%s", tag) >= (int)sizeof(dir) ||
        !fs_marker_file_name("luma", c->latest.tag, mname, sizeof(mname)) ||
        snprintf(mpath, sizeof(mpath), FS_TMP_DIR "/%s", mname) >= (int)sizeof(mpath)) {
        return luma_fail(app, FS_TR(app->lang, "the release tag cannot be used in a file name. Press A to check again.", "la etiqueta de la versión no sirve para un nombre de archivo. Pulsa A para comprobar de nuevo."));
    }

    fs_luma_input in;
    memset(&in, 0, sizeof(in));
    in.tag = c->latest.tag;
    in.force_not_luma = force_not_luma;

    /* The marker: absent or unreadable means "the unpack never finished". */
    uint8_t *mtext = NULL;
    size_t mlen = 0;
    if (fs_read_file(mpath, 4096, &mtext, &mlen)) {
        char *z = malloc(mlen + 1);
        if (z == NULL) {
            free(mtext);
            return luma_fail(app, FS_TR(app->lang, "out of memory.", "sin memoria."));
        }
        memcpy(z, mtext, mlen);
        z[mlen] = '\0';
        char err[FS_MSG_MAX] = "";
        if (fs_marker_parse(z, app->lang, &job->marker, err, sizeof(err))) {
            in.marker = &job->marker;
        } else {
            fs_log("Luma3DS: %s", err);
        }
        free(z);
        free(mtext);
    }

    /* The files of tmp/ (capped reads) and what the SD has at each destination. */
    fs_luma_input_from_config(&in, &app->cfg); /* wanted and dest of every file, from config.ini */
    const size_t cap[FS_LUMA_NFILES] = {
        [FS_LUMA_FILE_3DSX] = FS_ARCHIVE_MAX_FILE, [FS_LUMA_FILE_CACERT] = 1024 * 1024, [FS_LUMA_FILE_FIRM] = FS_FIRM_MAX_SIZE};
    for (int f = 0; f < FS_LUMA_NFILES; f++) {
        fs_luma_file_in *fi = &in.files[f];
        if (!fi->wanted) {
            continue;
        }
        char src[FS_PATH_MAX];
        if (snprintf(src, sizeof(src), "%s/%s", dir, fs_luma_file_rel((fs_luma_file)f)) < (int)sizeof(src) &&
            fs_file_exists(src)) {
            fs_io_fail why;
            if (!fs_read_file_ex(src, cap[f], &job->data[f], &job->len[f], &why)) {
                char wbuf[48];
                fs_log(FS_TR(app->lang, "Luma3DS: could not read %s (%s)", "Luma3DS: no se pudo leer %s (%s)"), src, why_text(app, &why, wbuf, sizeof(wbuf)));
                job->data[f] = NULL; /* too big or unreadable: the plan says "missing" */
            }
        }
        fi->data = job->data[f];
        fi->len = job->len[f];
        if (fs_path_check_sd(fi->dest) == FS_PATH_OK && fs_file_exists(fi->dest)) {
            fi->sd_exists = fs_file_sha256(fi->dest, fi->sd_sha256); /* hashed in chunks, whatever its size */
        }
    }
    fs_luma_file_in *firm = &in.files[FS_LUMA_FILE_FIRM];
    if (firm->sd_exists) {
        job->have_sd = fs_file_version(firm->dest, "Luma3DS v", &job->sd);
        in.sd_firm_is_luma = job->have_sd;
        in.sd_firm_version = job->sd;
    }
    in.have_running = app->luma_running;
    in.running = app->running;
    fs_luma_plan_build(&in, &job->plan);
    fs_log("Luma3DS %s: plan verdict %d, %u of %u files to write", c->latest.tag, (int)job->plan.verdict,
           (unsigned)fs_luma_plan_writes(&job->plan), (unsigned)job->plan.n);
    return true;
}

bool fs_app_luma_install(fs_app *app, fs_luma_job *job)
{
    const fs_luma_plan *p = &job->plan;
    fs_comp *c = &app->comps[0];
    if (p->verdict != FS_LUMA_OK) {
        return luma_fail(app, fs_luma_verdict_message(p->verdict, app->lang));
    }
    unsigned total = (unsigned)fs_luma_plan_writes(p), done = 0;
    char err[FS_MSG_MAX] = "";
    size_t failed_at = 0; /* index of the step that stopped the install */
    for (size_t i = 0; i < p->n; i++) {
        const fs_luma_step *s = &p->steps[i];
        failed_at = i;
        if (!s->write) {
            fs_log(FS_TR(app->lang, "Luma3DS: %s is already the new file: skipped", "Luma3DS: %s ya es el archivo nuevo: se omite"), s->dest);
            continue;
        }
        /* The destination must still be what the plan saw (the SD could have changed during the confirmation). */
        uint8_t now[FS_SHA256_SIZE];
        bool exists = fs_file_exists(s->dest);
        bool have_now = exists && fs_file_sha256(s->dest, now);
        bool same = fs_luma_dest_unchanged(s, exists, have_now ? now : NULL);
        if (!same) {
            snprintf(err, sizeof(err), FS_TR(app->lang, "%s changed since the plan was made.", "%s cambió desde que se hizo el plan."), s->dest);
            goto stopped;
        }
        fs_write_req req = {s->dest, job->data[s->file], job->len[s->file], s->kind, s->new_sha256, app->cfg.dry_run, app->lang};
        char werr[FS_MSG_MAX] = "";
        if (!fs_safe_write(&req, werr, sizeof(werr))) {
            fs_msg_write_failed(s->dest, werr, err, sizeof(err)); /* the STOPPED text names its path: shown as it is */
            goto stopped;
        }
        done++;
        fs_log(FS_TR(app->lang, "Luma3DS: %u of %u written: %s", "Luma3DS: %u de %u escritos: %s"), done, total, s->dest);
    }
    char ver[24];
    fs_version_format(&p->new_version, ver, sizeof(ver));
    if (app->cfg.dry_run) {
        say(app, false, total == 1 ? FS_TR(app->lang, "Dry run: Luma3DS %s would install 1 file; nothing was written.", "Simulacro: Luma3DS %s instalaría 1 archivo; no se escribió nada.")
                                   : FS_TR(app->lang, "Dry run: Luma3DS %s would install %u files; nothing was written.", "Simulacro: Luma3DS %s instalaría %u archivos; no se escribió nada."),
            ver, total);
        return true;
    }
    /* state.json: the tag and every file's hash (the skipped, identical ones too). */
    char serr[160] = "";
    bool recorded = fs_luma_record_state(&app->state, c->latest.tag, p, p->n) && save_state(app, serr, sizeof(serr));
    if (!recorded) {
        fs_log(FS_TR(app->lang, "WARNING: state.json was not updated: %s", "AVISO: state.json no se actualizó: %s"), serr[0] ? serr : "?");
    }
    read_sd_versions(app);
    c->status = FS_CS_UP_TO_DATE;
    say(app, false, FS_TR(app->lang, "Luma3DS %s installed on the SD. Reboot: Luma copies itself to CTRNAND.", "Luma3DS %s instalada en la SD. Reinicia: Luma se copia a CTRNAND."), ver);
    return true;

stopped:
    /* What is on the SD now (the steps before the failed one, skipped identical ones included) goes to state.json and the log,
     * so the next run and the user can see the half-done state. */
    if (!app->cfg.dry_run && failed_at > 0) {
        char serr[160] = "";
        bool rec = fs_luma_record_state(&app->state, c->latest.tag, p, failed_at) && save_state(app, serr, sizeof(serr));
        fs_log(FS_TR(app->lang, "Luma3DS: partial state, %u of %u files written (%s)", "Luma3DS: estado parcial, %u de %u archivos escritos (%s)"), done, total,
               rec ? FS_TR(app->lang, "recorded in state.json", "anotado en state.json") : FS_TR(app->lang, "state.json not updated", "state.json sin actualizar"));
    }
    read_sd_versions(app);
    say(app, true, FS_TR(app->lang, "Luma3DS: %u of %u files written; stopped at %s", "Luma3DS: %u de %u archivos escritos; se paró en %s"), done, total, err);
    return false;
}

/* ===== GodMode9 on the SD (milestone 7) ================================================================= */

void fs_app_gm9_job_free(fs_gm9_job *job)
{
    free(job->folder);
    free(job->firm);
    free(job->sha);
    memset(job, 0, sizeof(*job));
}

static bool gm9_fail(fs_app *app, const char *what)
{
    say(app, true, "GodMode9: %s", what);
    return false;
}

/* What the SD has at `path` (a path that fails the SD rules is never touched: the plan refuses it). */
static bool sd_file_hash(const char *path, uint8_t out[FS_SHA256_SIZE])
{
    return fs_path_check_sd(path) == FS_PATH_OK && fs_file_exists(path) && fs_file_sha256(path, out);
}

/* What the safe write would rotate or remove around `target`: <target>.tmp, .bak.old and .bak (with its hash). A hash that cannot
 * be read is a .bak that is not FirmSync's (all zero bytes never match a record). */
static void sd_aux_facts(const char *target, fs_gm9_aux_in *a)
{
    char path[FS_PATH_MAX + 16];
    memset(a, 0, sizeof(*a));
    if (snprintf(path, sizeof(path), "%s.tmp", target) < (int)sizeof(path)) {
        a->tmp = fs_file_exists(path);
    }
    if (snprintf(path, sizeof(path), "%s.bak.old", target) < (int)sizeof(path)) {
        a->bak_old = fs_file_exists(path);
    }
    if (snprintf(path, sizeof(path), "%s.bak", target) < (int)sizeof(path)) {
        a->bak = fs_file_exists(path);
        if (a->bak && !fs_file_sha256(path, a->bak_sha256)) {
            memset(a->bak_sha256, 0, sizeof(a->bak_sha256));
        }
    }
}

bool fs_app_gm9_prepare(fs_app *app, bool force_not_gm9, fs_gm9_job *job)
{
    memset(job, 0, sizeof(*job));
    fs_comp *c = &app->comps[1];
    if (!c->checked || c->latest.tag[0] == '\0') {
        return gm9_fail(app, FS_TR(app->lang, "check for updates first.", "comprueba antes las actualizaciones."));
    }
    job->force_not_gm9 = force_not_gm9;
    char dir[FS_PATH_MAX], tag[FS_TAG_MAX], mname[FS_PATH_MAX], mpath[FS_PATH_MAX];
    dir_safe(c->latest.tag, tag, sizeof(tag));
    if (snprintf(dir, sizeof(dir), FS_TMP_DIR "/gm9-%s", tag) >= (int)sizeof(dir) ||
        !fs_marker_file_name("gm9", c->latest.tag, mname, sizeof(mname)) ||
        snprintf(mpath, sizeof(mpath), FS_TMP_DIR "/%s", mname) >= (int)sizeof(mpath)) {
        return gm9_fail(app, FS_TR(app->lang, "the release tag cannot be used in a file name. Press A to check again.", "la etiqueta de la versión no sirve para un nombre de archivo. Pulsa A para comprobar de nuevo."));
    }

    fs_gm9_input in;
    memset(&in, 0, sizeof(in));
    in.tag = c->latest.tag;
    in.force_not_gm9 = force_not_gm9;
    fs_gm9_input_from_config(&in, &app->cfg); /* payload_dest, folder_wanted and folder_dest, from config.ini */
    in.prev = app->state_ok ? &app->state : NULL; /* an unreadable state.json is "no previous state": conflicts, never overwrites */

    /* The marker: absent or unreadable means "the unpack never finished". */
    uint8_t *mtext = NULL;
    size_t mlen = 0;
    if (fs_read_file(mpath, 64 * 1024, &mtext, &mlen)) {
        char *z = malloc(mlen + 1);
        if (z == NULL) {
            free(mtext);
            return gm9_fail(app, FS_TR(app->lang, "out of memory.", "sin memoria."));
        }
        memcpy(z, mtext, mlen);
        z[mlen] = '\0';
        char err[FS_MSG_MAX] = "";
        if (fs_marker_parse(z, app->lang, &job->marker, err, sizeof(err))) {
            in.marker = &job->marker;
        } else {
            fs_log("GodMode9: %s", err);
        }
        free(z);
        free(mtext);
    }

    /* The payload and its .sha (capped reads). */
    char src[FS_PATH_MAX];
    fs_io_fail why;
    char wbuf[48];
    if (snprintf(src, sizeof(src), "%s/GodMode9.firm", dir) < (int)sizeof(src) && fs_file_exists(src) &&
        !fs_read_file_ex(src, FS_FIRM_MAX_SIZE, &job->firm, &job->firm_len, &why)) {
        fs_log(FS_TR(app->lang, "GodMode9: could not read %s (%s)", "GodMode9: no se pudo leer %s (%s)"), src, why_text(app, &why, wbuf, sizeof(wbuf)));
        job->firm = NULL; /* too big or unreadable: the plan says "missing" */
    }
    if (snprintf(src, sizeof(src), "%s/GodMode9.firm.sha", dir) < (int)sizeof(src) && fs_file_exists(src) &&
        !fs_read_file_ex(src, 4096, &job->sha, &job->sha_len, &why)) {
        fs_log(FS_TR(app->lang, "GodMode9: could not read %s (%s)", "GodMode9: no se pudo leer %s (%s)"), src, why_text(app, &why, wbuf, sizeof(wbuf)));
        job->sha = NULL;
    }
    in.firm = job->firm;
    in.firm_len = job->firm_len;
    in.sha_file = job->sha;
    in.sha_len = job->sha_len;
    in.payload_sd_exists = sd_file_hash(in.payload_dest, in.payload_sd_sha256);
    if (in.payload_sd_exists) {
        /* GodMode9 only if the whole file is a valid FIRM and says "GodMode9 v": a text match alone is not enough to be replaced
         * without the question. A file too big to read is not GodMode9. */
        uint8_t *sd_bytes = NULL;
        size_t sd_len = 0;
        job->have_sd = fs_read_file(in.payload_dest, FS_FIRM_MAX_SIZE, &sd_bytes, &sd_len) && fs_gm9_recognize(sd_bytes, sd_len, &job->sd);
        free(sd_bytes);
        in.sd_is_gm9 = job->have_sd;
        in.sd_version = job->sd;
    }

    /* The gm9/ files named by the marker: hashes of the tmp/ copies and what the SD has (and its .new, if an earlier
     * conflict left one). The bytes are read again, one file at a time, when the file is written. */
    if (in.folder_wanted && in.marker != NULL) {
        size_t count = 0;
        for (size_t i = 0; i < job->marker.nfiles; i++) {
            count += strncmp(job->marker.files[i].path, "gm9/", 4) == 0;
        }
        if (count > 0) {
            job->folder = calloc(count, sizeof(*job->folder));
            if (job->folder == NULL) {
                fs_app_gm9_job_free(job);
                return gm9_fail(app, FS_TR(app->lang, "out of memory.", "sin memoria."));
            }
        }
        for (size_t i = 0; i < job->marker.nfiles && job->nfolder < count; i++) {
            const char *name = job->marker.files[i].path;
            if (strncmp(name, "gm9/", 4) != 0) {
                continue;
            }
            fs_gm9_file_in *f = &job->folder[job->nfolder++];
            snprintf(f->rel, sizeof(f->rel), "%s", name + 4);
            uint8_t *data = NULL;
            size_t len = 0;
            if (snprintf(src, sizeof(src), "%s/%s", dir, name) < (int)sizeof(src) && fs_file_exists(src) &&
                fs_read_file(src, FS_ARCHIVE_MAX_FILE, &data, &len)) {
                f->present = true;
                f->len = len;
                fs_sha256(data, len, f->tmp_sha256);
            }
            free(data);
            char dest[FS_PATH_MAX + 16];
            if (snprintf(dest, sizeof(dest), "%s/%s", in.folder_dest, f->rel) < (int)FS_PATH_MAX - 12) { /* room for ".new.bak.old" */
                f->sd_exists = sd_file_hash(dest, f->sd_sha256);
                sd_aux_facts(dest, &f->aux_dest);
                strcat(dest, ".new");
                f->new_exists = sd_file_hash(dest, f->new_sha256);
                sd_aux_facts(dest, &f->aux_new);
            }
        }
        in.folder = job->folder;
        in.nfolder = job->nfolder;
    }
    fs_gm9_plan_build(&in, &job->plan);
    fs_log("GodMode9 %s: plan verdict %d, %u of %u files to write (gm9/: %u copy, %u overwrite, %u conflict, %u blocked, %u same)", c->latest.tag,
           (int)job->plan.verdict, (unsigned)fs_gm9_plan_writes(&job->plan), (unsigned)job->plan.n, job->plan.n_copy,
           job->plan.n_overwrite, job->plan.n_conflict, job->plan.n_blocked, job->plan.n_skip);
    return true;
}

/* The log line of every conflict among the first `upto` steps (a .new written, or a file left unwritten because of a .bak/.tmp/.new
 * that is not FirmSync's), by release path: the screen only counts and names a few. */
static void log_gm9_conflicts(const fs_app *app, const fs_gm9_plan *p, size_t upto)
{
    char text[700];
    for (size_t i = 0; i < upto && i < p->n; i++) {
        fs_gm9_conflict_text(&p->steps[i], app->lang, text, sizeof(text));
        if (text[0] != '\0') {
            fs_log(FS_TR(app->lang, "GodMode9: CONFLICT: %s", "GodMode9: CONFLICTO: %s"), text);
        }
    }
}

/* state.json after an install (or a stop): what fs_gm9_record_outcome says is due. */
static void record_gm9_outcome(fs_app *app, const fs_gm9_plan *p, size_t handled, bool partial, unsigned done, unsigned total)
{
    bool wanted = false;
    char serr[160] = "";
    bool recorded = fs_gm9_record_outcome(&app->state, app->comps[1].latest.tag, p, app->cfg.dry_run, handled, &wanted) && save_state(app, serr, sizeof(serr));
    if (partial && wanted) {
        fs_log(FS_TR(app->lang, "GodMode9: partial state, %u of %u files written (%s)", "GodMode9: estado parcial, %u de %u archivos escritos (%s)"), done, total,
               recorded ? FS_TR(app->lang, "recorded in state.json", "anotado en state.json") : FS_TR(app->lang, "state.json not updated", "state.json sin actualizar"));
    } else if (wanted && !recorded) {
        fs_log(FS_TR(app->lang, "WARNING: state.json was not updated: %s", "AVISO: state.json no se actualizó: %s"), serr[0] ? serr : "?");
    }
}

bool fs_app_gm9_install(fs_app *app, fs_gm9_job *job)
{
    const fs_gm9_plan *p = &job->plan;
    fs_comp *c = &app->comps[1];
    if (p->verdict == FS_GM9_V_NOTHING) {
        /* All identical: record the tag and the release's hashes (not under a dry run), so it is not offered again and the next
         * update can overwrite the files the user did not touch. */
        record_gm9_outcome(app, p, p->n, false, 0, 0);
        read_sd_versions(app);
        c->status = FS_CS_UP_TO_DATE;
        say(app, false, "%s", fs_gm9_verdict_message(p->verdict, app->lang));
        return true;
    }
    if (p->verdict != FS_GM9_V_OK) {
        return gm9_fail(app, fs_gm9_verdict_message(p->verdict, app->lang));
    }
    char dir[FS_PATH_MAX], tag[FS_TAG_MAX];
    dir_safe(c->latest.tag, tag, sizeof(tag));
    snprintf(dir, sizeof(dir), FS_TMP_DIR "/gm9-%s", tag);
    unsigned total = (unsigned)fs_gm9_plan_writes(p), done = 0;
    char err[FS_MSG_MAX] = "", msg[FS_MSG_MAX];
    size_t failed_at = 0; /* index of the step that stopped the install */
    for (size_t i = 0; i < p->n; i++) {
        const fs_gm9_step *s = &p->steps[i];
        failed_at = i;
        if (!s->write) {
            if (s->block == FS_GM9_BLOCK_NONE) {
                fs_log(FS_TR(app->lang, "GodMode9: %s is already the new file: skipped", "GodMode9: %s ya es el archivo nuevo: se omite"), s->dest);
            }
            continue;
        }
        /* The target must still be what the plan saw, and nothing of the user's may have appeared around it (the SD could have
         * changed during the confirmation). */
        fs_gm9_facts now;
        memset(&now, 0, sizeof(now));
        now.exists = fs_file_exists(s->dest);
        now.have_sha = now.exists && fs_file_sha256(s->dest, now.sha256);
        if (!s->is_payload) {
            sd_aux_facts(s->dest, &now.aux);
        }
        fs_gm9_block why = FS_GM9_BLOCK_NONE;
        fs_gm9_target_result tr = fs_gm9_check_target(s, &now, app->state_ok ? &app->state : NULL, &why);
        if (tr == FS_GM9_T_CHANGED) {
            snprintf(err, sizeof(err), FS_TR(app->lang, "%s changed since the plan was made.", "%s cambió desde que se hizo el plan."), s->dest);
            goto stopped;
        }
        if (tr == FS_GM9_T_BLOCKED) {
            fs_gm9_step late = *s;
            late.block = why;
            fs_gm9_conflict_text(&late, app->lang, err, sizeof(err));
            goto stopped;
        }
        /* The bytes: the payload is in memory; a gm9/ file is read from tmp/ now and must have the planned hash. */
        const uint8_t *bytes = job->firm;
        size_t blen = job->firm_len;
        uint8_t *own = NULL;
        if (!s->is_payload) {
            char src[FS_PATH_MAX + 8];
            if (snprintf(src, sizeof(src), "%s/gm9/%s", dir, s->rel) >= (int)sizeof(src) ||
                !fs_read_file(src, FS_ARCHIVE_MAX_FILE, &own, &blen)) {
                snprintf(err, sizeof(err), FS_TR(app->lang, "%s could not be read from tmp/.", "%s no se pudo leer de tmp/."), s->rel);
                goto stopped;
            }
            bytes = own;
        }
        fs_write_req req = {s->dest, bytes, blen, s->is_payload ? FS_KIND_FIRM : FS_KIND_FILE, s->new_sha256, app->cfg.dry_run, app->lang};
        char werr[FS_MSG_MAX] = "";
        bool wrote = fs_safe_write(&req, werr, sizeof(werr));
        free(own);
        if (!wrote) {
            fs_msg_write_failed(s->dest, werr, err, sizeof(err)); /* the STOPPED text names its path: shown as it is */
            goto stopped;
        }
        done++;
        fs_log(app->cfg.dry_run ? FS_TR(app->lang, "GodMode9: dry run, %u of %u checked: %s", "GodMode9: simulacro, %u de %u comprobados: %s")
                                : FS_TR(app->lang, "GodMode9: %u of %u written: %s", "GodMode9: %u de %u escritos: %s"),
               done, total, s->dest);
    }
    log_gm9_conflicts(app, p, p->n);
    char ver[24], text[400];
    fs_version_format(&p->new_version, ver, sizeof(ver));
    if (app->cfg.dry_run) {
        fs_ui_build_gm9_dry_result(app->lang, ver, total, text, sizeof(text));
        say(app, false, "%s", text);
        return true;
    }
    /* state.json: the release's hash of every gm9/ file handled, the tag, the files left on the SD and the .bak/.new made. */
    record_gm9_outcome(app, p, p->n, false, done, total);
    read_sd_versions(app);
    c->status = FS_CS_UP_TO_DATE;
    fs_ui_build_gm9_result(app->lang, ver, p->steps[p->n - 1].write, p, text, sizeof(text));
    say(app, false, "%s", text);
    return true;

stopped:
    /* What is on the SD now goes to state.json and the log: the steps before the failed one, conflicts included. Nothing is
     * deleted or undone. */
    log_gm9_conflicts(app, p, failed_at);
    record_gm9_outcome(app, p, failed_at, true, done, total);
    read_sd_versions(app);
    fs_ui_build_gm9_stopped(app->lang, done, total, err, msg, sizeof(msg));
    say(app, true, "%s", msg);
    return false;
}

typedef enum { PART_SKIPPED, PART_OK, PART_FAILED } part_result;

/* The .3dsx of app `i`: download into memory (size and digest checked), safe-write, record. `note` gets a sentence for
 * the result line. After PART_OK, *recorded says whether state.json took the record. */
static part_result install_3dsx(fs_app *app, int i, fs_net_progress progress, void *ctx, bool *recorded, char *note, size_t notelen)
{
    const fs_app_entry_t *e = &app->cfg.apps[i];
    fs_app_rt *rt = &app->apps[i];
    char err[FS_MSG_MAX] = "";
    *recorded = true;

    fs_config_error_t derr = {0, ""};
    if (!fs_config_check_app_destination(&app->cfg, (size_t)i, app->lang, &derr)) { /* second look, right before writing */
        app_fail(app, e, derr.message);
        return PART_FAILED;
    }

    if (!fs_source_download_url_ok(&e->source, rt->latest.asset_url)) { /* the parser checked it; once more before the network */
        app_fail(app, e, FS_TR(app->lang, "the download address is not allowed for this source.", "la dirección de descarga no está permitida para esta fuente."));
        return PART_FAILED;
    }

    /* 1. The asset itself (not the API), into memory: size and GitHub's digest must match. */
    fs_net_response resp;
    if (!fs_net_get(rt->latest.asset_url, NULL, false, FS_ASSET_MAX_SIZE, progress, ctx, &resp, app->lang, err, sizeof(err))) {
        app_fail_k(app, e, FS_FAIL_NETWORK, err);
        return PART_FAILED;
    }
    if (resp.status != 200) {
        snprintf(err, sizeof(err), FS_TR(app->lang, "the download answered HTTP %ld.", "la descarga respondió HTTP %ld."), resp.status);
        long status = resp.status;
        fs_net_free(&resp);
        app_fail_k(app, e, status == 403 || status == 429 ? FS_FAIL_RATE : FS_FAIL_APP, err);
        return PART_FAILED;
    }
    if (rt->latest.has_size && resp.len != rt->latest.asset_size) {
        fs_net_free(&resp);
        app_fail(app, e, FS_TR(app->lang, "the downloaded size does not match GitHub's.", "el tamaño descargado no coincide con el de GitHub."));
        return PART_FAILED;
    }
    uint8_t digest[FS_SHA256_SIZE];
    fs_sha256(resp.body, resp.len, digest);
    if (rt->latest.has_digest && memcmp(digest, rt->latest.asset_sha256, FS_SHA256_SIZE) != 0) {
        fs_net_free(&resp);
        app_fail(app, e, FS_TR(app->lang, "the downloaded SHA-256 does not match GitHub's.", "el SHA-256 descargado no coincide con el de GitHub."));
        return PART_FAILED;
    }
    if (!rt->latest.has_digest) {
        fs_log(FS_TR(app->lang, "%s %s: %s gives no SHA-256 for %s; checked by %s", "%s %s: %s no da SHA-256 de %s; se comprueba por %s"), e->name,
               rt->latest.tag, fs_source_label(e->source.kind), rt->latest.asset_name,
               rt->latest.has_size ? FS_TR(app->lang, "size and TLS only", "tamaño y TLS solamente") : FS_TR(app->lang, "TLS only", "TLS solamente"));
    }

    /* 2. Through the safe-write function (it validates the .3dsx and keeps a .bak). */
    fs_write_req req = {e->path, resp.body, resp.len, FS_KIND_3DSX, rt->latest.has_digest ? rt->latest.asset_sha256 : NULL,
                        app->cfg.dry_run, app->lang};
    bool io = false;
    bool ok = fs_safe_write_ex(&req, err, sizeof(err), &io);
    fs_net_free(&resp);
    if (!ok) {
        app_fail_k(app, e, io ? FS_FAIL_SD : FS_FAIL_APP, err);
        return PART_FAILED;
    }
    if (app->cfg.dry_run) {
        snprintf(note, notelen, "%s", FS_TR(app->lang, ".3dsx checked, nothing written", ".3dsx comprobada, no se escribió nada"));
        return PART_OK;
    }
    fs_log(FS_TR(app->lang, "%s %s: installed in %s", "%s %s: instalada en %s"), e->name, rt->latest.tag, e->path);

    /* 3. Remember what was written: a .3dsx carries no version. */
    if (app->state_ok) {
        fs_state_prune_apps(&app->state, &app->cfg);
    }
    if (!app->state_ok) {
        *recorded = false;
        save_state(app, err, sizeof(err));
    } else if (!fs_state_set_app_updated(&app->state, e->path, e->repo, rt->latest.tag, rt->latest.updated, digest)) {
        snprintf(err, sizeof(err), "%s", FS_TR(app->lang, "no room for the record in state.json.", "no hay sitio para el registro en state.json."));
        *recorded = false;
    } else {
        *recorded = save_state(app, err, sizeof(err));
    }
    rt->present = true;
    memcpy(rt->sha256, digest, sizeof(digest));
    if (*recorded) {
        char newtag[FS_TAG_MAX];
        snprintf(newtag, sizeof(newtag), "%s", rt->latest.tag);
        snprintf(rt->installed_tag, sizeof(rt->installed_tag), "%s", newtag);
        rt->part3.status = FS_APP_UP_TO_DATE;
        snprintf(note, notelen, "%s", FS_TR(app->lang, ".3dsx installed", ".3dsx instalada"));
    } else {
        rt->installed_tag[0] = '\0';
        rt->part3.status = FS_APP_UNKNOWN_VERSION; /* nothing recorded the version */
        snprintf(note, notelen, FS_TR(app->lang, ".3dsx installed but not recorded: %s", ".3dsx instalada pero sin registrar: %s"), err);
    }
    return PART_OK;
}

bool fs_app_cia_offered(const fs_app *app, int i)
{
    if (!fs_app_install_offered(app, i)) {
        return false;
    }
    const fs_app_rt *rt = &app->apps[i];
    return fs_app_part_offered(rt->part_cia, rt->part3);
}

/* The CIA goes through the chunk writer while its SHA-256 is computed (GitHub's digest, when there is one). */
typedef struct {
    fs_chunk_writer *w;
    fs_sha256_ctx sha;
} cia_sink;

static bool cia_sink_write(void *ctx, const uint8_t *data, size_t n)
{
    cia_sink *s = ctx;
    fs_sha256_update(&s->sha, data, n);
    return fs_chunk_write(s->w, data, n);
}

void fs_app_notice(fs_app *app, bool error, const char *msg)
{
    say(app, error, "%s", msg);
}

void fs_app_cia_discard(fs_app *app, int i)
{
    fs_app_rt *rt = &app->apps[i];
    if (rt->cia_path[0] != '\0') {
        fs_remove_tmp_file(rt->cia_path);
    }
    rt->cia_path[0] = '\0';
    rt->cia_ready = false;
    rt->cia_needs_reinstall = false;
    rt->extras_fresh = false; /* declined or finished: nothing of this install may reach a later one */
    rt->cia_kept = false;
    rt->cia_kept_tag[0] = '\0';
}

bool fs_app_prepare_cia(fs_app *app, int i, fs_net_progress progress, void *ctx)
{
    if (i < 0 || (size_t)i >= app->cfg.napps) {
        return false;
    }
    app->fail_kind = FS_FAIL_NONE;
    const fs_app_entry_t *e = &app->cfg.apps[i];
    fs_app_rt *rt = &app->apps[i];
    const fs_release_t *cr = &rt->latest_cia;
    char err[FS_MSG_MAX] = "";
    fs_app_cia_discard(app, i);
    if (!rt->has_cia || !rt->checked) {
        return app_fail(app, e, FS_TR(app->lang, "there is no CIA to install.", "no hay ningún CIA que instalar."));
    }
    if (!fs_source_download_url_ok(&e->source, cr->asset_url)) {
        return app_fail(app, e, FS_TR(app->lang, "the download address is not allowed for this source.", "la dirección de descarga no está permitida para esta fuente."));
    }
    char path[FS_PATH_MAX];
    snprintf(path, sizeof(path), FS_TMP_DIR "/app-%s", cr->asset_name);
    cia_sink sink;
    sink.w = fs_chunk_open(path, app->lang, err, sizeof(err));
    if (sink.w == NULL) {
        return app_fail_k(app, e, FS_FAIL_SD, err);
    }
    fs_sha256_init(&sink.sha);
    size_t got = 0;
    bool sd_failed = false;
    bool ok = fs_net_download(cr->asset_url, fs_asset_size_cap(cr->asset_name), progress, ctx, cia_sink_write, &sink, &got, app->lang, err,
                              sizeof(err));
    if (!fs_chunk_close(sink.w, ok) && ok) {
        ok = false;
        snprintf(err, sizeof(err), "%s", FS_TR(app->lang, "could not finish writing the CIA to the SD card. Is it full or locked?", "no se pudo terminar de escribir el CIA en la tarjeta SD. ¿Está llena o bloqueada?"));
        sd_failed = true;
    }
    if (!ok) {
        return app_fail_k(app, e, sd_failed ? FS_FAIL_SD : FS_FAIL_NETWORK, err);
    }
    uint8_t digest[FS_SHA256_SIZE];
    fs_sha256_final(&sink.sha, digest);
    const char *why = NULL;
    if (cr->has_size && got != cr->asset_size) {
        why = FS_TR(app->lang, "the downloaded size does not match the one the site states.", "el tamaño descargado no coincide con el que indica el sitio.");
    } else if (cr->has_digest && memcmp(digest, cr->asset_sha256, FS_SHA256_SIZE) != 0) {
        why = FS_TR(app->lang, "the downloaded SHA-256 does not match GitHub's.", "el SHA-256 descargado no coincide con el de GitHub.");
    }
    fs_cia_info info;
    if (why == NULL && !fs_cia_validate_file(path, app->lang, &info, err, sizeof(err))) {
        why = err;
    }
    if (why != NULL) {
        fs_remove_tmp_file(path);
        return app_fail(app, e, why);
    }
    snprintf(rt->cia_path, sizeof(rt->cia_path), "%s", path);
    rt->cia_ready = true;
    rt->cia_title_id = info.title_id;
    rt->cia_title_version = info.title_version;
    rt->cia_size = got;
    char hex[17];
    fs_cia_title_hex(info.title_id, hex);
    fs_log(FS_TR(app->lang, "%s %s: CIA %s downloaded (%zu bytes), title %s version %u, contents match their TMD hash; %s", "%s %s: CIA %s descargado (%zu bytes), título %s versión %u, contenidos acordes con el hash del TMD; %s"),
           e->name, cr->tag, cr->asset_name, got, hex, (unsigned)info.title_version,
           cr->has_digest ? FS_TR(app->lang, "SHA-256 from GitHub matches", "el SHA-256 de GitHub coincide")
           : cr->has_size ? FS_TR(app->lang, "size matches the site's", "el tamaño coincide con el del sitio")
                          : FS_TR(app->lang, "TLS only", "TLS solamente"));
    return true;
}

bool fs_app_cia_kept(const fs_app *app, int i)
{
    if (i < 0 || (size_t)i >= app->cfg.napps) {
        return false;
    }
    const fs_app_rt *rt = &app->apps[i];
    return rt->cia_kept && rt->cia_ready && rt->has_cia && strcmp(rt->cia_kept_tag, rt->latest_cia.tag) == 0;
}

bool fs_app_cia_needs_reinstall(const fs_app *app, int i)
{
    return i >= 0 && (size_t)i < app->cfg.napps && app->apps[i].cia_ready && app->apps[i].cia_needs_reinstall;
}

/* The downloaded CIA through AM. `reinstall`: remove the installed copy first (after the second confirmation). */
static part_result install_cia(fs_app *app, int i, bool reinstall, bool *recorded, char *note, size_t notelen)
{
    const fs_app_entry_t *e = &app->cfg.apps[i];
    fs_app_rt *rt = &app->apps[i];
    char err[FS_MSG_MAX] = "";
    *recorded = true;
    /* an app is never a self-update; the whole-file digest is checked when its source published one */
    fs_cia_install_req req = {rt->cia_path, app->cfg.dry_run, reinstall, app->lang, false, rt->latest.has_digest ? rt->latest.asset_sha256 : NULL};
    fs_cia_install_result res;
    bool ok = fs_cia_install(&req, &res, err, sizeof(err));
    if (!ok && res.needs_reinstall && !reinstall) {
        rt->cia_needs_reinstall = true; /* the file stays for the retry */
        snprintf(note, notelen, "%s", FS_TR(app->lang, ".cia: that version is already installed", ".cia: esa versión ya está instalada"));
        return PART_FAILED;
    }
    if (!ok && res.old_removed) {
        /* The old copy is gone and the new one did not go in: keep the validated file so X retries from it. */
        rt->cia_kept = true;
        char kept[FS_TAG_MAX];
        snprintf(kept, sizeof(kept), "%s", rt->latest_cia.tag);
        snprintf(rt->cia_kept_tag, sizeof(rt->cia_kept_tag), "%s", kept);
        rt->cia_needs_reinstall = false;
        rt->part_cia.status = FS_APP_NOT_INSTALLED;
        char msg[FS_MSG_MAX];
        snprintf(msg, sizeof(msg), FS_TR(app->lang, "the old copy was removed and the install failed (%s). Press X again to retry from the kept file.",
                                         "se quitó la copia anterior y la instalación falló (%s). Pulsa X otra vez para reintentar desde el archivo guardado."), err);
        fs_log("%s: %s", e->name, msg);
        app_fail(app, e, msg);
        return PART_FAILED;
    }
    fs_app_cia_discard(app, i);
    if (!ok) {
        app_fail(app, e, err);
        return PART_FAILED;
    }
    if (app->cfg.dry_run) {
        snprintf(note, notelen, "%s", FS_TR(app->lang, ".cia downloaded to tmp and validated; dry run, AM not called, nothing installed", ".cia descargado a tmp y validado; simulacro, no se llamó a AM, no se instaló nada"));
        return PART_OK;
    }
    if (app->state_ok) {
        fs_state_prune_cias(&app->state, &app->cfg);
    }
    if (!app->state_ok) {
        *recorded = false;
        save_state(app, err, sizeof(err));
    } else if (!fs_state_set_cia(&app->state, res.title_id, res.title_version, e->repo, rt->latest_cia.tag, rt->latest_cia.updated)) {
        snprintf(err, sizeof(err), "%s", FS_TR(app->lang, "no room for the record in state.json.", "no hay sitio para el registro en state.json."));
        *recorded = false;
    } else {
        *recorded = save_state(app, err, sizeof(err));
    }
    if (*recorded) {
        rt->part_cia.status = FS_APP_UP_TO_DATE;
        snprintf(note, notelen, "%s", FS_TR(app->lang, ".cia installed: look for it on the HOME Menu", ".cia instalado: búscalo en el menú HOME"));
    } else {
        rt->part_cia.status = FS_APP_UNKNOWN_VERSION;
        snprintf(note, notelen, FS_TR(app->lang, ".cia installed (look for it on the HOME Menu) but not recorded: %s", ".cia instalado (búscalo en el menú HOME) pero sin registrar: %s"), err);
    }
    return PART_OK;
}

static void plan_extras_for(fs_app *app, int i, bool fresh, fs_extras_scan *scan, fs_extras_plan *plan, int *state, char *err, size_t errlen)
{
    const fs_app_entry_t *e = &app->cfg.apps[i];
    *state = 0;
    err[0] = '\0';
    fs_extras_list_result lr = fs_extras_list(e->name, scan, app->lang, err, errlen);
    if (lr == FS_EXTRAS_LIST_ABSENT) {
        return;
    }
    if (lr == FS_EXTRAS_LIST_FAILED) {
        *state = 2;
        fs_log("%s: %s", e->name, err);
        return;
    }
    if (fs_extras_plan_build(&app->cfg, &app->state, fresh, scan, fs_extras_disk_state, NULL, app->lang, plan) != FS_EXTRAS_OK) {
        *state = 2;
        fs_log("%s: %s", e->name, plan->detail); /* the full reason; the short line goes on screen */
        snprintf(err, errlen, "%s", plan->error);
        return;
    }
    *state = 1;
}

void fs_app_plan_extras(fs_app *app, int i)
{
    static fs_extras_scan scan;
    static fs_extras_plan plan;
    app->extras_state = 0;
    app->extras_files = app->extras_replaced = app->extras_conflicts = 0;
    app->extras_error[0] = '\0';
    if (i < 0 || (size_t)i >= app->cfg.napps) {
        return;
    }
    fs_app_rt *rt = &app->apps[i];
    plan_extras_for(app, i, rt->status == FS_APP_NOT_INSTALLED, &scan, &plan, &app->extras_state, app->extras_error, sizeof(app->extras_error));
    if (app->extras_state == 1) {
        app->extras_files = (unsigned)fs_extras_to_write(&plan);
        app->extras_replaced = plan.replaced;
        app->extras_conflicts = plan.conflicts;
    }
}

/* After a successful install: copy the app's extras (the plan is made again, now, from what is on the SD). Adds a
 * line to `notes`; false when it failed (the app itself is installed). */
static bool apply_extras(fs_app *app, int i, bool fresh, char *notes, size_t cap)
{
    static fs_extras_scan scan;
    static fs_extras_plan plan;
    const fs_app_entry_t *e = &app->cfg.apps[i];
    int state = 0;
    char err[FS_MSG_MAX];
    plan_extras_for(app, i, fresh, &scan, &plan, &state, err, sizeof(err));
    size_t n = strlen(notes);
    const char *sep = n > 0 ? "; " : "";
    if (state == 0) {
        return true;
    }
    if (state == 2) {
        snprintf(notes + n, cap - n, "%s%s", sep, err);
        return false;
    }
    fs_extras_apply_result r;
    if (!fs_extras_apply(&app->cfg, &app->state, e->name, &plan, app->cfg.dry_run, app->lang, &r, err, sizeof(err))) {
        fs_log("%s: %s (%u of %u extras copied before the error)", e->name, err, r.written + r.replaced + r.conflicts, r.planned);
        snprintf(notes + n, cap - n,
                 FS_TR(app->lang, "%s%u of %u extras copied before the error: %s (the app itself is installed; see the log)",
                       "%s%u de %u extras copiados antes del error: %s (la app en sí está instalada; mira el log)"),
                 sep, r.written + r.replaced + r.conflicts, r.planned, err);
        return false;
    }
    if (app->cfg.dry_run) {
        size_t nw = fs_extras_to_write(&plan);
        snprintf(notes + n, cap - n,
                 nw == 1 ? FS_TR(app->lang, "%sextras: %zu file checked, nothing written", "%sextras: %zu archivo comprobado, no se escribió nada")
                         : FS_TR(app->lang, "%sextras: %zu files checked, nothing written", "%sextras: %zu archivos comprobados, no se escribió nada"),
                 sep, nw);
        return true;
    }
    char part[240] = "";
    size_t pn = 0;
    if (r.written > 0) {
        pn += (size_t)snprintf(part + pn, sizeof(part) - pn, FS_TR(app->lang, "%s%u written", "%s%u escritos"), pn ? ", " : "", r.written);
    }
    if (r.replaced > 0) {
        pn += (size_t)snprintf(part + pn, sizeof(part) - pn, FS_TR(app->lang, "%s%u replaced", "%s%u reemplazados"), pn ? ", " : "", r.replaced);
    }
    if (r.conflicts > 0) {
        pn += (size_t)snprintf(part + pn, sizeof(part) - pn, FS_TR(app->lang, "%s%u kept as .new (", "%s%u guardados como .new ("), pn ? ", " : "", r.conflicts);
        unsigned shown = 0;
        for (size_t k = 0; k < plan.n && pn < sizeof(part) - 40; k++) {
            if (plan.items[k].action == FS_EXTRA_NEW && shown < 2) {
                const char *base = strrchr(plan.items[k].target, '/');
                pn += (size_t)snprintf(part + pn, sizeof(part) - pn, "%s%s", shown ? ", " : "", base != NULL ? base + 1 : plan.items[k].target);
                shown++;
            }
        }
        pn += (size_t)snprintf(part + pn, sizeof(part) - pn, "%s)", r.conflicts > shown ? FS_TR(app->lang, ", see the log", ", mira el log") : "");
    }
    if (pn == 0) {
        snprintf(part, sizeof(part), "%s", FS_TR(app->lang, "nothing to copy, all identical", "nada que copiar, todo idéntico"));
    }
    snprintf(notes + n, cap - n, "%sextras: %s", sep, part);
    return true;
}

static void finish_install(fs_app *app, int i, bool any_failed, const char *notes)
{
    fs_app_rt *rt = &app->apps[i];
    const fs_app_entry_t *e = &app->cfg.apps[i];
    rt->status = fs_app_combine_status(rt->part3, rt->part_cia);
    if (app->cfg.dry_run) {
        say(app, any_failed, FS_TR(app->lang, "Dry run: %s %s: %s.", "Simulacro: %s %s: %s."), e->name, rt->latest.tag, notes);
    } else {
        say(app, any_failed || rt->status == FS_APP_UNKNOWN_VERSION, FS_TR(app->lang, "%s %s: %s.", "%s %s: %s."), e->name, rt->latest.tag, notes);
    }
}

bool fs_app_install_app(fs_app *app, int i, fs_net_progress progress, void *ctx)
{
    if (i < 0 || (size_t)i >= app->cfg.napps) {
        return false;
    }
    app->fail_kind = FS_FAIL_NONE;
    const fs_app_entry_t *e = &app->cfg.apps[i];
    fs_app_rt *rt = &app->apps[i];
    if (!fs_app_install_offered(app, i)) {
        return app_fail(app, e, FS_TR(app->lang, "check for updates first.", "comprueba antes las actualizaciones."));
    }
    bool do3 = fs_app_part_offered(rt->part3, rt->part_cia), doc = fs_app_part_offered(rt->part_cia, rt->part3);
    char notes[700] = "", note[200];
    bool recorded = true, failed = false;
    const bool fresh = rt->status == FS_APP_NOT_INSTALLED; /* a parameter of this install, never read from a past one */
    rt->extras_fresh = fresh;                              /* only for the CIA reinstall question, which comes next */
    size_t n = 0;

    /* The .3dsx first, then the CIA: separate results, each in the line. */
    if (do3) {
        part_result r = install_3dsx(app, i, progress, ctx, &recorded, note, sizeof(note));
        if (r == PART_FAILED) {
            fs_app_cia_discard(app, i); /* the message of the failure stays on screen */
            return false;
        }
        n += (size_t)snprintf(notes + n, sizeof(notes) - n, "%s", note);
        failed = failed || !recorded;
    }
    if (doc) {
        if (!rt->cia_ready && !fs_app_prepare_cia(app, i, progress, ctx)) {
            return false;
        }
        part_result r = install_cia(app, i, false, &recorded, note, sizeof(note));
        if (r == PART_FAILED && rt->cia_needs_reinstall) {
            n += (size_t)snprintf(notes + n, sizeof(notes) - n, "%s%s", n > 0 ? "; " : "", note);
            finish_install(app, i, false, notes);
            return true; /* main asks the second question */
        }
        if (r == PART_FAILED) {
            return false;
        }
        n += (size_t)snprintf(notes + n, sizeof(notes) - n, "%s%s", n > 0 ? "; " : "", note);
        failed = failed || !recorded;
    }
    failed = !apply_extras(app, i, fresh, notes, sizeof(notes)) || failed; /* only after the app itself went in */
    rt->extras_fresh = false;
    finish_install(app, i, failed, notes);
    return true;
}

bool fs_app_cia_reinstall(fs_app *app, int i)
{
    if (!fs_app_cia_needs_reinstall(app, i)) {
        return false;
    }
    bool recorded = true;
    char note[200], notes[700];
    part_result r = install_cia(app, i, true, &recorded, note, sizeof(note));
    if (r == PART_FAILED) {
        return false;
    }
    snprintf(notes, sizeof(notes), "%s", note);
    bool extras_ok = apply_extras(app, i, app->apps[i].extras_fresh, notes, sizeof(notes));
    app->apps[i].extras_fresh = false; /* this install is over */
    finish_install(app, i, !recorded || !extras_ok, notes);
    return true;
}

static void apply_self(fs_app *app, size_t i)
{
    fs_app_rt *rt = &app->apps[i];
    rt->blocked = fs_app_is_running_binary(app->cfg.apps[i].path, app->self_argv0[0] != '\0' ? app->self_argv0 : NULL);
    if (rt->blocked) {
        rt->failed = true;
        snprintf(rt->error, sizeof(rt->error), "%s", FS_TR(app->lang, "This is FirmSync itself", "Es el propio FirmSync"));
        fs_log(FS_TR(app->lang, "%s: its path is the running FirmSync; never installed over", "%s: su ruta es el FirmSync en ejecución; no se instala encima"), app->cfg.apps[i].name);
    }
}

void fs_app_set_self(fs_app *app, const char *argv0)
{
    /* argv[0] is normalised here, once: this value is what the apps list, the self-update mode and its destination use */
    if (!fs_self_normalize_argv0(argv0, app->self_argv0, sizeof(app->self_argv0))) {
        app->self_argv0[0] = '\0';
    }
    for (size_t i = 0; i < app->cfg.napps; i++) {
        apply_self(app, i);
    }
}

void fs_app_set_language(fs_app *app, fs_lang lang)
{
    app->lang = lang;
    uint8_t *text = NULL;
    size_t len = 0;
    char *out = NULL;
    char err[FS_MSG_MAX] = "";
    bool saved = false;
    if (fs_read_file(FS_CONFIG_PATH, 64 * 1024, &text, &len)) {
        size_t need = fs_config_set_language((const char *)text, len, lang, NULL, 0);
        out = malloc(need + 1);
        if (out == NULL) {
            snprintf(err, sizeof(err), "%s", FS_TR(lang, "Out of memory.", "Sin memoria."));
        } else {
            fs_config_set_language((const char *)text, len, lang, out, need + 1);
            /* Never save a file that does not load: parse what would be written first. */
            fs_config_t *check = malloc(sizeof(*check)); /* 64 apps: far too big for the stack */
            fs_config_error_t cerr = {0, ""};
            bool good = check != NULL && fs_config_parse(out, need, lang, check, &cerr) && check->language == lang;
            free(check);
            if (good) {
                fs_write_req req = {FS_CONFIG_PATH, (const uint8_t *)out, need, FS_KIND_FILE, NULL, false, lang};
                saved = fs_safe_write(&req, err, sizeof(err));
                if (saved) {
                    app->cfg.language = lang;
                }
            } else {
                snprintf(err, sizeof(err), FS_TR(lang, "config.ini, line %d: %s", "config.ini, línea %d: %s"), cerr.line,
                         cerr.message);
            }
        }
    }
    free(out);
    free(text);
    if (saved) {
        say(app, false, "%s", FS_TR(lang, "Language: English.", "Idioma: español."));
    } else {
        say(app, true, FS_TR(lang, "Language changed, but it could not be saved in config.ini. %s",
                             "Idioma cambiado, pero no se pudo guardar en config.ini. %s"),
            err);
    }
}

/* ---- Universal-DB browser -------------------------------------------------------------------- */

bool fs_app_set_browser(fs_app *app, bool on)
{
    const fs_lang lang = app->lang;
    uint8_t *text = NULL;
    size_t len = 0;
    char *out = NULL;
    char err[FS_MSG_MAX] = "";
    fs_io_fail why;
    bool saved = false;
    fs_config_t *check = malloc(sizeof(*check)); /* the parse-before-write copy: 64 apps do not fit on the stack */
    if (check == NULL) {
        snprintf(err, sizeof(err), "%s", FS_TR(lang, "Out of memory.", "Sin memoria."));
    } else if (!fs_read_file_ex(FS_CONFIG_PATH, 64 * 1024, &text, &len, &why)) {
        char wbuf[48];
        fs_io_fail_text(&why, lang, wbuf, sizeof(wbuf));
        snprintf(err, sizeof(err), FS_TR(lang, "Could not read %s (%s).", "No se pudo leer %s (%s)."), FS_CONFIG_PATH, wbuf);
    } else {
        size_t need = fs_config_set_browser((const char *)text, len, on, NULL, 0);
        out = malloc(need + 1);
        if (out == NULL) {
            snprintf(err, sizeof(err), "%s", FS_TR(lang, "Out of memory.", "Sin memoria."));
        } else {
            fs_config_set_browser((const char *)text, len, on, out, need + 1);
            fs_config_error_t cerr = {0, ""};
            /* Never save a file that does not load: parse what would be written first. */
            if (fs_config_parse(out, need, lang, check, &cerr) && check->universal_db_browser == on) {
                /* an explicit user action: written even under dry_run */
                fs_write_req req = {FS_CONFIG_PATH, (const uint8_t *)out, need, FS_KIND_FILE, NULL, false, lang};
                saved = fs_safe_write(&req, err, sizeof(err));
            } else {
                snprintf(err, sizeof(err), FS_TR(lang, "config.ini, line %d: %s", "config.ini, línea %d: %s"), cerr.line, cerr.message);
            }
        }
    }
    free(check);
    free(out);
    free(text);
    if (saved) {
        app->cfg.universal_db_browser = on;
        if (!on) {
            free_udb(app);
        }
        say(app, false, "%s", on ? FS_TR(lang, "Universal-DB search is on: Y on the Apps page.", "Búsqueda en Universal-DB activada: Y en la página Apps.")
                                 : FS_TR(lang, "Universal-DB search is off.", "Búsqueda en Universal-DB desactivada."));
    } else {
        say(app, true, FS_TR(lang, "Could not save config.ini. %s", "No se pudo guardar config.ini. %s"), err);
    }
    return saved;
}

const fs_udb_t *fs_app_udb_open(fs_app *app, fs_net_progress progress, void *ctx)
{
    if (!app->net_ready) {
        say(app, true, "%s", FS_TR(app->lang, "The network is not available. Turn Wi-Fi on and try again.", "La red no está disponible. Activa el Wi-Fi e inténtalo de nuevo."));
        return NULL;
    }
    fs_source_t src = {FS_SRC_UDB, ""};
    char err[FS_MSG_MAX] = "";
    if (!fetch_udb(app, &src, "Universal-DB", progress, ctx, err, sizeof(err))) {
        say(app, true, "%s", err);
        free_udb(app); /* a failed download is not remembered: the next search tries again */
        return NULL;
    }
    return app->udb;
}

void fs_app_udb_close(fs_app *app)
{
    free_udb(app);
}

/* apps.ini's text (an absent file is an empty text): *text is malloc'd, with room for `extra` more bytes. */
static bool read_apps_text(fs_app *app, size_t extra, uint8_t **text, size_t *len)
{
    *text = NULL;
    *len = 0;
    if (fs_file_exists(FS_APPS_PATH)) {
        fs_io_fail why;
        char wbuf[48];
        if (!fs_read_file_ex(FS_APPS_PATH, 64 * 1024, text, len, &why)) {
            say(app, true, FS_TR(app->lang, "Could not read %s (%s).", "No se pudo leer %s (%s)."), FS_APPS_PATH, why_text(app, &why, wbuf, sizeof(wbuf)));
            return false;
        }
    }
    (void)extra;
    return true;
}

/* Every entry's runtime state from scratch (after a change that does not map one to one). */
static void reset_runtime(fs_app *app)
{
    memset(app->apps, 0, sizeof(app->apps));
    for (size_t i = 0; i < app->cfg.napps; i++) {
        refresh_app_file(app, (int)i);
        apply_self(app, i);
    }
}

/* Writes `out` as apps.ini (an explicit user action: also under dry_run) and loads it again. */
static bool save_apps(fs_app *app, const char *out, size_t n)
{
    char err[FS_MSG_MAX] = "";
    fs_write_req req = {FS_APPS_PATH, (const uint8_t *)out, n, FS_KIND_FILE, NULL, false, app->lang};
    if (!fs_safe_write(&req, err, sizeof(err))) {
        say(app, true, FS_TR(app->lang, "Could not save apps.ini. %s", "No se pudo guardar apps.ini. %s"), err);
        return false;
    }
    load_apps(app);
    return true;
}

int fs_app_apps_add(fs_app *app, const char *slug, const char *title, char name[FS_APP_NAME_MAX])
{
    uint8_t *text = NULL;
    size_t len = 0, outlen = 0;
    int result = -1;
    if (!read_apps_text(app, FS_APPSLIST_ADD_MAX, &text, &len)) {
        return -1;
    }
    size_t cap = len + FS_APPSLIST_ADD_MAX;
    char *out = malloc(cap);
    fs_appslist_entry e = {slug, title};
    fs_config_error_t cerr = {0, ""};
    if (out == NULL) {
        say(app, true, "%s", FS_TR(app->lang, "Out of memory.", "Sin memoria."));
    } else if (!fs_appslist_add(&app->cfg, (const char *)text, len, &e, app->lang, out, cap, &outlen, name, &cerr)) {
        say(app, true, FS_TR(app->lang, "Not added: %s", "No se añadió: %s"), cerr.message);
    } else {
        size_t old = app->cfg.napps;
        if (save_apps(app, out, outlen)) {
            if (app->apps_error[0] == '\0' && app->cfg.napps == old + 1) {
                memset(&app->apps[old], 0, sizeof(app->apps[old]));
                refresh_app_file(app, (int)old);
                apply_self(app, old);
            } else {
                reset_runtime(app);
            }
            result = (int)old;
            fs_log(FS_TR(app->lang, "apps.ini: added [%s] (%s)", "apps.ini: añadida [%s] (%s)"), name, slug);
        }
    }
    free(out);
    free(text);
    return result;
}

bool fs_app_apps_remove(fs_app *app, int i)
{
    if (i < 0 || (size_t)i >= app->cfg.napps) {
        return false;
    }
    uint8_t *text = NULL;
    size_t len = 0, outlen = 0;
    bool ok = false;
    char name[FS_APP_NAME_MAX];
    snprintf(name, sizeof(name), "%s", app->cfg.apps[i].name);
    if (!read_apps_text(app, 0, &text, &len)) {
        return false;
    }
    char *out = malloc(len + 1);
    fs_config_error_t cerr = {0, ""};
    if (out == NULL) {
        say(app, true, "%s", FS_TR(app->lang, "Out of memory.", "Sin memoria."));
    } else if (!fs_appslist_remove(&app->cfg, (const char *)text, len, name, app->lang, out, len + 1, &outlen, &cerr)) {
        say(app, true, FS_TR(app->lang, "Not removed: %s", "No se quitó: %s"), cerr.message);
    } else {
        size_t old = app->cfg.napps;
        fs_app_rt *keep = malloc(sizeof(app->apps)); /* the runtime states, kept to shift them (too big for the stack) */
        if (keep != NULL) {
            memcpy(keep, app->apps, sizeof(app->apps));
        }
        if (save_apps(app, out, outlen)) {
            if (keep != NULL && app->apps_error[0] == '\0' && app->cfg.napps + 1 == old) {
                memset(app->apps, 0, sizeof(app->apps));
                for (size_t k = 0; k < app->cfg.napps; k++) {
                    app->apps[k] = keep[k < (size_t)i ? k : k + 1];
                }
            } else {
                reset_runtime(app);
            }
            ok = true;
            fs_log(FS_TR(app->lang, "apps.ini: removed [%s] (the app itself stays installed)", "apps.ini: quitada [%s] (la app sigue instalada)"), name);
        }
        free(keep);
    }
    free(out);
    free(text);
    return ok;
}

bool fs_app_check_app(fs_app *app, int i)
{
    if (i < 0 || (size_t)i >= app->cfg.napps || !app->cfg_ok || !app->net_ready) {
        return false;
    }
    return check_app(app, i) == FETCH_OK;
}

size_t fs_app_missing(const fs_app *app, size_t *out, size_t outmax)
{
    fs_app_status status[FS_APPS_MAX];
    bool eligible[FS_APPS_MAX];
    size_t n = app->cfg.napps < FS_APPS_MAX ? app->cfg.napps : FS_APPS_MAX;
    for (size_t i = 0; i < n; i++) {
        status[i] = app->apps[i].status;
        eligible[i] = app->cfg.apps[i].enabled && !app->apps[i].blocked && app->apps[i].checked && !app->apps[i].failed;
    }
    return fs_apps_missing(status, eligible, n, out, outmax);
}
