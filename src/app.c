#include "app.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "core/content.h"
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

static void say(fs_app *app, bool error, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(app->message, sizeof(app->message), fmt, ap);
    va_end(ap);
    app->message_is_error = error;
    fs_log("%s%s", error ? "ERROR: " : "", app->message);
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
        char err[160] = "";
        fs_write_req req = {FS_CONFIG_PATH, (const uint8_t *)buf, n, FS_KIND_FILE, NULL, false, app->lang};
        if (n >= sizeof(buf) || !fs_safe_write(&req, err, sizeof(err))) {
            snprintf(app->cfg_error, sizeof(app->cfg_error), FS_TR(app->lang, "Could not create %s: %s", "No se pudo crear %s: %s"),
                     FS_CONFIG_PATH, err);
            return;
        }
        fs_log(FS_TR(app->lang, "created %s with the defaults", "creado %s con los valores por defecto"), FS_CONFIG_PATH);
    }
    if (!fs_read_file(FS_CONFIG_PATH, 64 * 1024, &text, &len)) {
        snprintf(app->cfg_error, sizeof(app->cfg_error), FS_TR(app->lang, "Could not read %s.", "No se pudo leer %s."), FS_CONFIG_PATH);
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
    if (!fs_read_file(FS_APPS_PATH, 64 * 1024, &text, &len)) {
        snprintf(app->apps_error, sizeof(app->apps_error), FS_TR(app->lang, "Could not read %s.", "No se pudo leer %s."), FS_APPS_PATH);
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
    if (!fs_read_file(FS_STATE_PATH, 256 * 1024, &text, &len)) {
        fs_log(FS_TR(app->lang, "WARNING: could not read %s (or it is too big); state.json will not be written", "AVISO: no se pudo leer %s (o es demasiado grande); no se escribirá state.json"), FS_STATE_PATH);
        return;
    }
    char *json = malloc(len + 1);
    if (json == NULL) {
        fs_log(FS_TR(app->lang, "WARNING: out of memory reading %s; state.json will not be written", "AVISO: sin memoria al leer %s; no se escribirá state.json"), FS_STATE_PATH);
    } else {
        memcpy(json, text, len);
        json[len] = '\0';
        char err[160] = "";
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
    char err[160] = "";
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
static void explain_http_error(fs_lang lang, fs_source_kind kind, long status, const fs_rate_info *info, bool limited,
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
static bool fetch_udb(fs_app *app, const fs_source_t *src, const char *name, char *err, size_t errlen)
{
    if (app->udb_state == 0) {
        char url[128], neterr[200] = "";
        fs_net_response resp;
        app->udb_state = 2;
        if (!fs_source_api_url(src, url, sizeof(url))) {
            snprintf(app->udb_error, sizeof(app->udb_error), "%s", FS_TR(app->lang, "Address too long.", "Dirección demasiado larga."));
        } else if (!fs_net_get(url, "application/json", true, UDB_MAX, NULL, NULL, &resp, app->lang, neterr, sizeof(neterr))) {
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

/* The one request of a check, for Luma, GodMode9 and every app. GitHub: `list` asks for the last five
 * releases (prereleases, apps), otherwise only /releases/latest. On failure `err` says why. */
static fetch_result fetch_latest(fs_app *app, const char *name, const fs_source_t *src, const char *pattern, bool list,
                                 fs_release_t *out, char *err, size_t errlen)
{
    if (src->kind == FS_SRC_UDB) {
        if (!fetch_udb(app, src, name, err, errlen)) {
            return FETCH_FAIL;
        }
        fs_github_result ur = fs_udb_lookup(app->udb, src, pattern, out);
        if (ur != FS_GH_OK) {
            snprintf(err, errlen, "%s", fs_source_result_message(ur, src->kind, app->lang));
            log_check_error(app, name, err);
            return FETCH_FAIL;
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
    fs_net_response resp;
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
        explain_http_error(app->lang, src->kind, resp.status, &info, limited, err, errlen);
        log_check_error(app, name, err);
        fs_net_free(&resp);
        return limited ? FETCH_RATE_LIMITED : FETCH_FAIL;
    }
    fs_github_result gr;
    const char *body = (const char *)resp.body;
    if (src->kind == FS_SRC_GITLAB) {
        gr = fs_gitlab_pick_release(body, src, pattern, out);
    } else if (src->kind == FS_SRC_CODEBERG) {
        gr = fs_forge_pick_release(body, src, pattern, app->cfg.include_prereleases, out);
    } else {
        gr = list ? fs_github_pick_release(body, pattern, app->cfg.include_prereleases, out)
                  : fs_github_parse_release(body, pattern, out);
    }
    fs_net_free(&resp);
    if (gr != FS_GH_OK) {
        snprintf(err, errlen, "%s", fs_source_result_message(gr, src->kind, app->lang));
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

static fetch_result check_app(fs_app *app, int i)
{
    const fs_app_entry_t *e = &app->cfg.apps[i];
    fs_app_rt *rt = &app->apps[i];
    if (rt->blocked) {
        return FETCH_OK; /* never offered: nothing to ask GitHub */
    }
    rt->checked = false;
    rt->failed = true;
    fetch_result r = fetch_latest(app, e->name, &e->source, e->asset, true, &rt->latest, rt->error, sizeof(rt->error));
    if (r != FETCH_OK) {
        return r;
    }
    refresh_app_file(app, i);
    const char *tag = NULL;
    rt->status = fs_app_status_of(e, rt->present, rt->sha256, &app->state, &rt->latest, &tag);
    snprintf(rt->installed_tag, sizeof(rt->installed_tag), "%s", tag != NULL ? tag : "");
    rt->checked = true;
    rt->failed = false;
    rt->error[0] = '\0';
    fs_log(FS_TR(app->lang, "%s: latest %s, %s", "%s: última %s, %s"), e->name, rt->latest.tag,
           fs_app_status_message(rt->status, app->lang));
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
        say(app, true, "%s", app->cfg_ok ? FS_TR(app->lang, "The network is not available.", "La red no está disponible.") : app->cfg_error);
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
    char err[220] = "";
    if (!c->checked) {
        return fail(app, c, FS_TR(app->lang, "check for updates first.", "comprueba antes las actualizaciones."));
    }
    if (!c->latest.version_known) {
        fs_log(FS_TR(app->lang, "%s: version %s is not understood; downloaded at the user's request", "%s: la versión %s no se entiende; se descarga a petición del usuario"), c->name,
               c->latest.tag);
    }

    /* 1. Download and check size and GitHub's digest. */
    fs_net_response resp;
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
        return fail(app, c, err);
    }
    c->status = FS_CS_DOWNLOADED;
    say(app, false, FS_TR(app->lang, "%s %s: %d files downloaded and verified.", "%s %s: %d archivos descargados y verificados."), c->name,
        c->latest.tag, c->files); /* the screen's one line stays short; the full path goes to the log */
    fs_log(FS_TR(app->lang, "%s: files kept in %s", "%s: archivos guardados en %s"), c->name, c->tmp_dir);
    return true;
}

static bool app_fail(fs_app *app, const fs_app_entry_t *e, const char *what)
{
    say(app, true, "%s: %s", e->name, what);
    return false;
}

bool fs_app_install_app(fs_app *app, int i, fs_net_progress progress, void *ctx)
{
    if (i < 0 || (size_t)i >= app->cfg.napps) {
        return false;
    }
    const fs_app_entry_t *e = &app->cfg.apps[i];
    fs_app_rt *rt = &app->apps[i];
    char err[220] = "";
    if (!fs_app_install_offered(app, i)) {
        return app_fail(app, e, FS_TR(app->lang, "check for updates first.", "comprueba antes las actualizaciones."));
    }

    fs_config_error_t derr = {0, ""};
    if (!fs_config_check_app_destination(&app->cfg, (size_t)i, app->lang, &derr)) { /* second look, right before writing */
        return app_fail(app, e, derr.message);
    }

    if (!fs_source_download_url_ok(&e->source, rt->latest.asset_url)) { /* the parser checked it; once more before the network */
        return app_fail(app, e, FS_TR(app->lang, "the download address is not allowed for this source.", "la dirección de descarga no está permitida para esta fuente."));
    }

    /* 1. The asset itself (not the API), into memory: size and GitHub's digest must match. */
    fs_net_response resp;
    if (!fs_net_get(rt->latest.asset_url, NULL, false, FS_ASSET_MAX_SIZE, progress, ctx, &resp, app->lang, err, sizeof(err))) {
        return app_fail(app, e, err);
    }
    if (resp.status != 200) {
        snprintf(err, sizeof(err), FS_TR(app->lang, "the download answered HTTP %ld.", "la descarga respondió HTTP %ld."), resp.status);
        fs_net_free(&resp);
        return app_fail(app, e, err);
    }
    if (rt->latest.has_size && resp.len != rt->latest.asset_size) {
        fs_net_free(&resp);
        return app_fail(app, e, FS_TR(app->lang, "the downloaded size does not match GitHub's.", "el tamaño descargado no coincide con el de GitHub."));
    }
    uint8_t digest[FS_SHA256_SIZE];
    fs_sha256(resp.body, resp.len, digest);
    if (rt->latest.has_digest && memcmp(digest, rt->latest.asset_sha256, FS_SHA256_SIZE) != 0) {
        fs_net_free(&resp);
        return app_fail(app, e, FS_TR(app->lang, "the downloaded SHA-256 does not match GitHub's.", "el SHA-256 descargado no coincide con el de GitHub."));
    }
    if (!rt->latest.has_digest) {
        fs_log(FS_TR(app->lang, "%s %s: %s gives no SHA-256 for %s; checked by %s", "%s %s: %s no da SHA-256 de %s; se comprueba por %s"), e->name,
               rt->latest.tag, fs_source_label(e->source.kind), rt->latest.asset_name,
               rt->latest.has_size ? FS_TR(app->lang, "size and TLS only", "tamaño y TLS solamente") : FS_TR(app->lang, "TLS only", "TLS solamente"));
    }

    /* 2. Through the safe-write function (it validates the .3dsx and keeps a .bak). */
    fs_write_req req = {e->path, resp.body, resp.len, FS_KIND_3DSX, rt->latest.has_digest ? rt->latest.asset_sha256 : NULL,
                        app->cfg.dry_run, app->lang};
    bool ok = fs_safe_write(&req, err, sizeof(err));
    fs_net_free(&resp);
    if (!ok) {
        return app_fail(app, e, err);
    }
    if (app->cfg.dry_run) {
        say(app, false, FS_TR(app->lang, "Dry run: %s %s checked, nothing was written.", "Simulacro: %s %s comprobada, no se escribió nada."), e->name,
            rt->latest.tag);
        return true;
    }
    fs_log(FS_TR(app->lang, "%s %s: installed in %s", "%s %s: instalada en %s"), e->name, rt->latest.tag, e->path);

    /* 3. Remember what was written: a .3dsx carries no version. Never over a state.json that could not be
     * read: it may hold the Luma and GodMode9 records. */
    bool saved = false;
    err[0] = '\0';
    if (!app->state_ok) {
        snprintf(err, sizeof(err), "%s", FS_TR(app->lang, "state.json is unreadable and was left alone.", "state.json no se puede leer y no se tocó."));
    } else {
        fs_state_prune_apps(&app->state, &app->cfg);
        if (!fs_state_set_app_updated(&app->state, e->path, e->repo, rt->latest.tag, rt->latest.updated, digest)) {
            snprintf(err, sizeof(err), "%s", FS_TR(app->lang, "no room for the record in state.json.", "no hay sitio para el registro en state.json."));
        } else {
            char *json = fs_state_serialize(&app->state);
            if (json == NULL) {
                snprintf(err, sizeof(err), "%s", FS_TR(app->lang, "could not build state.json (out of memory).", "no se pudo crear state.json (sin memoria)."));
            } else {
                fs_write_req sreq = {FS_STATE_PATH, (const uint8_t *)json, strlen(json), FS_KIND_FILE, NULL, false, app->lang};
                saved = fs_safe_write(&sreq, err, sizeof(err));
                free(json);
            }
        }
    }
    rt->present = true;
    memcpy(rt->sha256, digest, sizeof(digest));
    if (saved) {
        char newtag[FS_TAG_MAX];
        snprintf(newtag, sizeof(newtag), "%s", rt->latest.tag);
        snprintf(rt->installed_tag, sizeof(rt->installed_tag), "%s", newtag);
        rt->status = FS_APP_UP_TO_DATE;
        say(app, false, FS_TR(app->lang, "%s %s installed.", "%s %s instalada."), e->name, rt->latest.tag);
    } else {
        rt->installed_tag[0] = '\0';
        rt->status = FS_APP_UNKNOWN_VERSION; /* nothing recorded the version */
        say(app, true, FS_TR(app->lang, "%s %s installed, but it could not be recorded: %s", "%s %s instalada, pero no se pudo registrar: %s"),
            e->name, rt->latest.tag, err);
    }
    return true;
}

void fs_app_set_self(fs_app *app, const char *argv0)
{
    for (size_t i = 0; i < app->cfg.napps; i++) {
        fs_app_rt *rt = &app->apps[i];
        rt->blocked = fs_app_is_running_binary(app->cfg.apps[i].path, argv0);
        if (rt->blocked) {
            rt->failed = true;
            snprintf(rt->error, sizeof(rt->error), "%s", FS_TR(app->lang, "This is FirmSync itself", "Es el propio FirmSync"));
            fs_log(FS_TR(app->lang, "%s: its path is the running FirmSync; never installed over", "%s: su ruta es el FirmSync en ejecución; no se instala encima"), app->cfg.apps[i].name);
        }
    }
}

void fs_app_set_language(fs_app *app, fs_lang lang)
{
    app->lang = lang;
    uint8_t *text = NULL;
    size_t len = 0;
    char *out = NULL;
    char err[200] = "";
    bool saved = false;
    if (fs_read_file(FS_CONFIG_PATH, 64 * 1024, &text, &len)) {
        size_t need = fs_config_set_language((const char *)text, len, lang, NULL, 0);
        out = malloc(need + 1);
        if (out != NULL) {
            fs_config_set_language((const char *)text, len, lang, out, need + 1);
            /* Never save a file that does not load: parse what would be written first. */
            fs_config_t check;
            fs_config_error_t cerr = {0, ""};
            if (fs_config_parse(out, need, lang, &check, &cerr) && check.language == lang) {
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
