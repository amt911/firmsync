#include "app.h"

#include <3ds.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include "core/msgfmt.h"
#include "core/appslist.h"
#include "core/check_progress.h"
#include "core/content.h"
#include "core/hash.h"
#include "core/extras.h"
#include "core/marker.h"
#include "core/ui_view_gm9.h"
#include "core/ratelimit.h"
#include "core/token.h"
#include "core/zipapp.h"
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

/* The optional GitHub token: absent = none. A bad one is said and left out; its text goes nowhere but the request header. */
static void load_github_token(fs_app *app)
{
    uint8_t *text = NULL;
    size_t len = 0;
    char token[FS_GITHUB_TOKEN_MAX] = "";
    app->token_bad = false;
    if (fs_file_exists(FS_GITHUB_TOKEN_PATH)) {
        fs_token_result r = FS_TOKEN_BAD;
        if (fs_read_file(FS_GITHUB_TOKEN_PATH, 1024, &text, &len)) {
            r = fs_github_token_parse((const char *)text, len, token, sizeof(token));
            free(text);
        }
        app->token_bad = r == FS_TOKEN_BAD;
        if (r == FS_TOKEN_OK) {
            fs_log(FS_TR(app->lang, "GitHub: using the token of %s", "GitHub: se usa el token de %s"), FS_GITHUB_TOKEN_PATH);
        } else if (r == FS_TOKEN_BAD) {
            fs_log(FS_TR(app->lang, "GitHub: %s does not hold a token (one line, only the token); going on without it",
                         "GitHub: %s no contiene un token (una línea, solo el token); se sigue sin él"), FS_GITHUB_TOKEN_PATH);
        }
    }
    fs_net_set_github_token(token);
    memset(token, 0, sizeof(token));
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
    if (!fs_read_file_ex(FS_STATE_PATH, FS_STATE_FILE_MAX, &text, &len, &why)) {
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

static void work_tick(void *ctx)
{
    fs_app *app = ctx;
    if (app->check_active && app->check_net != NULL) {
        (void)app->check_net(app->check_ctx, 0, 0); /* a cancel stays in check_cancelled */
    } else if (app->busy_tick != NULL) {
        app->busy_tick(app->busy_ctx);
    }
}

/* Between the files of a long run: the screen shows `done` of `total`. False when the system has asked the app to close. */
static bool work_step(void *ctx, size_t done, size_t total)
{
    fs_app *app = ctx;
    app->work_done = (unsigned)done;
    app->work_total = (unsigned)total;
    work_tick(app);
    app->work_total = 0;
    return !aptShouldClose();
}

/* fs_extras_disk_state for a plan of many files: it only keeps the screen alive as well. `ctx` is the app. */
static bool disk_state_ticking(const char *path, bool want_hash, fs_extras_disk_info *info, void *ctx)
{
    if (want_hash) { /* once per file: the other looks are its folders and side files */
        work_tick(ctx);
    }
    return fs_extras_disk_state(path, want_hash, info, NULL);
}

void fs_app_work(fs_app *app, fs_work_fn job, void *arg)
{
    if ((app->check_active && app->check_net != NULL) || app->busy_tick != NULL) {
        fs_work_run(job, arg, work_tick, app);
    } else {
        job(arg);
    }
}

typedef struct {
    const void *data;
    size_t len;
    uint8_t *out;
} hash_job;

static void run_hash(void *arg)
{
    const hash_job *j = arg;
    fs_sha256(j->data, j->len, j->out);
}

void fs_app_hash(fs_app *app, const void *data, size_t len, uint8_t out[FS_SHA256_SIZE])
{
    fs_app_work(app, run_hash, &(hash_job){data, len, out});
}

typedef struct {
    const char *path;
    uint8_t sha256[FS_SHA256_SIZE];
    bool ok;
} file_hash_job;

static void run_file_hash(void *arg)
{
    file_hash_job *j = arg;
    j->ok = fs_file_sha256(j->path, j->sha256);
}

typedef struct {
    const char *body;
    fs_udb_t *udb;
} udb_parse_job;

static void run_udb_parse(void *arg)
{
    udb_parse_job *j = arg;
    j->udb = fs_udb_parse(j->body);
}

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
    load_github_token(app);
    char err[FS_MSG_MAX] = "";
    app->net_ready = fs_net_init(app->lang, err, sizeof(err));
    if (!app->net_ready) {
        say(app, true, "%s", err);
    }
}

static void free_udb(fs_app *app);
static void zip_job_free(fs_app *app);
static bool read_apps_text(fs_app *app, size_t extra, uint8_t **text, size_t *len);
static bool save_apps(fs_app *app, const char *out, size_t n);
static void reset_runtime(fs_app *app);
static void apply_self(fs_app *app, size_t i);

static void free_app_notes(fs_app *app)
{
    for (size_t i = 0; i < FS_APPS_MAX; i++) {
        fs_notes_free(&app->apps[i].notes);
    }
}

void fs_app_exit(fs_app *app)
{
    free_app_notes(app);
    for (size_t i = 0; i < sizeof(app->comps) / sizeof(app->comps[0]); i++) {
        fs_notes_free(&app->comps[i].notes);
    }
    free_udb(app);
    free(app->pick);
    app->pick = NULL;
    free(app->rel_json);
    app->rel_json = NULL;
    if (app->zjob != NULL) {
        zip_job_free(app);
    }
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
            udb_parse_job job = {(const char *)resp.body, NULL};
            fs_app_work(app, run_udb_parse, &job);
            app->udb = job.udb;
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
        /* a cancelled fetch leaves udb_state 2 / udb_error set; free_udb runs right after the check loops */
        if (!(app->check_active && app->check_cancelled)) { /* B aborted the download: not an error, nothing to log */
            log_check_error(app, name, err);
        }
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

/* What one check asks of a release: up to three asset patterns (the .3dsx, the .cia and the .zip of an app; NULL = not
 * asked) and where each answer goes. */
typedef struct {
    const char *pattern[3];
    fs_release_t *out[3];
    fs_github_result gr[3];
    fs_notes *notes; /* gets the notes of that release when a pattern matched; may be NULL */
} fetch_want;

/* The answer's body for every pattern asked. `pick` (may be NULL) also gets the files of each pattern that matched several. */
static void parse_all(const fs_app *app, const fs_source_t *src, const char *body, bool list, fetch_want *w, fs_pick_set *pick)
{
    for (int k = 0; k < 3; k++) {
        w->gr[k] = parse_one(app, src, body, list, w->pattern[k], w->out[k]);
        if (w->gr[k] == FS_GH_MANY_ASSETS && pick != NULL) {
            fs_asset_choices c;
            memset(&c, 0, sizeof(c));
            if (fs_release_list_matches(body, src, list, app->cfg.include_prereleases, w->pattern[k], &c) == FS_GH_OK) {
                fs_pick_set_add(pick, (fs_choice_kind)k, &c);
            }
        }
    }
}

static bool any_match(const fetch_want *w)
{
    return w->gr[0] == FS_GH_OK || w->gr[1] == FS_GH_OK || w->gr[2] == FS_GH_OK;
}

static void take_notes(fetch_want *w, fs_notes n)
{
    fs_notes_free(w->notes);
    *w->notes = n;
}

/* The same answer's notes. */
static void read_notes(const fs_app *app, const fs_source_t *src, const char *body, bool list, fetch_want *w)
{
    if (w->notes != NULL && any_match(w)) {
        take_notes(w, fs_release_notes(body, src, list, app->cfg.include_prereleases));
    }
}

/* The one request of a check, for Luma, GodMode9 and every app. GitHub: `list` asks for the last five
 * releases (prereleases, apps), otherwise only /releases/latest. The answer is read for up to three asset patterns
 * (the .3dsx, the .cia and the .zip of an app): w->gr[] says what each found, w->out[] has the release. FETCH_OK means the
 * site answered, not that the patterns were found. On failure `err` says why. */
static fetch_result fetch_releases(fs_app *app, const char *name, const fs_source_t *src, bool list, fetch_want *w, fs_pick_set *pick,
                                   char *err, size_t errlen)
{
    for (int k = 0; k < 3; k++) {
        w->gr[k] = FS_GH_NO_ASSET;
    }
    if (src->kind == FS_SRC_UDB) {
        if (!fetch_udb(app, src, name, app->check_active ? app->check_net : NULL, app->check_active ? app->check_ctx : NULL, err, errlen)) {
            return FETCH_FAIL;
        }
        for (int k = 0; k < 3; k++) {
            w->gr[k] = w->pattern[k] != NULL ? fs_udb_lookup(app->udb, src, w->pattern[k], w->out[k]) : FS_GH_NO_ASSET;
            if (w->gr[k] == FS_GH_MANY_ASSETS && pick != NULL) {
                fs_asset_choices c;
                memset(&c, 0, sizeof(c));
                if (fs_udb_list_matches(app->udb, src, w->pattern[k], &c) == FS_GH_OK) {
                    fs_pick_set_add(pick, (fs_choice_kind)k, &c);
                }
            }
        }
        if (w->notes != NULL && any_match(w)) {
            take_notes(w, fs_udb_notes(app->udb, src));
        }
        return FETCH_OK;
    }
    char url[300], neterr[200] = "";
    if (src->kind == FS_SRC_GITHUB && !list) {
        snprintf(url, sizeof(url), API_BASE "%s/releases/latest", src->path);
    } else if (!fs_source_api_url(src, url, sizeof(url))) {
        snprintf(err, errlen, "%s", FS_TR(app->lang, "Address too long.", "Dirección demasiado larga."));
        return FETCH_FAIL;
    }
    if (app->rel_json != NULL && strcmp(app->rel_url, url) == 0) { /* the picker just fetched this answer */
        parse_all(app, src, app->rel_json, list, w, NULL);
        read_notes(app, src, app->rel_json, list, w);
        return FETCH_OK;
    }
    fs_net_response resp;
#ifdef FIRMSYNC_FAKE_LUMA_RELEASE
    if (strcmp(name, "Luma3DS") == 0 || (strcmp(name, "GodMode9") == 0 && fake_gm9_on())) {
        if (!fake_get(strcmp(name, "Luma3DS") == 0 ? FAKE_LUMA_DIR : FAKE_GM9_DIR, "release.json", API_MAX, &resp)) {
            snprintf(err, errlen, "%s", "fake release.json missing");
            return FETCH_FAIL;
        }
        parse_all(app, src, (const char *)resp.body, list, w, NULL);
        read_notes(app, src, (const char *)resp.body, list, w);
        fs_net_free(&resp);
        return FETCH_OK;
    }
#endif
    if (!fs_net_get(url, src->kind == FS_SRC_GITHUB ? "application/vnd.github+json" : "application/json", false, API_MAX,
                    app->check_active ? app->check_net : NULL, app->check_active ? app->check_ctx : NULL, &resp, app->lang, neterr, sizeof(neterr))) {
        snprintf(err, errlen, "%s", neterr);
        if (!(app->check_active && app->check_cancelled)) { /* B aborted the request: not an error, nothing to log */
            log_check_error(app, name, neterr);
        }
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
    parse_all(app, src, (const char *)resp.body, list, w, pick);
    read_notes(app, src, (const char *)resp.body, list, w);
    if (pick != NULL && strlen(url) < sizeof(app->rel_url)) { /* kept for the re-check once the picker saved */
        free(app->rel_json);
        app->rel_json = malloc(resp.len + 1);
        if (app->rel_json != NULL) {
            memcpy(app->rel_json, resp.body, resp.len);
            app->rel_json[resp.len] = '\0';
            snprintf(app->rel_url, sizeof(app->rel_url), "%s", url);
        }
    }
    fs_net_free(&resp);
    return FETCH_OK;
}

/* The same for Luma, GodMode9: one pattern, anything but a match is an error. */
static fetch_result fetch_latest(fs_app *app, const char *name, const fs_source_t *src, const char *pattern, bool list,
                                 fs_release_t *out, fs_notes *notes, char *err, size_t errlen)
{
    fetch_want w = {{pattern, NULL, NULL}, {out, NULL, NULL}, {FS_GH_NO_ASSET, FS_GH_NO_ASSET, FS_GH_NO_ASSET}, notes};
    fetch_result r = fetch_releases(app, name, src, list, &w, NULL, err, errlen);
    if (r != FETCH_OK) {
        return r;
    }
    if (w.gr[0] != FS_GH_OK) {
        snprintf(err, errlen, "%s", fs_source_result_message(w.gr[0], src->kind, app->lang));
        log_check_error(app, name, err);
        return FETCH_FAIL;
    }
    return FETCH_OK;
}

/* What the last check said, before any download. */
static fs_comp_status checked_status(const fs_comp *c)
{
    bool newer = !c->latest.version_known || !c->have_sd || fs_version_compare(&c->latest.version, &c->sd) > 0;
    return newer ? FS_CS_UPDATE : FS_CS_UP_TO_DATE;
}

static fetch_result check_one(fs_app *app, fs_comp *c)
{
    c->checked = false;
    c->status = FS_CS_ERROR;
    fs_notes_free(&c->notes);
    fs_source_t gh = {FS_SRC_GITHUB, ""};
    snprintf(gh.path, sizeof(gh.path), "%s", c->repo);
    fetch_result r = fetch_latest(app, c->name, &gh, c->pattern, app->cfg.include_prereleases, &c->latest, &c->notes, c->error,
                                  sizeof(c->error));
    if (r != FETCH_OK) {
        return r;
    }
    c->checked = true;
    c->status = checked_status(c);
    if (c->status != FS_CS_UPDATE) {
        fs_notes_free(&c->notes); /* only read before an update */
    }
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
    memset(rt->sha256, 0, sizeof(rt->sha256));
    rt->installed_tag[0] = '\0';
    if (e->format == FS_APP_FMT_ZIP) {
        rt->present = false; /* a zip app has no file of its own to read */
        return;
    }
    rt->present = fs_file_exists(e->path);
    if (!rt->present) {
        return;
    }
    file_hash_job job = {.path = e->path};
    fs_app_work(app, run_file_hash, &job);
    if (job.ok) {
        memcpy(rt->sha256, job.sha256, sizeof(rt->sha256));
        const fs_app_record_t *rec = fs_state_find_app(&app->state, e->path);
        if (rec != NULL && fs_github_repo_equal(rec->repo, e->repo) && memcmp(rec->sha256, rt->sha256, FS_SHA256_SIZE) == 0) {
            snprintf(rt->installed_tag, sizeof(rt->installed_tag), "%s", rec->tag);
        }
    }
}

static bool files_there(fs_app *app, const char *const *paths, size_t n, bool *found)
{
    work_tick(app); /* the screen, once per folder */
    fs_files_in_folder(paths, n, found);
    for (size_t i = 0; i < n; i++) {
        if (!found[i]) {
            return false;
        }
    }
    return true;
}

/* A zip app's files as state.json knows them: how many, whether every one still has the hash FirmSync recorded, and the
 * release they came from (strings into app->state). */
static void zip_files_info(fs_app *app, const fs_app_entry_t *e, fs_zip_installed *in)
{
    in->nfiles = 0;
    in->files_intact = true;
    in->files_tag = "";
    in->files_updated = "";
    in->files_partial = fs_state_zip_partial(&app->state, e->name);
    /* Many files: only that they are there. Reading megabytes at each check would stop the screen for seconds, and an install reads
     * every one before it writes. */
    const bool hash = fs_state_zip_count(&app->state, e->name) <= FS_EXTRAS_MAX_FILES;
    static const char *run[FS_STATE_MAX_ZIPFILES]; /* files in a row of one folder; off the stack */
    static bool found[FS_STATE_MAX_ZIPFILES];
    size_t nrun = 0;
    for (size_t k = 0; k < app->state.nzip; k++) {
        const fs_zip_file_record_t *r = &app->state.zip[k];
        if (strcasecmp(r->app, e->name) != 0) {
            continue;
        }
        if (in->nfiles == 0) {
            in->files_tag = r->tag;
            in->files_updated = r->updated;
        }
        in->nfiles++;
        if (!hash) {
            const size_t dirlen = (size_t)(strrchr(r->path, '/') - r->path) + 1; /* a recorded path is a checked "sdmc:/..." */
            if (nrun > 0 && (strncmp(run[0], r->path, dirlen) != 0 || strchr(run[0] + dirlen, '/') != NULL)) {
                in->files_intact = files_there(app, run, nrun, found) && in->files_intact;
                nrun = 0;
            }
            run[nrun++] = r->path;
            continue;
        }
        fs_extras_disk_info d;
        if (!fs_extras_disk_state(r->path, true, &d, NULL) || !d.exists || d.is_dir || memcmp(d.sha256, r->sha256, FS_SHA256_SIZE) != 0) {
            in->files_intact = false;
        }
    }
    if (nrun > 0) {
        in->files_intact = files_there(app, run, nrun, found) && in->files_intact;
    }
}

/* The head of a release's .cia: its first bytes, up to the end of the TMD, are enough for the title ID and version (an app
 * installed by FBI or Universal-Updater has no record of FirmSync's, and Universal-DB's `unique_ids` give no version). */
#define CIA_HEAD_FETCH_MAX (64u * 1024u)

typedef struct {
    uint8_t *buf;
    size_t len;
    uint64_t total; /* Content-Length, as curl reports it: the file length when the source gives no size */
    fs_net_progress next; /* the check's own callback, so the screen lives and B works here too; NULL = none */
    void *next_ctx;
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
    cia_head_sink *s = ctx;
    if (total > s->total) {
        s->total = total;
    }
    return s->next == NULL || s->next(s->next_ctx, done, total);
}

/* Keeps what a release's CIA is (`lc->asset_name`: its .cia, or the zip it comes in) in state.json, saved by save_cia_heads. */
static void remember_cia_head(fs_app *app, const fs_app_entry_t *e, const fs_release_t *lc, uint64_t title_id, uint16_t title_version)
{
    const fs_cia_head_record_t *c = fs_state_find_cia_head(&app->state, e->repo, lc->asset_name, lc->tag, lc->updated);
    if (!app->state_ok || (c != NULL && c->title_id == title_id && c->title_version == title_version)) {
        return;
    }
    fs_state_prune_cia_heads(&app->state, &app->cfg);
    if (fs_state_set_cia_head(&app->state, e->repo, lc->asset_name, lc->tag, lc->updated, title_id, title_version)) {
        app->cia_heads_dirty = true;
    }
}

/* So that the next check does not fetch them again (a dry run keeps them in memory). */
static void save_cia_heads(fs_app *app)
{
    char serr[FS_MSG_MAX];
    if (!app->cia_heads_dirty || app->cfg.dry_run) {
        return;
    }
    if (!save_state(app, serr, sizeof(serr))) {
        fs_log(FS_TR(app->lang, "The .cia headers read were not saved to state.json: %s", "Las cabeceras de .cia leídas no se guardaron en state.json: %s"), serr);
    }
    app->cia_heads_dirty = false;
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
    cia_head_sink s = {.buf = malloc(CIA_HEAD_FETCH_MAX)};
    if (app->check_active) {
        s.next = app->check_net;
        s.next_ctx = app->check_ctx;
    }
    if (s.buf == NULL) {
        fs_log(FS_TR(app->lang, "%s: no memory to read the .cia header", "%s: sin memoria para leer la cabecera del .cia"), e->name);
        return h;
    }
    char err[FS_MSG_MAX];
    size_t got = 0;
    bool done = fs_net_download(lc->asset_url, fs_asset_size_cap(lc->asset_name), cia_head_progress, &s, cia_head_chunk, &s, &got, app->lang, err,
                                sizeof(err));
    uint64_t file_len = fs_cia_head_file_len(lc->has_size, lc->asset_size, s.total, done, s.len);
    if (!done && app->check_active && app->check_cancelled) {
        /* B: not an error, nothing to log */
    } else if (!done && s.len < CIA_HEAD_FETCH_MAX) {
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
        remember_cia_head(app, e, lc, h.title_id, h.title_version);
    }
    free(s.buf);
    return h;
}

/* The head of the CIA inside the zip in memory. `*no_cia` when the zip is readable and has none. */
static bool zip_cia_head(const uint8_t *zip, size_t len, fs_cia_head *h, bool *no_cia, fs_lang lang, char *err, size_t errlen)
{
    fs_zip_listing list;
    if (!fs_zip_list(zip, len, &list, lang, err, errlen)) {
        return false;
    }
    fs_zipapp_list *zl = calloc(1, sizeof(*zl));
    cia_head_sink s = {.buf = malloc(CIA_HEAD_FETCH_MAX)};
    fs_zip_cursor *cur = fs_zip_cursor_open(zip, len);
    bool ok = false;
    if (zl == NULL || s.buf == NULL || cur == NULL) {
        snprintf(err, errlen, "%s", FS_TR(lang, "out of memory.", "sin memoria."));
    } else {
        fs_zipapp_result zr = fs_zipapp_list_build(list.entries, list.n, "", zl); /* the install's own rules */
        if (zr != FS_ZIPAPP_OK) {
            snprintf(err, errlen, "%s", fs_zipapp_result_message(zr, lang));
        } else if (zl->cia_index < 0) {
            *no_cia = ok = true;
        } else {
            uint32_t size = list.entries[zl->cia_index].size;
            /* the sink stops it after the head: only the bytes it holds count */
            (void)fs_zip_cursor_stream(cur, (size_t)zl->cia_index, size, FS_ZIPAPP_MAX_CIA, cia_head_chunk, &s, lang, err, errlen);
            ok = fs_cia_head_from_bytes(s.buf, s.len, size, h);
            if (!ok) {
                snprintf(err, errlen, "%s", FS_TR(lang, "its .cia has no valid header.", "su .cia no tiene una cabecera válida."));
            }
        }
    }
    fs_zip_cursor_close(cur);
    free(s.buf);
    free(zl);
    fs_zip_free_listing(&list);
    return ok;
}

/* cia_head_of for a zip app: the cached head, else (when `fetch`) the zip is downloaded to memory, checked and read; nothing is
 * written to the SD. An asset download is not a request of the site's API. */
static fs_cia_head zip_head_of(fs_app *app, int i, const fs_release_t *lz, bool fetch)
{
    const fs_app_entry_t *e = &app->cfg.apps[i];
    fs_app_rt *rt = &app->apps[i];
    fs_cia_head h = {false, 0, 0};
    const fs_cia_head_record_t *c = fs_state_find_cia_head(&app->state, e->repo, lz->asset_name, lz->tag, lz->updated);
    if (c != NULL) {
        return (fs_cia_head){true, c->title_id, c->title_version};
    }
    if (!fetch || strcmp(rt->zip_no_cia_tag, lz->tag) == 0 || !fs_source_download_url_ok(&e->source, lz->asset_url)) {
        return h;
    }
    char err[FS_MSG_MAX] = "";
    fs_net_response resp;
    if (!fs_net_get(lz->asset_url, NULL, false, FS_ZIP_HEAD_MAX, app->check_active ? app->check_net : NULL,
                    app->check_active ? app->check_ctx : NULL, &resp, app->lang, err, sizeof(err))) {
        if (!(app->check_active && app->check_cancelled)) {
            fs_log(FS_TR(app->lang, "%s: could not read the .cia inside the zip: %s", "%s: no se pudo leer el .cia de dentro del zip: %s"), e->name, err);
        }
        return h;
    }
    uint8_t digest[FS_SHA256_SIZE];
    fs_app_hash(app, resp.body, resp.len, digest);
    bool no_cia = false, ok = false;
    if (resp.status != 200) {
        snprintf(err, sizeof(err), "HTTP %ld", resp.status);
    } else if (resp.len != lz->asset_size || (lz->has_digest && memcmp(digest, lz->asset_sha256, FS_SHA256_SIZE) != 0)) {
        snprintf(err, sizeof(err), "%s", FS_TR(app->lang, "the download does not match what the site states.", "la descarga no coincide con lo que indica el sitio."));
    } else {
        ok = zip_cia_head(resp.body, resp.len, &h, &no_cia, app->lang, err, sizeof(err));
    }
    fs_net_free(&resp);
    if (!ok) {
        fs_log(FS_TR(app->lang, "%s: could not read the .cia inside the zip: %s", "%s: no se pudo leer el .cia de dentro del zip: %s"), e->name, err);
    } else if (no_cia) {
        snprintf(rt->zip_no_cia_tag, sizeof(rt->zip_no_cia_tag), "%s", lz->tag);
    } else {
        char hex[17];
        fs_cia_title_hex(h.title_id, hex);
        fs_log(FS_TR(app->lang, "%s: the .cia in the zip of %s is title %s, version %u", "%s: el .cia del zip de %s es el título %s, versión %u"), e->name, lz->tag, hex,
               (unsigned)h.title_version);
        remember_cia_head(app, e, lz, h.title_id, h.title_version);
    }
    return h;
}

/* Sets the status of zip app `i` from its records, AM and the head of the CIA in the release's zip (`fetch`: download the zip
 * when that head is needed and not cached). */
static void zip_set_status(fs_app *app, int i, bool fetch)
{
    const fs_app_entry_t *e = &app->cfg.apps[i];
    fs_app_rt *rt = &app->apps[i];
    const fs_release_t *lz = &rt->latest;
    const size_t sections = fs_apps_cia_sections(&app->cfg, e->repo);
    const fs_cia_record_t *rec = fs_state_find_cia_for(&app->state, e->repo, e->zip_asset, sections == 1);
    uint64_t id = fs_cia_status_title(rec, lz, NULL);
    fs_am_title am = {false, false, 0};
    if (id != 0) {
        am = fs_am_query_title(id);
    }
    fs_zip_installed in = {rec, &am, 0, true, "", "", false, NULL};
    zip_files_info(app, e, &in);
    fs_cia_head head = zip_head_of(app, i, lz, fetch && fs_zip_head_wanted(e, rec, &am, in.nfiles, sections, lz));
    in.head = &head;
    uint64_t hid = fs_cia_status_title(rec, lz, &head);
    if (hid != id && hid != 0) {
        id = hid;
        am = fs_am_query_title(id);
    }
    rt->cia_title = id;
    const char *tag = "";
    rt->status = fs_zip_status_of(e, &in, lz, &tag);
    snprintf(rt->installed_tag, sizeof(rt->installed_tag), "%s", tag);
}

static fetch_result check_app_release(fs_app *app, int i)
{
    const fs_app_entry_t *e = &app->cfg.apps[i];
    fs_app_rt *rt = &app->apps[i];
    if (rt->blocked) {
        return FETCH_OK; /* never offered: nothing to ask GitHub */
    }
    rt->checked = false;
    rt->failed = true;
    rt->has_3dsx = rt->has_cia = rt->has_zip = rt->needs_pick = false;
    bool want3 = e->format == FS_APP_FMT_3DSX || e->format == FS_APP_FMT_BOTH, wantc = e->format == FS_APP_FMT_CIA || e->format == FS_APP_FMT_BOTH,
         wantz = e->format == FS_APP_FMT_ZIP;
    fs_release_t l3, lc, lz;
    memset(&l3, 0, sizeof(l3));
    memset(&lc, 0, sizeof(lc));
    memset(&lz, 0, sizeof(lz));
    fetch_want w = {{want3 ? e->asset : NULL, wantc ? e->cia_asset : NULL, wantz ? e->zip_asset : NULL},
                    {&l3, &lc, &lz},
                    {FS_GH_NO_ASSET, FS_GH_NO_ASSET, FS_GH_NO_ASSET}, &rt->notes};
    fetch_result r = fetch_releases(app, e->name, &e->source, true, &w, NULL, rt->error, sizeof(rt->error));
    if (r != FETCH_OK) {
        return r;
    }
    const fs_github_result *g = w.gr;
    /* Several files for a pattern: never pick one. The app waits for the user (or an exact name in apps.ini). */
    for (int k = 0; k < 3; k++) {
        if (w.pattern[k] != NULL && fs_pick_decide(g[k], true) == FS_PICK_ASK) {
            rt->needs_pick = true;
        }
    }
    if (rt->needs_pick) {
        snprintf(rt->error, sizeof(rt->error), "%s", fs_pick_needed_message(app->lang));
        fs_log(FS_TR(app->lang, "%s: the release has several matching files; choose one (X on the app) or name it in apps.ini", "%s: la versión tiene varios archivos que coinciden; elige uno (X sobre la app) o ponlo en apps.ini"), e->name);
        return FETCH_FAIL;
    }
    if (wantz) {
        if (g[2] != FS_GH_OK) {
            snprintf(rt->error, sizeof(rt->error), "%s", fs_source_result_message(g[2], e->source.kind, app->lang));
            log_check_error(app, e->name, rt->error);
            return FETCH_FAIL;
        }
        rt->has_zip = true;
        rt->latest = rt->latest_cia = lz; /* a zip's CIA is recorded as that release (install_cia reads latest_cia) */
        rt->present = false;
        zip_set_status(app, i, true);
        if (app->check_active && app->check_cancelled) { /* B during the zip's download: not checked */
            snprintf(rt->error, sizeof(rt->error), "%s", FS_TR(app->lang, "Cancelled.", "Cancelado."));
            return FETCH_FAIL;
        }
        rt->checked = true;
        rt->failed = false;
        rt->error[0] = '\0';
        fs_log(FS_TR(app->lang, "%s: latest %s, %s (.zip)", "%s: última %s, %s (.zip)"), e->name, rt->latest.tag, fs_app_status_message(rt->status, app->lang));
        return FETCH_OK;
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
        const fs_cia_record_t *rec = fs_state_find_cia_for(&app->state, e->repo, e->cia_asset, fs_apps_cia_sections(&app->cfg, e->repo) == 1);
        uint64_t id = fs_cia_status_title(rec, &lc, NULL);
        fs_am_title am = {false, false, 0};
        if (id != 0) {
            am = fs_am_query_title(id);
        }
        fs_cia_head head = {false, 0, 0};
        if (fs_cia_head_wanted(rec, &am)) {
            head = cia_head_of(app, e, &lc);
            if (app->check_active && app->check_cancelled) { /* B: not checked, as when the release query is cancelled */
                snprintf(rt->error, sizeof(rt->error), "%s", FS_TR(app->lang, "Cancelled.", "Cancelado."));
                return FETCH_FAIL;
            }
            uint64_t hid = fs_cia_status_title(rec, &lc, &head);
            if (hid != id && hid != 0) { /* no record: the head's ID is the one to ask AM about */
                id = hid;
                am = fs_am_query_title(id);
            }
        }
        pc.status = fs_cia_status_of(e, rec, &lc, &head, &am, &tagc);
        rt->cia_title = id;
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

static fetch_result check_app(fs_app *app, int i)
{
    fs_app_rt *rt = &app->apps[i];
    fs_notes_free(&rt->notes); /* never the last check's text */
    fetch_result r = check_app_release(app, i);
    if (!rt->checked || (rt->status != FS_APP_UPDATE && rt->status != FS_APP_UNKNOWN_VERSION)) {
        fs_notes_free(&rt->notes); /* only read before an update */
    }
    return r;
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

/* One step of fs_app_check: false when the hook says cancel (check_cancelled is set). */
static bool check_step_ok(fs_app *app, int done, int total, const char *name)
{
    if (app->check_step != NULL && !app->check_step(app->check_ctx, done + 1, total, name)) {
        app->check_cancelled = true;
    }
    return !app->check_cancelled;
}

/* A cancelled check leaves no half answers: the item in flight and every one not reached show "Not checked" (no failure,
 * no error). The first `done` enabled items, in check order, finished and keep their result. */
static void cancel_reset(fs_app *app, int done)
{
    int n = 0;
    for (int i = 0; i < 2; i++) {
        if (!app->comps[i].enabled) {
            continue;
        }
        if (n++ >= done) {
            app->comps[i].checked = false;
            app->comps[i].status = FS_CS_UNKNOWN;
            app->comps[i].error[0] = '\0';
        }
    }
    for (size_t i = 0; i < app->cfg.napps; i++) {
        if (!app->cfg.apps[i].enabled) {
            continue;
        }
        if (n++ >= done) {
            app->apps[i].checked = false;
            app->apps[i].failed = false;
            app->apps[i].error[0] = '\0';
        }
    }
    app->self.attempted = false;
    app->self.checked = false;
    app->self.error[0] = '\0';
}

static void check_all(fs_app *app)
{
    if (!app->cfg_ok || !app->net_ready) {
        say(app, true, "%s", app->cfg_ok ? FS_TR(app->lang, "The network is not available. Turn Wi-Fi on and try again.", "La red no está disponible. Activa el Wi-Fi e inténtalo de nuevo.") : app->cfg_error);
        return;
    }
    /* Once a site says "rate limited", its other requests would only fail the same way; the other sites go on. */
    bool limited[4] = {false, false, false, false};
    char limit_msg[4][200] = {"", "", "", ""};
    int comps_enabled = 0, apps_enabled = 0;
    for (int i = 0; i < 2; i++) {
        comps_enabled += app->comps[i].enabled;
    }
    for (size_t i = 0; i < app->cfg.napps; i++) {
        apps_enabled += app->cfg.apps[i].enabled;
    }
    const int total = fs_check_total(comps_enabled, apps_enabled, false); /* FirmSync itself is checked at start-up, not here */
    int done = 0; /* announced steps finished so far */
    app->check_cancelled = false;
    free_udb(app);
    for (int i = 0; i < 2; i++) {
        if (!app->comps[i].enabled) {
            continue;
        }
        if (limited[FS_SRC_GITHUB]) {
            done++; /* keeps today's behaviour: the second component is not asked after a rate limit */
            continue;
        }
        if (!check_step_ok(app, done, total, app->comps[i].name)) {
            break;
        }
        if (check_one(app, &app->comps[i]) == FETCH_RATE_LIMITED && !app->check_cancelled) {
            limited[FS_SRC_GITHUB] = true;
            snprintf(limit_msg[FS_SRC_GITHUB], sizeof(limit_msg[0]), "%s", app->comps[i].error);
        }
        if (app->check_cancelled) {
            break;
        }
        done++;
    }
    for (size_t i = 0; i < app->cfg.napps && !app->check_cancelled; i++) {
        if (!app->cfg.apps[i].enabled) {
            continue;
        }
        if (!check_step_ok(app, done, total, app->cfg.apps[i].name)) {
            break;
        }
        fs_source_kind kind = app->cfg.apps[i].source.kind;
        fs_app_rt *rt = &app->apps[i];
        if (limited[kind]) {
            rt->checked = false;
            rt->failed = true;
            snprintf(rt->error, sizeof(rt->error), "%s", limit_msg[kind]);
        } else if (check_app(app, (int)i) == FETCH_RATE_LIMITED && !app->check_cancelled) {
            limited[kind] = true;
            snprintf(limit_msg[kind], sizeof(limit_msg[0]), "%s", rt->error);
        }
        if (app->check_cancelled) {
            break;
        }
        done++;
    }
    free_udb(app);
    save_cia_heads(app);
    if (app->check_cancelled) {
        cancel_reset(app, done);
        char summary[200];
        fs_check_cancel_summary(app->lang, done, total, summary, sizeof(summary));
        say(app, false, "%s", summary);
        return;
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
        errors += rt->failed && !rt->blocked && !rt->needs_pick; /* waiting for a choice is not an error */
    }
    if (answered) {
        app->last_check = time(NULL);
    }
    if (errors > 0) {
        say(app, true, "%s", FS_TR(app->lang, "Could not check everything: see the log.", "No se pudo comprobar todo: mira el registro."));
    } else if (updates > 0) {
        if (updates == 1) {
            say(app, false, "%s", FS_TR(app->lang, "1 update available.", "Hay 1 actualización disponible."));
        } else {
            say(app, false, FS_TR(app->lang, "%d updates available.", "Hay %d actualizaciones disponibles."), updates);
        }
    } else {
        say(app, false, "%s", FS_TR(app->lang, "Everything is up to date.", "Todo está al día."));
    }
}

void fs_app_token_note(fs_app *app)
{
    if (fs_net_github_token_refused() && !app->token_bad) {
        app->token_bad = true;
        fs_log(FS_TR(app->lang, "GitHub does not accept the token of %s (expired or revoked?); going on without it",
                     "GitHub no acepta el token de %s (¿caducado o revocado?); se sigue sin él"), FS_GITHUB_TOKEN_PATH);
    }
}

void fs_app_check(fs_app *app)
{
    app->check_cancelled = false;
    app->check_active = true; /* the hook fields are read only while this runs; one exit point */
    check_all(app);
    app->check_active = false;
    fs_app_token_note(app);
    if (app->token_bad && !app->check_cancelled && !app->message_is_error) {
        say(app, true, "%s", FS_TR(app->lang, "Checked, but the GitHub token does not work: see the log.", "Comprobado, pero el token de GitHub no sirve: mira el registro."));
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
        if (resp.cancelled) { /* the user's choice, not an error: the button offers the same download again */
            c->status = checked_status(c);
            c->error[0] = '\0';
            say(app, false, "%s: %s", c->name, err);
            return false;
        }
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
    fs_app_hash(app, resp.body, resp.len, digest);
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
    fs_app_hash(app, resp.body, resp.len, digest);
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

/* The downloaded CIA in tmp and what belongs to it, but not a prepared zip (its files still wait for the CIA's result). */
static void cia_drop_file(fs_app *app, int i)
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

void fs_app_cia_discard(fs_app *app, int i)
{
    cia_drop_file(app, i);
    if (app->zjob != NULL && app->zjob_app == i) {
        zip_job_free(app);
    }
}

/* Is the CIA's title ID installed by another section of apps.ini, from another file? Then AM would replace that app. */
static bool title_owner_refused(fs_app *app, int i, uint64_t title_id, char *msg, size_t n)
{
    int owner = fs_apps_title_owner(&app->cfg, &app->state, (size_t)i, title_id);
    if (owner < 0) {
        return false;
    }
    char hex[17];
    fs_cia_title_hex(title_id, hex);
    snprintf(msg, n, FS_TR(app->lang, "title %s is already installed by [%s] from another file of this release; installing this one would replace that app.",
                           "el título %s ya lo instaló [%s] desde otro archivo de esta versión; instalar este reemplazaría esa app."),
             hex, app->cfg.apps[owner].name);
    return true;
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
    if (why == NULL && title_owner_refused(app, i, info.title_id, err, sizeof(err))) {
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
static part_result install_cia(fs_app *app, int i, bool reinstall, bool whole_file_digest, bool *recorded, char *note, size_t notelen)
{
    const fs_app_entry_t *e = &app->cfg.apps[i];
    fs_app_rt *rt = &app->apps[i];
    char err[FS_MSG_MAX] = "";
    *recorded = true;
    /* an app is never a self-update; the whole-file digest is checked when its source published one */
    if (title_owner_refused(app, i, rt->cia_title_id, err, sizeof(err))) { /* once more, right before AM */
        cia_drop_file(app, i);
        app_fail(app, e, err);
        return PART_FAILED;
    }
    fs_cia_install_req req = {rt->cia_path, app->cfg.dry_run, reinstall, app->lang, false, whole_file_digest && rt->latest.has_digest ? rt->latest.asset_sha256 : NULL};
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
        if (e->format == FS_APP_FMT_ZIP) { /* its CIA is not kept (install_zip) */
            snprintf(msg, sizeof(msg), FS_TR(app->lang, "the old copy was removed and the install failed (%s). Press X again to download and install it.",
                                             "se quitó la copia anterior y la instalación falló (%s). Pulsa X otra vez para descargarla e instalarla."), err);
        } else {
            snprintf(msg, sizeof(msg), FS_TR(app->lang, "the old copy was removed and the install failed (%s). Press X again to retry from the kept file.",
                                             "se quitó la copia anterior y la instalación falló (%s). Pulsa X otra vez para reintentar desde el archivo guardado."), err);
        }
        fs_log("%s: %s", e->name, msg);
        app_fail(app, e, msg);
        return PART_FAILED;
    }
    cia_drop_file(app, i);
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
    } else if (!fs_state_set_cia_for(&app->state, res.title_id, res.title_version, e->repo, rt->latest_cia.tag, rt->latest_cia.updated,
                                     fs_app_pinned_pattern(e))) {
        snprintf(err, sizeof(err), "%s", FS_TR(app->lang, "no room for the record in state.json.", "no hay sitio para el registro en state.json."));
        *recorded = false;
    } else {
        if (!fs_state_set_cia_asset(&app->state, res.title_id, rt->latest_cia.asset_name)) {
            fs_log(FS_TR(app->lang, "%s: could not record which file the CIA came from", "%s: no se pudo anotar de qué archivo vino el CIA"), e->name);
        }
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
    /* Kept settings belong to the settings sync, never to the extras plan. */
    if (fs_keep_filter_scan(e, scan) > 0 && scan->n == 0) {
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

/* ===== zip apps (format = zip): docs/superpowers/specs/2026-12-10-zip-apps-design.md ================================== */

/* A downloaded zip, listed and planned. Nothing of it is on the SD yet except the CIA in tmp/; the files are unpacked one
 * at a time when they are written. */
struct fs_zip_job {
    fs_net_response resp; /* the zip itself, in memory (FS_ASSET_MAX_SIZE at most) */
    fs_zipapp_list zl;
    fs_extras_scan scan;
    fs_extras_plan plan;
    bool has_cia;
    unsigned nidentical;
    unsigned nrecord; /* items state.json will record */
    fs_zip_cursor *cur; /* where the next entry is read from: one pass for the hashes and the CIA, one for the writes */
};

typedef struct {
    fs_sha256_ctx c;
} zip_sha_sink;

static bool zip_sha_write(void *ctx, const uint8_t *data, size_t n)
{
    fs_sha256_update(&((zip_sha_sink *)ctx)->c, data, n);
    return true;
}

typedef struct {
    fs_chunk_writer *w;
    bool failed;
} zip_chunk_sink;

static bool zip_chunk_write(void *ctx, const uint8_t *data, size_t n)
{
    zip_chunk_sink *s = ctx;
    s->failed = !fs_chunk_write(s->w, data, n);
    return !s->failed;
}

typedef struct {
    uint8_t *buf;
    size_t got, cap;
} zip_buf_sink;

static bool zip_buf_write(void *ctx, const uint8_t *data, size_t n)
{
    zip_buf_sink *s = ctx;
    if (n > s->cap - s->got) {
        return false;
    }
    memcpy(s->buf + s->got, data, n);
    s->got += n;
    return true;
}

static void zip_job_free(fs_app *app)
{
    if (app->zjob != NULL) {
        fs_zip_cursor_close(app->zjob->cur);
        fs_net_free(&app->zjob->resp);
        free(app->zjob);
    }
    app->zjob = NULL;
    app->zjob_app = -1;
}

bool fs_app_zip_offered(const fs_app *app, int i)
{
    return fs_app_install_offered(app, i) && app->apps[i].has_zip;
}

bool fs_app_zip_ready(const fs_app *app, int i)
{
    return app->zjob != NULL && app->zjob_app == i;
}

/* What FirmSync last wrote at `dest`, for the plan (only this section's own record counts). */
static const uint8_t *zip_prev_hash(const char *dest, void *ctx)
{
    const fs_app *app = ctx;
    const fs_zip_file_record_t *r = fs_state_find_zip_file(&app->state, dest);
    return r != NULL && strcasecmp(r->app, app->cfg.apps[app->zjob_app].name) == 0 ? r->sha256 : NULL;
}

static const char *base_of(const char *path)
{
    const char *b = strrchr(path, '/');
    return b != NULL ? b + 1 : path;
}

/* A zip file that is a kept setting stays with the settings sync unless neither side has it yet: it is dropped from the scan,
 * so the zip plan never writes or records it. The zip's own bytes are still read by name when a plan item asks for them. */
static void zip_keep_filter(fs_app *app, const fs_app_entry_t *e, struct fs_zip_job *job)
{
    if (e->nkeep == 0) {
        return;
    }
    size_t out = 0;
    for (size_t k = 0; k < job->scan.n; k++) {
        const char *rel = job->scan.files[k].rel;
        char sd[FS_PATH_MAX + 8], ex[FS_PATH_MAX + 64];
        bool fit = snprintf(sd, sizeof(sd), "sdmc:/%s", rel) < (int)sizeof(sd) &&
                   snprintf(ex, sizeof(ex), FS_EXTRAS_DIR "/%s/%s", e->name, rel) < (int)sizeof(ex);
        bool skip = fit && fs_keep_zip_skips(e, rel, fs_file_exists(sd), fs_file_exists(ex));
        if (skip) {
            fs_log(FS_TR(app->lang, "keep %s: zip file left to the settings sync %s", "keep %s: archivo del zip dejado a la sincronización de ajustes %s"), e->name, rel);
            continue;
        }
        if (out != k) {
            job->scan.files[out] = job->scan.files[k];
        }
        out++;
    }
    for (size_t k = out; k < job->scan.n; k++) {
        memset(&job->scan.files[k], 0, sizeof(job->scan.files[k]));
    }
    job->scan.n = out;
}

/* The payload is held whole for once: it must be a valid FIRM before anything is planned or asked (the safe write checks it again). */
static bool zip_payload_hash(struct fs_zip_job *job, size_t kf, uint32_t size, zip_sha_sink *ss, fs_lang lang, fs_fail_kind *fail, char *err, size_t errlen)
{
    zip_buf_sink b = {malloc(size > 0 ? size : 1), 0, size};
    if (b.buf == NULL) {
        *fail = FS_FAIL_MEMORY;
        snprintf(err, errlen, "%s", FS_TR(lang, "Out of memory to unpack.", "Sin memoria para descomprimir."));
        return false;
    }
    bool ok = fs_zip_cursor_stream(job->cur, job->zl.file_index[kf], size, FS_ZIPAPP_MAX_FILE_BYTES, zip_buf_write, &b, lang, err, errlen);
    if (ok) {
        int section = -1;
        fs_firm_result fr = fs_firm_validate(b.buf, b.got, &section);
        ok = fr == FS_FIRM_OK;
        if (!ok) {
            snprintf(err, errlen, FS_TR(lang, "%s is not a valid FIRM: %s", "%s no es un FIRM válido: %s"), job->zl.rel[kf], fs_firm_result_message(fr, lang));
        }
        fs_sha256_update(&ss->c, b.buf, b.got);
    }
    free(b.buf);
    return ok;
}

bool fs_app_prepare_zip(fs_app *app, int i, fs_net_progress progress, void *ctx)
{
    if (i < 0 || (size_t)i >= app->cfg.napps) {
        return false;
    }
    app->fail_kind = FS_FAIL_NONE;
    const fs_app_entry_t *e = &app->cfg.apps[i];
    fs_app_rt *rt = &app->apps[i];
    const fs_release_t *zr = &rt->latest;
    char err[FS_MSG_MAX] = "";
    fs_app_cia_discard(app, i);
    zip_job_free(app);
    if (e->format != FS_APP_FMT_ZIP || !rt->has_zip || !rt->checked) {
        return app_fail(app, e, FS_TR(app->lang, "there is no zip to install.", "no hay ningún zip que instalar."));
    }
    if (!fs_source_download_url_ok(&e->source, zr->asset_url)) {
        return app_fail(app, e, FS_TR(app->lang, "the download address is not allowed for this source.", "la dirección de descarga no está permitida para esta fuente."));
    }
    struct fs_zip_job *job = calloc(1, sizeof(*job));
    if (job == NULL) {
        return app_fail_k(app, e, FS_FAIL_MEMORY, FS_TR(app->lang, "out of memory.", "sin memoria."));
    }
    if (!fs_net_get(zr->asset_url, NULL, false, FS_ASSET_MAX_SIZE, progress, ctx, &job->resp, app->lang, err, sizeof(err))) {
        free(job);
        return app_fail_k(app, e, FS_FAIL_NETWORK, err);
    }
    const char *why = NULL;
    uint8_t digest[FS_SHA256_SIZE];
    fs_app_hash(app, job->resp.body, job->resp.len, digest);
    if (job->resp.status != 200) {
        snprintf(err, sizeof(err), FS_TR(app->lang, "the download answered HTTP %ld.", "la descarga respondió HTTP %ld."), job->resp.status);
        why = err;
    } else if (zr->has_size && job->resp.len != zr->asset_size) {
        why = FS_TR(app->lang, "the downloaded size does not match the one the site states.", "el tamaño descargado no coincide con el que indica el sitio.");
    } else if (zr->has_digest && memcmp(digest, zr->asset_sha256, FS_SHA256_SIZE) != 0) {
        why = FS_TR(app->lang, "the downloaded SHA-256 does not match GitHub's.", "el SHA-256 descargado no coincide con el de GitHub.");
    }
    if (why != NULL) {
        long status = job->resp.status;
        fs_net_free(&job->resp);
        free(job);
        return app_fail_k(app, e, status == 403 || status == 429 ? FS_FAIL_RATE : FS_FAIL_APP, why);
    }
    app->zjob = job;
    app->zjob_app = i;

    /* The entry list: every name checked before a byte is unpacked. */
    fs_zip_listing list;
    if (!fs_zip_list(job->resp.body, job->resp.len, &list, app->lang, err, sizeof(err))) {
        zip_job_free(app);
        return app_fail(app, e, err);
    }
    fs_zipapp_result zres = fs_zipapp_list_build(list.entries, list.n, e->payload, &job->zl);
    if (zres == FS_ZIPAPP_OK && e->only_cia) {
        zres = fs_zipapp_only_cia(&job->zl);
        fs_log(FS_TR(app->lang, "%s: only_cia: %zu files of the archive are not installed", "%s: only_cia: %zu archivos del archivo descargado no se instalan"), e->name, job->zl.nleft_out);
    }
    if (zres != FS_ZIPAPP_OK) {
        fs_log("%s: %s %s", e->name, fs_zipapp_result_message(zres, app->lang), job->zl.detail);
        snprintf(err, sizeof(err), "%s", fs_zipapp_result_message(zres, app->lang));
        fs_zip_free_listing(&list);
        zip_job_free(app);
        return app_fail(app, e, err);
    }
    job->has_cia = job->zl.cia_index >= 0;
    job->cur = fs_zip_cursor_open(job->resp.body, job->resp.len);
    if (job->cur == NULL) {
        fs_zip_free_listing(&list);
        zip_job_free(app);
        return app_fail_k(app, e, FS_FAIL_MEMORY, FS_TR(app->lang, "out of memory.", "sin memoria."));
    }
    /* One pass over the entries, in order, in blocks: each file is hashed for the plan, the CIA goes straight to tmp/. Nothing
     * is ever held whole. */
    job->scan.n = job->zl.nfiles;
    char cia_path[FS_PATH_MAX] = "";
    uint32_t cia_size = job->has_cia ? list.entries[job->zl.cia_index].size : 0;
    fs_fail_kind fail = FS_FAIL_APP;
    size_t kf = 0;
    bool cia_done = !job->has_cia, pass_ok = true;
    while (pass_ok && (kf < job->zl.nfiles || !cia_done)) {
        (void)work_step(app, kf, job->zl.nfiles + 1);
        bool take_cia = !cia_done && (kf >= job->zl.nfiles || (size_t)job->zl.cia_index < job->zl.file_index[kf]);
        if (take_cia) {
            snprintf(cia_path, sizeof(cia_path), FS_TMP_DIR "/app-zip-%d.cia", i);
            zip_chunk_sink cs = {fs_chunk_open(cia_path, app->lang, err, sizeof(err)), false};
            if (cs.w == NULL) {
                fail = FS_FAIL_SD;
                pass_ok = false;
                cia_path[0] = '\0';
                break;
            }
            pass_ok = fs_zip_cursor_stream(job->cur, (size_t)job->zl.cia_index, cia_size, FS_ZIPAPP_MAX_CIA, zip_chunk_write, &cs, app->lang, err, sizeof(err));
            bool closed = fs_chunk_close(cs.w, pass_ok);
            if (cs.failed || (pass_ok && !closed)) {
                pass_ok = false;
                fail = FS_FAIL_SD;
                snprintf(err, sizeof(err), "%s", FS_TR(app->lang, "could not write the CIA to the SD card. Is it full or locked?", "no se pudo escribir el CIA en la tarjeta SD. ¿Está llena o bloqueada?"));
            }
            cia_done = true;
        } else {
            zip_sha_sink ss;
            fs_sha256_init(&ss.c);
            uint32_t size = list.entries[job->zl.file_index[kf]].size;
            if ((int)kf == job->zl.payload) {
                pass_ok = zip_payload_hash(job, kf, size, &ss, app->lang, &fail, err, sizeof(err));
            } else {
                pass_ok = fs_zip_cursor_stream(job->cur, job->zl.file_index[kf], size, FS_ZIPAPP_MAX_FILE_BYTES, zip_sha_write, &ss, app->lang, err, sizeof(err));
            }
            if (pass_ok) {
                memcpy(job->scan.files[kf].rel, job->zl.rel[kf], strlen(job->zl.rel[kf]) + 1); /* same size: FS_PATH_MAX == FS_EXTRAS_REL_MAX */
                job->scan.files[kf].size = size;
                job->scan.files[kf].payload = (int)kf == job->zl.payload;
                fs_sha256_final(&ss.c, job->scan.files[kf].sha256);
            }
            kf++;
        }
    }
    fs_zip_free_listing(&list);
    if (cia_path[0] != '\0') {
        snprintf(rt->cia_path, sizeof(rt->cia_path), "%s", cia_path); /* from here a failure removes the file: fs_app_cia_discard */
    }
    if (!pass_ok) {
        fs_app_cia_discard(app, i);
        return app_fail_k(app, e, fail, err);
    }
    zip_keep_filter(app, e, job);
    fs_extras_result pr = fs_extras_plan_build_ex(&app->cfg, &app->state, rt->status == FS_APP_NOT_INSTALLED, &job->scan, disk_state_ticking, app,
                                                  zip_prev_hash, app, app->lang, &job->plan);
    if (pr != FS_EXTRAS_OK) {
        fs_log("%s: %s", e->name, job->plan.detail);
        snprintf(err, sizeof(err), "%s", job->plan.error);
        fs_app_cia_discard(app, i);
        return app_fail(app, e, err);
    }
    /* A destination another section wrote is not taken over: no silent last-one-wins. */
    for (size_t k = 0; k < job->plan.n; k++) {
        const char *owner = NULL;
        if (fs_zipapp_dest_taken(&app->state, e->name, job->plan.items[k].dest, &owner)) {
            fs_log(FS_TR(app->lang, "%s: %s was written by [%s]; [%s] would take it over", "%s: %s lo escribió [%s]; [%s] se lo quedaría"), e->name, job->plan.items[k].dest, owner, e->name);
            snprintf(err, sizeof(err), FS_TR(app->lang, "%s belongs to [%s], another section of apps.ini; nothing is installed.", "%s es de [%s], otra sección de apps.ini; no se instala nada."),
                     job->plan.items[k].dest, owner);
            fs_app_cia_discard(app, i);
            return app_fail(app, e, err);
        }
    }
    /* state.json must have room for what will be recorded. */
    static const char *paths[FS_ZIPAPP_MAX_FILES]; /* off the stack */
    size_t np = 0;
    for (size_t k = 0; k < job->plan.n; k++) {
        if (job->plan.items[k].action == FS_EXTRA_NEW) {
            continue; /* the user's file stays where it is: not ours to record */
        }
        paths[np++] = job->plan.items[k].dest;
    }
    job->nrecord = (unsigned)np;
    if (app->state_ok && !fs_state_zip_fits(&app->state, paths, np)) {
        fs_app_cia_discard(app, i);
        return app_fail(app, e, FS_TR(app->lang, "state.json cannot record that many zip files (limit 1024 for all apps).", "state.json no puede anotar tantos archivos de zips (el límite es 1024 entre todas las apps)."));
    }
    for (size_t k = 0; k < job->plan.n; k++) {
        job->nidentical += job->plan.items[k].action == FS_EXTRA_SKIP;
    }
    /* The CIA written to tmp/ is validated like any other. */
    if (job->has_cia) {
        fs_cia_info info;
        if (!fs_cia_validate_file(rt->cia_path, app->lang, &info, err, sizeof(err)) || title_owner_refused(app, i, info.title_id, err, sizeof(err))) {
            fs_app_cia_discard(app, i);
            return app_fail(app, e, err);
        }
        rt->cia_ready = true;
        rt->cia_title_id = info.title_id;
        rt->cia_title_version = info.title_version;
        rt->cia_size = cia_size;
        remember_cia_head(app, e, zr, info.title_id, info.title_version); /* a zip too big for the check: known from now on */
    }
    if (job->zl.payload >= 0) {
        fs_log(FS_TR(app->lang, "%s: %s is a valid FIRM; %zu loose files of the archive are not installed", "%s: %s es un FIRM válido; %zu archivos sueltos del archivo descargado no se instalan"),
               e->name, job->zl.rel[job->zl.payload], job->zl.nleft_out);
    }
    char hex[17] = "-";
    if (job->has_cia) {
        fs_cia_title_hex(rt->cia_title_id, hex);
    }
    fs_log(FS_TR(app->lang, "%s %s: zip %s downloaded (%zu bytes), CIA %s title %s; files: %u new, %u replaced, %u as .new, %u identical; %s",
                 "%s %s: zip %s descargado (%zu bytes), CIA %s título %s; archivos: %u nuevos, %u reemplazados, %u como .new, %u idénticos; %s"),
           e->name, zr->tag, zr->asset_name, job->resp.len, job->has_cia ? "yes" : "no", hex, job->plan.writes, job->plan.replaced, job->plan.conflicts,
           job->nidentical,
           zr->has_digest ? FS_TR(app->lang, "SHA-256 from GitHub matches", "el SHA-256 de GitHub coincide")
           : zr->has_size ? FS_TR(app->lang, "size matches the site's", "el tamaño coincide con el del sitio")
                          : FS_TR(app->lang, "TLS only", "TLS solamente"));
    return true;
}

bool fs_app_zip_confirm_fill(const fs_app *app, int i, fs_ui_zip_confirm *c)
{
    if (!fs_app_zip_ready(app, i)) {
        return false;
    }
    const struct fs_zip_job *job = app->zjob;
    const fs_app_entry_t *e = &app->cfg.apps[i];
    const fs_app_rt *rt = &app->apps[i];
    memset(c, 0, sizeof(*c));
    c->update = rt->status != FS_APP_NOT_INSTALLED;
    c->name = e->name;
    c->tag = rt->latest.tag;
    c->site = fs_source_label(e->source.kind);
    c->integrity = rt->latest.has_digest ? FS_UI_INTEGRITY_SHA256 : rt->latest.has_size ? FS_UI_INTEGRITY_SIZE : FS_UI_INTEGRITY_TLS;
    c->sha256 = rt->latest.asset_sha256;
    c->has_cia = job->has_cia;
    c->title_id = rt->cia_title_id;
    c->title_version = rt->cia_title_version;
    c->cia_size = rt->cia_size;
    c->first_dest = "";
    c->payload = job->zl.payload >= 0 ? e->payload : NULL;
    for (size_t k = 0; k < job->plan.n; k++) {
        const fs_extra_item *it = &job->plan.items[k];
        switch (it->action) {
        case FS_EXTRA_WRITE:
            c->nwrite++;
            break;
        case FS_EXTRA_REPLACE:
            c->nreplace++;
            break;
        case FS_EXTRA_NEW:
            c->nconflict++;
            if (c->nconflict_names < 2) {
                c->conflict_names[c->nconflict_names++] = base_of(it->dest);
            }
            break;
        case FS_EXTRA_SKIP:
            c->nidentical++;
            break;
        }
        if (it->action != FS_EXTRA_SKIP && c->first_dest[0] == '\0') {
            c->first_dest = it->dest;
        }
    }
    return true;
}

/* The bytes of one planned file: its entry of the zip, read in order from the job's cursor. */
static bool zip_load(const fs_extra_item *it, uint8_t **data, size_t *len, fs_lang lang, char *err, size_t errlen, void *ctx)
{
    struct fs_zip_job *job = ctx;
    for (size_t k = 0; k < job->zl.nfiles; k++) {
        if (strcmp(job->zl.rel[k], it->dest + 6) == 0) { /* dest is sdmc:/<rel> */
            zip_buf_sink s = {malloc(it->size > 0 ? (size_t)it->size : 1), 0, (size_t)it->size};
            if (s.buf == NULL) {
                snprintf(err, errlen, "%s", FS_TR(lang, "Out of memory to unpack.", "Sin memoria para descomprimir."));
                return false;
            }
            if (!fs_zip_cursor_stream(job->cur, job->zl.file_index[k], (uint32_t)it->size, FS_ZIPAPP_MAX_FILE_BYTES, zip_buf_write, &s, lang, err, errlen)) {
                free(s.buf);
                return false;
            }
            *data = s.buf;
            *len = s.got;
            return true;
        }
    }
    snprintf(err, errlen, FS_TR(lang, "Zip: %s is not in the zip.", "Zip: %s no está en el zip."), it->dest);
    return false;
}

/* What FirmSync can vouch for after the writes: every file that is on the SD with the planned hash is recorded (also the
 * identical ones and, after a failure, the ones written before it: then without a tag, `complete` false), so a later update can replace it with a .bak. */
static bool zip_record(fs_app *app, int i, const struct fs_zip_job *job, bool complete, char *err, size_t errlen)
{
    const fs_app_entry_t *e = &app->cfg.apps[i];
    const fs_app_rt *rt = &app->apps[i];
    if (!app->state_ok) {
        save_state(app, err, errlen); /* says why */
        return false;
    }
    for (size_t k = 0; k < job->plan.n; k++) {
        const fs_extra_item *it = &job->plan.items[k];
        fs_extras_disk_info d;
        work_tick(app);
        if (it->action == FS_EXTRA_NEW || !fs_extras_disk_state(it->dest, true, &d, NULL) || !d.exists || d.is_dir ||
            memcmp(d.sha256, it->sha256, FS_SHA256_SIZE) != 0) {
            continue;
        }
        if (!fs_state_set_zip_file(&app->state, e->name, it->dest, it->sha256, complete ? rt->latest.tag : "", complete ? rt->latest.updated : "")) {
            snprintf(err, errlen, "%s", FS_TR(app->lang, "no room for the records in state.json.", "no hay sitio para los registros en state.json."));
            return false;
        }
    }
    if (complete) {
        static const char *paths[FS_ZIPAPP_MAX_FILES]; /* off the stack */
        for (size_t k = 0; k < job->plan.n; k++) {
            paths[k] = job->plan.items[k].dest;
        }
        fs_state_zip_complete(&app->state, e->name, rt->latest.tag, rt->latest.updated, paths, job->plan.n);
    }
    fs_state_prune_zip(&app->state, &app->cfg);
    return save_state(app, err, errlen);
}

/* Marks the install as started in state.json, on the SD before anything changes: whatever stops it (closing the app, a full card, the
 * power), the app is not "up to date" until one ends. *marked: the mark is this install's own, so zip_unmark may take it off.
 * With an unreadable state.json there is nothing to mark, and the install says at the end that it is not recorded. */
static bool zip_mark(fs_app *app, int i, bool *marked)
{
    const fs_app_entry_t *e = &app->cfg.apps[i];
    *marked = false;
    if (app->cfg.dry_run || !app->state_ok) {
        return true;
    }
    char err[FS_MSG_MAX];
    fs_state_prune_zip(&app->state, &app->cfg);
    const size_t had = app->state.nzip_pending;
    if (!fs_state_zip_begin(&app->state, e->name)) {
        return app_fail(app, e, FS_TR(app->lang, "no room for the record in state.json.", "no hay sitio para el registro en state.json."));
    }
    *marked = app->state.nzip_pending > had;
    if (*marked && !save_state(app, err, sizeof(err))) {
        fs_state_zip_cancel(&app->state, e->name);
        *marked = false;
        return app_fail_k(app, e, FS_FAIL_SD, err);
    }
    return true;
}

/* The install ended before it changed anything. */
static void zip_unmark(fs_app *app, int i, bool marked)
{
    char err[FS_MSG_MAX];
    if (!marked) {
        return;
    }
    fs_state_zip_cancel(&app->state, app->cfg.apps[i].name);
    if (!save_state(app, err, sizeof(err))) {
        fs_log("%s: %s", app->cfg.apps[i].name, err);
    }
}

/* After the CIA (or alone, for a zip without one): the files through the extras' apply. Adds a line to `notes`; false when
 * it failed. Sets *recorded to whether state.json took the records. */
static bool zip_apply_files(fs_app *app, int i, bool *recorded, char *notes, size_t cap)
{
    const fs_app_entry_t *e = &app->cfg.apps[i];
    const struct fs_zip_job *job = app->zjob;
    size_t n = strlen(notes);
    const char *sep = n > 0 ? "; " : "";
    char err[FS_MSG_MAX];
    *recorded = true;
    if (job->plan.n == 0) { /* only its CIA: still recorded, an earlier release may have left files or a half-done install */
        *recorded = app->cfg.dry_run || zip_record(app, i, job, true, err, sizeof(err));
        if (!*recorded) {
            snprintf(notes + n, cap - n, FS_TR(app->lang, "%snot recorded in state.json: %s", "%ssin anotar en state.json: %s"), sep, err);
        }
        return true;
    }
    fs_extras_apply_result r;
    bool ok = fs_extras_apply_from(&app->cfg, &app->state, e->name, &job->plan, app->cfg.dry_run, app->lang, zip_load, (void *)job, work_step, app, &r, err, sizeof(err));
    if (!app->cfg.dry_run) {
        char rerr[FS_MSG_MAX] = "";
        *recorded = zip_record(app, i, job, ok, rerr, sizeof(rerr));
        if (!*recorded && ok) {
            snprintf(err, sizeof(err), "%s", rerr);
        }
    }
    if (!ok) {
        fs_log("%s: %s (%u of %u files copied before the error)", e->name, err, r.written + r.replaced + r.conflicts, r.planned);
        snprintf(notes + n, cap - n,
                 FS_TR(app->lang, "%s%u of %u files copied before the error: %s (see the log)", "%s%u de %u archivos copiados antes del error: %s (mira el log)"), sep,
                 r.written + r.replaced + r.conflicts, r.planned, err);
        return false;
    }
    if (app->cfg.dry_run) {
        snprintf(notes + n, cap - n, FS_TR(app->lang, "%s%zu files checked, nothing written", "%s%zu archivos comprobados, no se escribió nada"), sep,
                 fs_extras_to_write(&job->plan));
        return true;
    }
    char part[200] = "";
    size_t pn = 0;
    const unsigned counts[4] = {r.written, r.replaced, r.conflicts, r.skipped};
    const char *labels[4] = {FS_TR(app->lang, "written", "escritos"), FS_TR(app->lang, "replaced", "reemplazados"),
                             FS_TR(app->lang, "kept as .new", "guardados como .new"), FS_TR(app->lang, "identical", "idénticos")};
    for (int k = 0; k < 4; k++) {
        if (counts[k] > 0) {
            pn += (size_t)snprintf(part + pn, sizeof(part) - pn, "%s%u %s", pn ? ", " : "", counts[k], labels[k]);
        }
    }
    if (pn == 0) {
        snprintf(part, sizeof(part), "%s", FS_TR(app->lang, "nothing to copy", "nada que copiar"));
    }
    snprintf(notes + n, cap - n, FS_TR(app->lang, "%sfiles: %s%s", "%sarchivos: %s%s"), sep, part, *recorded ? "" : FS_TR(app->lang, " (not recorded in state.json)", " (sin anotar en state.json)"));
    return true;
}

static void zip_finish(fs_app *app, int i, bool failed, const char *notes)
{
    fs_app_rt *rt = &app->apps[i];
    const fs_app_entry_t *e = &app->cfg.apps[i];
    if (!app->cfg.dry_run && !failed) {
        char newtag[FS_TAG_MAX];
        snprintf(newtag, sizeof(newtag), "%s", rt->latest.tag);
        rt->status = FS_APP_UP_TO_DATE;
        snprintf(rt->installed_tag, sizeof(rt->installed_tag), "%s", newtag);
    } else if (!app->cfg.dry_run) {
        rt->status = FS_APP_UNKNOWN_VERSION;
    }
    if (app->cfg.dry_run) {
        say(app, failed, FS_TR(app->lang, "Dry run: %s %s: %s.", "Simulacro: %s %s: %s."), e->name, rt->latest.tag, notes);
    } else {
        say(app, failed, FS_TR(app->lang, "%s %s: %s.", "%s %s: %s."), e->name, rt->latest.tag, notes);
    }
}

static bool install_zip(fs_app *app, int i, fs_net_progress progress, void *ctx)
{
    const fs_app_entry_t *e = &app->cfg.apps[i];
    fs_app_rt *rt = &app->apps[i];
    if (!fs_app_zip_ready(app, i) && !fs_app_prepare_zip(app, i, progress, ctx)) {
        return false;
    }
    const struct fs_zip_job *job = app->zjob;
    char notes[700] = "", note[200];
    bool recorded = true, failed = false, marked = false;
    if (!zip_mark(app, i, &marked)) {
        fs_app_cia_discard(app, i);
        return false;
    }
    rt->extras_fresh = rt->status == FS_APP_NOT_INSTALLED;
    if (job->has_cia) {
        part_result r = install_cia(app, i, false, false, &recorded, note, sizeof(note));
        if (r == PART_FAILED) {
            zip_unmark(app, i, marked);
        }
        if (r == PART_FAILED && rt->cia_needs_reinstall) {
            /* Nothing is installed yet: fs_app_cia_reinstall finishes it. AM has that title, so the status says so already: a
             * decline must not leave "Not installed" on screen. */
            zip_set_status(app, i, false);
            save_cia_heads(app);
            return true; /* main asks the second question; the zip stays for it */
        }
        if (r == PART_FAILED) {
            fs_app_cia_discard(app, i); /* a kept CIA is not kept for a zip: the next try downloads it again */
            return false;
        }
        snprintf(notes, sizeof(notes), "%s", note);
        failed = !recorded;
    }
    bool files_recorded = true;
    failed = !zip_apply_files(app, i, &files_recorded, notes, sizeof(notes)) || !files_recorded || failed;
    rt->extras_fresh = false;
    zip_finish(app, i, failed, notes);
    (void)e;
    fs_app_cia_discard(app, i); /* the job's job is done */
    return true;
}

/* ===== the several-files picker ================================================================================== */

bool fs_app_needs_pick(const fs_app *app, int i)
{
    return i >= 0 && (size_t)i < app->cfg.napps && app->apps[i].needs_pick;
}

void fs_app_pick_free(fs_app *app)
{
    free(app->rel_json); /* a cancelled picker leaves no answer to be reused later */
    app->rel_json = NULL;
    free(app->pick);
    app->pick = NULL;
    app->pick_app = -1;
}

bool fs_app_pick_prepare(fs_app *app, int i)
{
    fs_app_pick_free(app);
    if (i < 0 || (size_t)i >= app->cfg.napps || !app->cfg_ok || !app->net_ready) {
        return false;
    }
    const fs_app_entry_t *e = &app->cfg.apps[i];
    fs_pick_set *set = calloc(1, sizeof(*set));
    if (set == NULL) {
        say(app, true, "%s", FS_TR(app->lang, "Out of memory.", "Sin memoria."));
        return false;
    }
    bool want3 = e->format == FS_APP_FMT_3DSX || e->format == FS_APP_FMT_BOTH, wantc = e->format == FS_APP_FMT_CIA || e->format == FS_APP_FMT_BOTH,
         wantz = e->format == FS_APP_FMT_ZIP;
    fs_release_t l3, lc, lz;
    fetch_want w = {{want3 ? e->asset : NULL, wantc ? e->cia_asset : NULL, wantz ? e->zip_asset : NULL},
                    {&l3, &lc, &lz},
                    {FS_GH_NO_ASSET, FS_GH_NO_ASSET, FS_GH_NO_ASSET}, NULL};
    char err[FS_MSG_MAX] = "";
    fetch_result r = fetch_releases(app, e->name, &e->source, true, &w, set, err, sizeof(err));
    if (e->source.kind == FS_SRC_UDB) {
        free_udb(app);
    }
    if (r != FETCH_OK) {
        free(set);
        say(app, true, "%s: %s", e->name, err);
        return false;
    }
    if (set->n == 0) {
        free(set);
        free(app->rel_json);
        app->rel_json = NULL;
        say(app, true, "%s: %s", e->name, FS_TR(app->lang, "the release has no files to choose from any more. Check again.", "la versión ya no tiene archivos entre los que elegir. Comprueba de nuevo."));
        return false;
    }
    app->pick = set;
    app->pick_app = i;
    return true;
}

bool fs_app_pick_apply(fs_app *app, int i, const fs_pick_mark *marks, size_t n)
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
    size_t cap = len + n * FS_APPSLIST_PICK_ROOM + 1024;
    char *out = malloc(cap);
    fs_config_error_t cerr = {0, ""};
    if (out == NULL) {
        say(app, true, "%s", FS_TR(app->lang, "Out of memory.", "Sin memoria."));
    } else if (!fs_appslist_apply_picks(&app->cfg, (const char *)text, len, name, marks, n, app->lang, out, cap, &outlen, &cerr)) {
        say(app, true, FS_TR(app->lang, "Not saved: %s", "No se guardó: %s"), cerr.message);
    } else {
        size_t old = app->cfg.napps;
        fs_app_rt *keep = malloc(sizeof(app->apps)); /* the runtime states of the sections that stay (too big for the stack) */
        if (keep != NULL) {
            memcpy(keep, app->apps, sizeof(app->apps));
        }
        if (save_apps(app, out, outlen)) {
            if (keep != NULL && app->apps_error[0] == '\0' && app->cfg.napps >= old) {
                memset(app->apps, 0, sizeof(app->apps));
                for (size_t k = 0; k < old; k++) {
                    app->apps[k] = keep[k];
                }
                for (size_t k = old; k < app->cfg.napps; k++) {
                    refresh_app_file(app, (int)k);
                    apply_self(app, k);
                }
            } else {
                reset_runtime(app);
            }
            ok = true;
            fs_log(FS_TR(app->lang, "apps.ini: [%s] now names its file; %zu section(s) added", "apps.ini: [%s] ya nombra su archivo; %zu sección(es) añadida(s)"), name,
                   app->cfg.napps > old ? app->cfg.napps - old : 0);
        }
        free(keep);
    }
    free(out);
    free(text);
    free(app->pick); /* (not fs_app_pick_free: the fetched answer is still needed by the re-check below) */
    app->pick = NULL;
    app->pick_app = -1;
    if (ok) {
        /* The section(s) of that repo are checked again, so the file is looked at before anything is installed. */
        for (size_t k = 0; k < app->cfg.napps; k++) {
            if (fs_github_repo_equal(app->cfg.apps[k].repo, app->cfg.apps[i].repo) && app->cfg.apps[k].enabled) {
                check_app(app, (int)k);
            }
        }
        free_udb(app);
    }
    free(app->rel_json); /* one answer serves one action */
    app->rel_json = NULL;
    return ok;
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
    if (e->format == FS_APP_FMT_ZIP) {
        return install_zip(app, i, progress, ctx);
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
        part_result r = install_cia(app, i, false, true, &recorded, note, sizeof(note));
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
    if (app->cfg.apps[i].format == FS_APP_FMT_ZIP) {
        if (!fs_app_zip_ready(app, i)) {
            return false;
        }
        bool marked;
        if (!zip_mark(app, i, &marked)) {
            fs_app_cia_discard(app, i);
            return false;
        }
        part_result zr = install_cia(app, i, true, false, &recorded, note, sizeof(note));
        if (zr == PART_FAILED) {
            if (!app->apps[i].cia_kept) { /* the old copy was not removed: nothing changed. Otherwise the mark stays */
                zip_unmark(app, i, marked);
            }
            fs_app_cia_discard(app, i);
            return false;
        }
        bool files_recorded = true;
        snprintf(notes, sizeof(notes), "%s", note);
        bool files_ok = zip_apply_files(app, i, &files_recorded, notes, sizeof(notes));
        app->apps[i].extras_fresh = false;
        zip_finish(app, i, !files_ok || !files_recorded || !recorded, notes);
        fs_app_cia_discard(app, i);
        return true;
    }
    part_result r = install_cia(app, i, true, true, &recorded, note, sizeof(note));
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

/* Saves one switch of config.ini: read, `set` its key, parse the result, then the safe write. False: `err` says why, nothing changed. */
typedef size_t (*config_set_fn)(const char *text, size_t len, bool on, char *out, size_t n);
static bool save_switch(fs_lang lang, config_set_fn set, size_t field, bool on, char *err, size_t errlen)
{
    uint8_t *text = NULL;
    size_t len = 0;
    char *out = NULL;
    fs_io_fail why;
    bool saved = false;
    fs_config_t *check = malloc(sizeof(*check)); /* the parse-before-write copy: 64 apps do not fit on the stack */
    if (check == NULL) {
        snprintf(err, errlen, "%s", FS_TR(lang, "Out of memory.", "Sin memoria."));
    } else if (!fs_read_file_ex(FS_CONFIG_PATH, 64 * 1024, &text, &len, &why)) {
        char wbuf[48];
        fs_io_fail_text(&why, lang, wbuf, sizeof(wbuf));
        snprintf(err, errlen, FS_TR(lang, "Could not read %s (%s).", "No se pudo leer %s (%s)."), FS_CONFIG_PATH, wbuf);
    } else {
        size_t need = set((const char *)text, len, on, NULL, 0);
        out = malloc(need + 1);
        if (out == NULL) {
            snprintf(err, errlen, "%s", FS_TR(lang, "Out of memory.", "Sin memoria."));
        } else {
            set((const char *)text, len, on, out, need + 1);
            fs_config_error_t cerr = {0, ""};
            /* Never save a file that does not load: parse what would be written first. */
            if (fs_config_parse(out, need, lang, check, &cerr) && *(const bool *)((const char *)check + field) == on) {
                /* an explicit user action: written even under dry_run */
                fs_write_req req = {FS_CONFIG_PATH, (const uint8_t *)out, need, FS_KIND_FILE, NULL, false, lang};
                saved = fs_safe_write(&req, err, errlen);
            } else {
                fs_config_error_t now = {0, ""};
                if (!fs_config_parse((const char *)text, len, lang, check, &now)) {
                    cerr = now; /* the line of the file as it is, without the one added */
                }
                snprintf(err, errlen, FS_TR(lang, "config.ini, line %d: %s", "config.ini, línea %d: %s"), cerr.line, cerr.message);
            }
        }
    }
    free(check);
    free(out);
    free(text);
    return saved;
}

bool fs_app_set_browser(fs_app *app, bool on)
{
    const fs_lang lang = app->lang;
    char err[FS_MSG_MAX] = "";
    bool saved = save_switch(lang, fs_config_set_browser, offsetof(fs_config_t, universal_db_browser), on, err, sizeof(err));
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

bool fs_app_set_sound(fs_app *app, bool on)
{
    const fs_lang lang = app->lang;
    char err[FS_MSG_MAX] = "";
    bool saved = save_switch(lang, fs_config_set_sound, offsetof(fs_config_t, sound), on, err, sizeof(err));
    if (saved) {
        app->cfg.sound = on;
        say(app, false, "%s", on ? FS_TR(lang, "Menu sounds are on.", "Sonidos del menú activados.")
                                 : FS_TR(lang, "Menu sounds are off.", "Sonidos del menú desactivados."));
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

#define UDB_ICON_DIR "sdmc:/3ds/firmsync/udb/"
#define UDB_ICON_RECORD UDB_ICON_DIR "sheets.json"
#define UDB_ICON_INFO_URL "https://db.universal-team.net/unistore/universal-db-info.json"
#define UDB_ICON_BASE_URL "https://db.universal-team.net/unistore/"
#define UDB_INFO_MAX (64u * 1024u)

void fs_udb_sheets_free(fs_udb_sheet *s, int n)
{
    for (int i = 0; i < n; i++) {
        free(s[i].data);
        memset(&s[i], 0, sizeof(s[i]));
    }
}

/* The SD copy of sheet i is usable: it is what the record says (size and SHA-256) and it validates. Takes the buffer. */
static bool udb_sd_copy(fs_app *app, const fs_udb_sheets_rec *rec, int i, const char *path, fs_udb_sheet *out)
{
    uint8_t *data = NULL, sha[FS_SHA256_SIZE];
    size_t len = 0;
    char err[FS_MSG_MAX] = "";
    if (!fs_file_exists(path) || !fs_read_file(path, FS_UDB_SHEET_BYTES_MAX, &data, &len)) {
        return false;
    }
    fs_sha256(data, len, sha);
    if (len != rec->sheets[i].size || memcmp(sha, rec->sheets[i].sha256, sizeof(sha)) != 0) {
        fs_log(FS_TR(app->lang, "Universal-DB sheet %s: the SD copy differs from sheets.json; downloading it again",
                     "Hoja de Universal-DB %s: la copia de la SD difiere de sheets.json; se descarga otra vez"), rec->sheets[i].name);
    } else if (!fs_t3x_check(app->lang, data, len, &out->info, err, sizeof(err))) {
        fs_log(FS_TR(app->lang, "Universal-DB sheet %s: the SD copy is refused (%s); downloading it again",
                     "Hoja de Universal-DB %s: se rechaza la copia de la SD (%s); se descarga otra vez"), rec->sheets[i].name, err);
    } else {
        out->data = data;
        out->len = len;
        return true;
    }
    free(data);
    return false;
}

int fs_app_udb_sheets(fs_app *app, fs_udb_sheet *out, int max, fs_net_progress progress, void *ctx)
{
    const fs_lang lang = app->lang;
    fs_udb_sheets_rec rec, newrec;
    fs_udb_info info;
    uint8_t *text = NULL;
    size_t len = 0;
    char err[FS_MSG_MAX] = "";
    bool have_rec = false, have_info = false, current, all_stored = true, downloaded = false;
    int ready = 0, n;

    if (fs_file_exists(UDB_ICON_RECORD) && fs_read_file(UDB_ICON_RECORD, 4096, &text, &len)) {
        have_rec = fs_udb_sheets_read(lang, (const char *)text, len, &rec, err, sizeof(err));
        if (!have_rec) {
            fs_log(FS_TR(lang, "Universal-DB sheets.json is refused (%s); treated as absent", "sheets.json de Universal-DB rechazado (%s); se trata como ausente"), err);
        }
    }
    free(text);

    if (app->net_ready) {
        fs_net_response resp;
        char neterr[200] = "";
        if (!fs_net_get(UDB_ICON_INFO_URL, "application/json", true, UDB_INFO_MAX, progress, ctx, &resp, lang, neterr, sizeof(neterr))) {
            fs_log(FS_TR(lang, "Universal-DB info file: %s", "Archivo de información de Universal-DB: %s"), neterr);
        } else {
            if (resp.status != 200) {
                fs_log(FS_TR(lang, "Universal-DB info file answered HTTP %ld", "El archivo de información de Universal-DB respondió HTTP %ld"), resp.status);
            } else if (!(have_info = fs_udb_info_parse(lang, (const char *)resp.body, resp.len, &info, err, sizeof(err)))) {
                fs_log(FS_TR(lang, "Universal-DB info file is refused (%s)", "Se rechaza el archivo de información de Universal-DB (%s)"), err);
            }
            fs_net_free(&resp);
        }
    }
    if (!have_info && !have_rec) {
        return 0;
    }
    /* No info (offline or refused): the record is the truth. */
    current = have_info ? (have_rec && fs_udb_sheets_current(&rec, &info)) : true;
    n = have_info ? info.n : rec.n;
    if (n > max) {
        n = max;
    }
    memset(&newrec, 0, sizeof(newrec));
    newrec.revision = have_info ? info.revision : rec.revision;
    newrec.n = have_info ? info.n : rec.n;

    for (int i = 0; i < n; i++) {
        const char *name = have_info ? info.sheets[i].name : rec.sheets[i].name;
        char path[sizeof(UDB_ICON_DIR) + 48], url[sizeof(UDB_ICON_BASE_URL) + 48];
        snprintf(path, sizeof(path), UDB_ICON_DIR "%s", name);
        snprintf(url, sizeof(url), UDB_ICON_BASE_URL "%s", name);
        memset(&out[i], 0, sizeof(out[i]));
        snprintf(newrec.sheets[i].name, sizeof(newrec.sheets[i].name), "%s", name);

        if (current && have_rec && udb_sd_copy(app, &rec, i, path, &out[i])) {
            newrec.sheets[i] = rec.sheets[i];
            ready++;
            continue;
        }
        if (!app->net_ready || !have_info) {
            fs_log(FS_TR(lang, "Universal-DB sheet %s: not on the SD and the network is not usable; no icons from here on",
                         "Hoja de Universal-DB %s: no está en la SD y no hay red utilizable; sin iconos desde aquí"), name);
            all_stored = false;
            break;
        }
        fs_net_response resp;
        char neterr[200] = "";
        if (!fs_net_get(url, NULL, false, FS_UDB_SHEET_BYTES_MAX, progress, ctx, &resp, lang, neterr, sizeof(neterr))) {
            fs_log(FS_TR(lang, "Universal-DB sheet %s: download failed (%s)", "Hoja de Universal-DB %s: falló la descarga (%s)"), name, neterr);
            all_stored = false;
            break;
        }
        if (resp.status != 200) {
            fs_log(FS_TR(lang, "Universal-DB sheet %s: HTTP %ld", "Hoja de Universal-DB %s: HTTP %ld"), name, resp.status);
            fs_net_free(&resp);
            all_stored = false;
            break;
        }
        if (!fs_t3x_check(lang, resp.body, resp.len, &out[i].info, err, sizeof(err))) {
            fs_log(FS_TR(lang, "Universal-DB sheet %s is refused (%s); nothing written", "Se rechaza la hoja de Universal-DB %s (%s); no se escribe nada"), name, err);
            fs_net_free(&resp);
            all_stored = false;
            break;
        }
        out[i].data = resp.body; /* ownership moves to the caller */
        out[i].len = resp.len;
        free(resp.headers);
        resp.body = NULL;
        resp.headers = NULL;
        fs_sha256(out[i].data, out[i].len, newrec.sheets[i].sha256);
        newrec.sheets[i].size = (uint32_t)out[i].len;
        ready++;
        downloaded = true;
        if (app->cfg.dry_run) {
            all_stored = false; /* used for this session only; nothing is written, not even sheets.json */
        } else {
            fs_write_req req = {path, out[i].data, out[i].len, FS_KIND_FILE, NULL, false, lang};
            if (!fs_safe_write(&req, err, sizeof(err))) {
                fs_log(FS_TR(lang, "Universal-DB sheet %s: could not be saved (%s); used for this session only",
                             "Hoja de Universal-DB %s: no se pudo guardar (%s); se usa solo en esta sesión"), name, err);
                all_stored = false;
                break;
            }
        }
    }
    if (ready == n && n == newrec.n && all_stored && have_info && (!current || downloaded) && !app->cfg.dry_run) {
        char json[FS_UDB_SHEETS_JSON_MAX];
        int jl = fs_udb_sheets_write(&newrec, json, sizeof(json));
        fs_write_req req = {UDB_ICON_RECORD, (const uint8_t *)json, jl > 0 ? (size_t)jl : 0, FS_KIND_FILE, NULL, false, lang};
        if (jl <= 0 || !fs_safe_write(&req, err, sizeof(err))) {
            fs_log(FS_TR(lang, "Universal-DB sheets.json could not be saved (%s)", "No se pudo guardar sheets.json de Universal-DB (%s)"), jl > 0 ? err : "?");
        }
    }
    return ready;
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
    free_app_notes(app);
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
    if (app->apps_error[0] != '\0') { /* it was written but does not load: say so, not "updated" */
        say(app, true, FS_TR(app->lang, "apps.ini was saved but does not load: %s", "apps.ini se guardó pero no carga: %s"), app->apps_error);
        return false;
    }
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
                fs_notes_free(&app->apps[old].notes);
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
                fs_notes_free(&keep[i].notes); /* the others move with their records */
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
    app->check_cancelled = false;
    app->check_active = true; /* the caller's check_net keeps the screen alive */
    bool ok = check_app(app, i) == FETCH_OK;
    app->check_active = false;
    return ok;
}

static size_t apps_with(const fs_app *app, fs_app_status want, size_t *out, size_t outmax)
{
    fs_app_status status[FS_APPS_MAX];
    bool eligible[FS_APPS_MAX];
    size_t n = app->cfg.napps < FS_APPS_MAX ? app->cfg.napps : FS_APPS_MAX;
    for (size_t i = 0; i < n; i++) {
        status[i] = app->apps[i].status;
        const fs_app_rt *rt = &app->apps[i];
        eligible[i] = app->cfg.apps[i].enabled && !rt->blocked && rt->checked && !rt->failed;
        if (want == FS_APP_UPDATE && app->cfg.apps[i].format != FS_APP_FMT_ZIP && !fs_app_update_all_ok(rt->part3, rt->part_cia)) {
            eligible[i] = false;
        }
    }
    return fs_apps_with_status(status, eligible, n, want, out, outmax);
}

size_t fs_app_missing(const fs_app *app, size_t *out, size_t outmax)
{
    return apps_with(app, FS_APP_NOT_INSTALLED, out, outmax);
}

size_t fs_app_updates(const fs_app *app, size_t *out, size_t outmax)
{
    return apps_with(app, FS_APP_UPDATE, out, outmax);
}

/* ===== kept settings (core/keep.h): the sync between the SD and extras/<section>/ ============================== */

/* Installed according to local facts, so no network is needed: a .3dsx at its path, the CIA title AM lists (its ID from the record
 * or, for an app another tool installed, from the last check or the release head cached in state.json), or zip files state.json recorded. */
static bool keep_installed(const fs_app *app, int i)
{
    const fs_app_entry_t *e = &app->cfg.apps[i];
    if (e->format == FS_APP_FMT_ZIP && fs_state_zip_count(&app->state, e->name) > 0) {
        return true;
    }
    if ((e->format == FS_APP_FMT_3DSX || e->format == FS_APP_FMT_BOTH) && e->path[0] != '\0' && fs_file_exists(e->path)) {
        return true;
    }
    if (e->format != FS_APP_FMT_3DSX) { /* a zip may hold nothing but its CIA: no files recorded */
        uint64_t id = fs_apps_installed_title(&app->cfg, &app->state, (size_t)i, app->apps[i].cia_title);
        if (id != 0) {
            fs_am_title am = fs_am_query_title(id);
            return am.queried && am.installed;
        }
    }
    return false;
}

static void keep_problem(fs_app *app, const fs_app_entry_t *e, const char *logged, const char *shown)
{
    fs_log("keep %s: %s", e->name, logged);
    say(app, true, "%s: %s", e->name, shown);
}

/* Records B for what the two sides now share: SAME items and every written item, with the hash of the side it came from. */
static void keep_record(fs_app *app, const fs_keep_plan *plan, const bool done[FS_EXTRAS_MAX_FILES], fs_keep_choice choice, bool *dirty)
{
    for (size_t k = 0; k < plan->n; k++) {
        const fs_keep_item *it = &plan->items[k];
        const uint8_t *sha = fs_keep_record_sha(it, choice, done[k]);
        if (sha == NULL) {
            continue;
        }
        char path[FS_PATH_MAX + 8];
        if (snprintf(path, sizeof(path), "sdmc:/%s", it->rel) >= (int)sizeof(path)) {
            continue;
        }
        const uint8_t *old = fs_state_kept_hash(&app->state, path);
        if (old != NULL && memcmp(old, sha, FS_SHA256_SIZE) == 0) {
            continue;
        }
        if (fs_state_set_kept(&app->state, path, sha)) {
            *dirty = true;
        } else {
            fs_log(FS_TR(app->lang, "keep: no room in state.json for %s", "keep: no hay sitio en state.json para %s"), path);
        }
    }
}

/* One app: list both sides, plan, apply with `choice` (NONE in the sync), record. Remembers the conflicts left. */
static void keep_run(fs_app *app, int i, fs_keep_choice choice, bool *dirty)
{
    static fs_extras_scan e_scan, s_scan; /* ~20 KiB each: static like the other listings */
    static fs_keep_plan plan;
    const fs_app_entry_t *e = &app->cfg.apps[i];
    fs_app_rt *rt = &app->apps[i];
    const bool dry = app->cfg.dry_run;
    char err[FS_MSG_MAX] = "";
    bool done[FS_EXTRAS_MAX_FILES];
    fs_keep_apply_result res;

    const unsigned asked_count = rt->keep_conflicts; /* what the dialog listed, before it is reset */
    char asked_first[4][96];
    memcpy(asked_first, rt->keep_first, sizeof(asked_first));
    rt->keep_conflicts = 0;
    rt->keep_more[0] = '\0';
    memset(rt->keep_first, 0, sizeof(rt->keep_first));
    if (fs_extras_list(e->name, &e_scan, app->lang, err, sizeof(err)) == FS_EXTRAS_LIST_FAILED ||
        fs_keep_list_sd(e, &s_scan, app->lang, err, sizeof(err)) == FS_EXTRAS_LIST_FAILED) {
        keep_problem(app, e, err, err);
        return;
    }
    if (fs_keep_plan_build(&app->cfg, &app->state, (size_t)i, &e_scan, &s_scan, app->lang, &plan) != FS_KEEP_PLAN_OK) {
        keep_problem(app, e, plan.detail, plan.error);
        return;
    }
    if (choice != FS_KEEP_CHOICE_NONE &&
        !fs_keep_conflicts_match(&plan, asked_count, asked_first, asked_count < 4 ? asked_count : 4)) {
        /* the files changed since the question: the answer covers none of the conflicts; they are asked again */
        fs_log(FS_TR(app->lang, "keep %s: the files changed since the question; FirmSync will ask again at the next check",
                     "keep %s: los archivos cambiaron desde la pregunta; FirmSync volverá a preguntar en la próxima comprobación"), e->name);
        choice = FS_KEEP_CHOICE_NONE;
    }
    memset(done, 0, sizeof(done));
    memset(&res, 0, sizeof(res));
    bool ok = fs_keep_apply(&app->cfg, &app->state, (size_t)i, &plan, choice, dry, app->lang, &res, done, err, sizeof(err));
    if (dry) {
        for (size_t k = 0; k < plan.n; k++) {
            if (plan.items[k].action == FS_KEEP_CONFLICT && choice == FS_KEEP_CHOICE_NONE) {
                fs_log(FS_TR(app->lang, "keep %s: would ask %s", "keep %s: se preguntaría %s"), e->name, plan.items[k].rel);
            }
        }
    } else {
        keep_record(app, &plan, done, choice, dirty);
        app->keep_saved += res.saved;
        app->keep_applied += res.applied;
        unsigned left = 0;
        for (size_t k = 0; k < plan.n; k++) {
            if (plan.items[k].action != FS_KEEP_CONFLICT || (choice != FS_KEEP_CHOICE_NONE && done[k])) {
                continue;
            }
            if (left < 4) {
                snprintf(rt->keep_first[left], sizeof(rt->keep_first[left]), "%s", plan.items[k].rel);
            }
            left++;
        }
        rt->keep_conflicts = left;
        if (left > 4) {
            snprintf(rt->keep_more, sizeof(rt->keep_more), FS_TR(app->lang, "+%u more", "+%u más"), left - 4);
        }
    }
    if (!ok) {
        keep_problem(app, e, err, err);
    }
}

/* What the sync did, on the status line: after the message already there (a check's result), or alone. */
static void keep_report(fs_app *app, bool append)
{
    if (app->keep_saved + app->keep_applied == 0) {
        return;
    }
    char t[96];
    snprintf(t, sizeof(t), FS_TR(app->lang, "Settings: %u saved, %u applied", "Ajustes: %u guardados, %u aplicados"), app->keep_saved, app->keep_applied);
    fs_log("%s", t);
    if (append && app->message[0] != '\0') {
        size_t n = strlen(app->message);
        snprintf(app->message + n, sizeof(app->message) - n, "  %s", t);
    } else {
        say(app, false, "%s", t);
    }
}

/* state.json once per sync: the new records and the pruned ones. */
static void keep_finish(fs_app *app, bool dirty)
{
    if (app->cfg.dry_run || !app->state_ok) {
        return;
    }
    if (fs_keep_prune_records(&app->state, &app->cfg) > 0) {
        dirty = true;
    }
    if (dirty) {
        char err[FS_MSG_MAX];
        if (!save_state(app, err, sizeof(err))) {
            fs_log(FS_TR(app->lang, "keep: state.json not saved: %s", "keep: state.json no se guardó: %s"), err);
            say(app, true, "%s", err);
        }
    }
}

void fs_app_keep_sync(fs_app *app, int i)
{
    app->keep_saved = app->keep_applied = 0;
    if (!app->cfg_ok) {
        return;
    }
    size_t lo = i < 0 ? 0 : (size_t)i, hi = i < 0 ? app->cfg.napps : (size_t)i + 1;
    if (hi > app->cfg.napps) {
        return;
    }
    bool dirty = false;
    for (size_t k = lo; k < hi; k++) {
        const fs_app_entry_t *e = &app->cfg.apps[k];
        fs_app_rt *rt = &app->apps[k];
        rt->keep_conflicts = 0;
        if (!e->enabled || e->nkeep == 0) {
            continue;
        }
        if (!app->state_ok) { /* no record could be kept: nothing is synced */
            keep_problem(app, e, FS_TR(app->lang, "state.json is unreadable; settings sync skipped", "state.json no se puede leer; se omite la sincronización de ajustes"), FS_TR(app->lang, "state.json is unreadable: settings were not synced.", "state.json no se puede leer: no se sincronizaron los ajustes."));
            continue;
        }
        if (!keep_installed(app, (int)k)) {
            fs_log(FS_TR(app->lang, "keep %s: skipped, the app is not known to be installed", "keep %s: se omite, la app no consta como instalada"), e->name);
            continue;
        }
        keep_run(app, (int)k, FS_KEEP_CHOICE_NONE, &dirty);
    }
    keep_finish(app, dirty);
    keep_report(app, true);
}

int fs_app_keep_conflicts(const fs_app *app, int *apps, int max)
{
    int n = 0;
    for (size_t i = 0; i < app->cfg.napps && n < max; i++) {
        if (app->cfg.apps[i].enabled && app->apps[i].keep_conflicts > 0) {
            apps[n++] = (int)i;
        }
    }
    return n;
}

void fs_app_keep_lines(const fs_app *app, int i, const char **lines, int max, int *n)
{
    *n = 0;
    if (i < 0 || (size_t)i >= app->cfg.napps || max < 1) {
        return;
    }
    const fs_app_rt *rt = &app->apps[i];
    lines[(*n)++] = FS_TR(app->lang, "Different on the SD and in the saved copy:", "Distintos en la SD y en la copia guardada:");
    for (unsigned k = 0; k < 4 && k < rt->keep_conflicts && *n < max; k++) {
        lines[(*n)++] = rt->keep_first[k];
    }
    if (rt->keep_conflicts > 4 && *n < max) {
        lines[(*n)++] = rt->keep_more;
    }
}

void fs_app_keep_resolve(fs_app *app, int i, fs_keep_choice choice)
{
    if (i < 0 || (size_t)i >= app->cfg.napps || !app->cfg.apps[i].enabled || app->cfg.apps[i].nkeep == 0) {
        return;
    }
    const fs_app_entry_t *e = &app->cfg.apps[i];
    if (choice == FS_KEEP_CHOICE_NONE) {
        fs_log(FS_TR(app->lang, "keep %s: asked, the user chose Later: nothing written", "keep %s: se preguntó, el usuario eligió Luego: no se escribe nada"), e->name);
        return;
    }
    if (!app->state_ok || app->cfg.dry_run) {
        return;
    }
    fs_log(FS_TR(app->lang, "keep %s: asked, the user chose %s", "keep %s: se preguntó, el usuario eligió %s"), e->name,
           choice == FS_KEEP_CHOICE_SAVED ? FS_TR(app->lang, "the saved settings", "los ajustes guardados") : FS_TR(app->lang, "this console's settings", "los ajustes de esta consola"));
    app->keep_saved = app->keep_applied = 0;
    bool dirty = false;
    keep_run(app, i, choice, &dirty);
    keep_finish(app, dirty);
    keep_report(app, false);
}
