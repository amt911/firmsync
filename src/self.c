/* FirmSync updating itself (spec § 2). The decisions are pure (src/core/selfupdate.c); this file asks GitHub once,
 * downloads the one allowed asset and hands it to the safe-write function (.3dsx) or to AM (CIA, own title only).
 * It is the single place that may write over the running FirmSync, and only through those two doors. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "fsutil.h"
#include "log.h"

#define SELF_API_MAX (1024u * 1024u)
#define SELF_TMP_CIA FS_TMP_DIR "/self-FirmSync.cia"
#ifdef FIRMSYNC_FAKE_SELF_RELEASE
/* Emulator tests only: the release JSON and the asset are read from the SD instead of the network. Everything after
 * that (size, digest, the file checks, the safe write or AM) is the real code. */
#define FAKE_DIR FS_APP_DIR "/fake-self"
#endif

static void off(fs_app *app, const char *why)
{
    snprintf(app->self.off, sizeof(app->self.off), "%s", why);
    fs_log(FS_TR(app->lang, "Self-update is off: %s", "La autoactualización está desactivada: %s"), why);
}

void fs_app_self_init(fs_app *app, const char *repo, const char *version, bool as_cia)
{
    fs_self_rt *s = &app->self;
    memset(s, 0, sizeof(*s));
    s->as_cia = as_cia;
    snprintf(s->version, sizeof(s->version), "%s", version != NULL ? version : "");
    if (!fs_github_repo_valid(repo)) {
        off(app, FS_TR(app->lang, "this build's update repository is not valid", "el repositorio de actualización de esta compilación no es válido"));
        return;
    }
    s->repo_ok = true;
    snprintf(s->repo, sizeof(s->repo), "%s", repo);
    if (!as_cia) {
        fs_config_error_t e = {0, ""};
        if (!app->cfg_ok) {
            off(app, FS_TR(app->lang, "config.ini did not load", "config.ini no se cargó"));
            return;
        }
        if (!fs_config_check_self_destination(&app->cfg, app->self_argv0, app->lang, &e)) {
            off(app, e.message);
            return;
        }
    }
    s->enabled = true;
    fs_log(FS_TR(app->lang, "Self-update: running as %s, repository %s%s%s", "Autoactualización: se ejecuta como %s, repositorio %s%s%s"), as_cia ? "CIA" : ".3dsx", repo,
           as_cia ? "" : FS_TR(app->lang, ", file ", ", archivo "), as_cia ? "" : app->self_argv0);
}

bool fs_app_self_available(const fs_app *app)
{
    return app->self.enabled && app->self.checked && !app->self.installed && app->self.check.state == FS_SELF_AVAILABLE;
}

const char *fs_app_self_dest(const fs_app *app)
{
    return app->self.as_cia ? NULL : app->self_argv0;
}

/* The release JSON as a NUL-terminated string (malloc'd), NULL with *none set when there is no release. */
static char *fetch_release(fs_app *app, bool *none, char *err, size_t errlen)
{
    *none = false;
#ifdef FIRMSYNC_FAKE_SELF_RELEASE
    uint8_t *data = NULL;
    size_t len = 0;
    if (!fs_file_exists(FAKE_DIR "/release.json")) {
        *none = true;
        return NULL;
    }
    if (!fs_read_file(FAKE_DIR "/release.json", SELF_API_MAX, &data, &len)) {
        snprintf(err, errlen, "%s", FS_TR(app->lang, "could not read the test release file", "no se pudo leer el archivo de versión de prueba"));
        return NULL;
    }
    char *json = malloc(len + 1);
    if (json != NULL) {
        memcpy(json, data, len);
        json[len] = '\0';
    }
    free(data);
    return json;
#else
    char url[400], neterr[200] = "";
    snprintf(url, sizeof(url), "https://api.github.com/repos/%s/releases/latest", app->self.repo);
    fs_net_response resp;
    if (!fs_net_get(url, "application/vnd.github+json", false, SELF_API_MAX, NULL, NULL, &resp, app->lang, neterr, sizeof(neterr))) {
        snprintf(err, errlen, "%s", neterr);
        return NULL;
    }
    fs_rate_info info;
    fs_rate_limit_read(resp.headers, FS_SRC_GITHUB, &info);
    if (info.remaining >= 0) {
        app->rate_remaining = (int)info.remaining;
    }
    char *json = NULL;
    if (resp.status == 404) { /* GitHub: no published release */
        *none = true;
    } else if (resp.status != 200) {
        fs_app_explain_http(app->lang, FS_SRC_GITHUB, resp.status, &info, fs_rate_info_limited(resp.status, &info), err, errlen);
    } else {
        json = malloc(resp.len + 1);
        if (json != NULL) {
            memcpy(json, resp.body, resp.len);
            json[resp.len] = '\0';
        }
    }
    fs_net_free(&resp);
    return json;
#endif
}

void fs_app_self_check(fs_app *app)
{
    fs_self_rt *s = &app->self;
    s->checked = false;
    s->error[0] = '\0';
    memset(&s->check, 0, sizeof(s->check));
    if (!s->repo_ok) {
        return;
    }
    bool none = false;
    char *json = fetch_release(app, &none, s->error, sizeof(s->error));
    if (json == NULL && !none) {
        if (s->error[0] == '\0') {
            snprintf(s->error, sizeof(s->error), "%s", FS_TR(app->lang, "out of memory", "sin memoria"));
        }
        fs_log(FS_TR(app->lang, "ERROR checking FirmSync's own release: %s", "ERROR comprobando la versión propia de FirmSync: %s"), s->error);
        return;
    }
    fs_self_decide(s->version, s->as_cia, s->repo, json, &s->check);
    free(json);
    s->checked = true;
    switch (s->check.state) {
    case FS_SELF_AVAILABLE:
        fs_log(FS_TR(app->lang, "FirmSync: running %s, latest %s: update available (%s)", "FirmSync: en ejecución %s, última %s: hay actualización (%s)"), s->version, s->check.release.tag,
               fs_self_asset_name(s->as_cia));
        break;
    case FS_SELF_UP_TO_DATE:
        fs_log(FS_TR(app->lang, "FirmSync: running %s, latest %s: up to date", "FirmSync: en ejecución %s, última %s: al día"), s->version, s->check.release.tag);
        break;
    case FS_SELF_DEV:
        if (s->check.have_release) {
            fs_log(FS_TR(app->lang, "FirmSync: development build %s, latest release %s (never updated automatically)", "FirmSync: compilación de desarrollo %s, última versión %s (nunca se actualiza sola)"), s->version, s->check.release.tag);
        } else {
            fs_log(FS_TR(app->lang, "FirmSync: development build %s, no release published", "FirmSync: compilación de desarrollo %s, sin versión publicada"), s->version);
        }
        break;
    case FS_SELF_NO_RELEASE:
        fs_log(FS_TR(app->lang, "FirmSync: no release published", "FirmSync: sin versión publicada"));
        break;
    case FS_SELF_REFUSED:
        fs_log(FS_TR(app->lang, "FirmSync: release %s refused: %s", "FirmSync: versión %s rechazada: %s"), s->check.release.tag, fs_self_why_message(s->check.why, app->lang));
        break;
    }
}

typedef struct {
    fs_chunk_writer *w;
    fs_sha256_ctx sha;
} sink_t;

static bool sink_write(void *ctx, const uint8_t *data, size_t n)
{
    sink_t *k = ctx;
    fs_sha256_update(&k->sha, data, n);
    return fs_chunk_write(k->w, data, n);
}

static bool fail(fs_app *app, const char *why)
{
    fs_app_notice(app, true, why);
    return false;
}

static bool failf(fs_app *app, const char *fmt, const char *why)
{
    char msg[240];
    snprintf(msg, sizeof(msg), fmt, why);
    return fail(app, msg);
}

/* .3dsx: asset in memory (size and digest checked), then the safe write over the running file. */
static bool update_3dsx(fs_app *app, fs_net_progress progress, void *ctx)
{
    const fs_release_t *r = &app->self.check.release;
    const char *dest = app->self_argv0;
    char err[240] = "";
    fs_config_error_t derr = {0, ""};
    if (!fs_config_check_self_destination(&app->cfg, dest, app->lang, &derr)) { /* a second look, right before writing */
        return failf(app, FS_TR(app->lang, "FirmSync was not updated: %s", "FirmSync no se actualizó: %s"), derr.message);
    }
    uint8_t *body = NULL;
    size_t len = 0;
#ifdef FIRMSYNC_FAKE_SELF_RELEASE
    (void)progress;
    (void)ctx;
    if (!fs_read_file(FAKE_DIR "/" FS_SELF_ASSET_3DSX, FS_ASSET_MAX_SIZE, &body, &len)) {
        return fail(app, FS_TR(app->lang, "FirmSync was not updated: no test asset file.", "FirmSync no se actualizó: no hay archivo de prueba."));
    }
#else
    fs_net_response resp;
    if (!fs_net_get(r->asset_url, NULL, false, FS_ASSET_MAX_SIZE, progress, ctx, &resp, app->lang, err, sizeof(err))) {
        return failf(app, FS_TR(app->lang, "FirmSync was not updated: %s", "FirmSync no se actualizó: %s"), err);
    }
    if (resp.status != 200) {
        snprintf(err, sizeof(err), FS_TR(app->lang, "the download answered HTTP %ld.", "la descarga respondió HTTP %ld."), resp.status);
        fs_net_free(&resp);
        return failf(app, FS_TR(app->lang, "FirmSync was not updated: %s", "FirmSync no se actualizó: %s"), err);
    }
    body = resp.body;
    len = resp.len;
#endif
    bool ok = false;
    uint8_t digest[FS_SHA256_SIZE];
    fs_sha256(body, len, digest);
    if (len != r->asset_size) {
        fail(app, FS_TR(app->lang, "FirmSync was not updated: the downloaded size does not match GitHub's.", "FirmSync no se actualizó: el tamaño descargado no coincide con el de GitHub."));
    } else if (memcmp(digest, r->asset_sha256, FS_SHA256_SIZE) != 0) {
        fail(app, FS_TR(app->lang, "FirmSync was not updated: the downloaded SHA-256 does not match GitHub's.", "FirmSync no se actualizó: el SHA-256 descargado no coincide con el de GitHub."));
    } else {
        fs_write_req req = {dest, body, len, FS_KIND_3DSX, r->asset_sha256, app->cfg.dry_run, app->lang};
        ok = fs_safe_write(&req, err, sizeof(err));
        if (!ok) {
            failf(app, FS_TR(app->lang, "FirmSync was not updated: %s", "FirmSync no se actualizó: %s"), err);
        }
    }
#ifdef FIRMSYNC_FAKE_SELF_RELEASE
    free(body);
#else
    fs_net_free(&resp);
#endif
    return ok;
}

/* CIA: streamed to tmp (size and digest), then AM through fs_cia_install with self_update (own title only). */
static bool update_cia(fs_app *app, fs_net_progress progress, void *ctx)
{
    const fs_release_t *r = &app->self.check.release;
    char err[260] = "";
    sink_t sink;
    sink.w = fs_chunk_open(SELF_TMP_CIA, app->lang, err, sizeof(err));
    if (sink.w == NULL) {
        return failf(app, FS_TR(app->lang, "FirmSync was not updated: %s", "FirmSync no se actualizó: %s"), err);
    }
    fs_sha256_init(&sink.sha);
    size_t got = 0;
#ifdef FIRMSYNC_FAKE_SELF_RELEASE
    (void)progress;
    (void)ctx;
    uint8_t *data = NULL;
    size_t dlen = 0;
    bool ok = fs_read_file(FAKE_DIR "/" FS_SELF_ASSET_CIA, FS_CIA_MAX_SIZE, &data, &dlen) && sink_write(&sink, data, dlen);
    got = dlen;
    free(data);
    if (!ok) {
        snprintf(err, sizeof(err), "%s", FS_TR(app->lang, "no test asset file", "no hay archivo de prueba"));
    }
#else
    bool ok = fs_net_download(r->asset_url, fs_asset_size_cap(r->asset_name), progress, ctx, sink_write, &sink, &got, app->lang, err, sizeof(err));
#endif
    if (!fs_chunk_close(sink.w, ok) && ok) {
        ok = false;
        snprintf(err, sizeof(err), "%s", FS_TR(app->lang, "could not finish writing the CIA to the SD card.", "no se pudo terminar de escribir el CIA en la tarjeta SD."));
    }
    if (!ok) {
        return failf(app, FS_TR(app->lang, "FirmSync was not updated: %s", "FirmSync no se actualizó: %s"), err);
    }
    uint8_t digest[FS_SHA256_SIZE];
    fs_sha256_final(&sink.sha, digest);
    const char *why = NULL;
    if (got != r->asset_size) {
        why = FS_TR(app->lang, "the downloaded size does not match GitHub's.", "el tamaño descargado no coincide con el de GitHub.");
    } else if (memcmp(digest, r->asset_sha256, FS_SHA256_SIZE) != 0) {
        why = FS_TR(app->lang, "the downloaded SHA-256 does not match GitHub's.", "el SHA-256 descargado no coincide con el de GitHub.");
    }
    if (why != NULL) {
        fs_remove_tmp_file(SELF_TMP_CIA);
        return failf(app, FS_TR(app->lang, "FirmSync was not updated: %s", "FirmSync no se actualizó: %s"), why);
    }
    fs_cia_install_req req = {SELF_TMP_CIA, app->cfg.dry_run, false, app->lang, true}; /* never delete-first; own title only */
    fs_cia_install_result res;
    ok = fs_cia_install(&req, &res, err, sizeof(err));
    fs_remove_tmp_file(SELF_TMP_CIA);
    if (!ok && res.needs_reinstall) { /* the same or a newer FirmSync is installed: end here, no question is ever asked for FirmSync itself */
        return fail(app, FS_TR(app->lang, "FirmSync was not updated: that version, or a newer one, is already installed.", "FirmSync no se actualizó: esa versión, o una más nueva, ya está instalada."));
    }
    if (!ok) {
        return failf(app, FS_TR(app->lang, "FirmSync was not updated: %s", "FirmSync no se actualizó: %s"), err);
    }
    return true;
}

bool fs_app_self_update(fs_app *app, fs_net_progress progress, void *ctx)
{
    fs_self_rt *s = &app->self;
    if (!fs_app_self_available(app)) {
        return fail(app, s->off[0] != '\0' ? s->off : FS_TR(app->lang, "There is no FirmSync update to install.", "No hay ninguna actualización de FirmSync que instalar."));
    }
    s->installed = false;
    bool ok = s->as_cia ? update_cia(app, progress, ctx) : update_3dsx(app, progress, ctx);
    if (!ok) {
        return false;
    }
    char msg[240];
    if (app->cfg.dry_run) {
        snprintf(msg, sizeof(msg), FS_TR(app->lang, "Dry run: FirmSync %s was downloaded and checked; nothing was written.", "Simulacro: FirmSync %s se descargó y se comprobó; no se escribió nada."), s->check.release.tag);
        fs_app_notice(app, false, msg);
        return true;
    }
    s->installed = true;
    snprintf(msg, sizeof(msg), FS_TR(app->lang, "FirmSync %s installed. Restart FirmSync to use it.", "FirmSync %s instalado. Reinicia FirmSync para usarlo."), s->check.release.tag);
    fs_app_notice(app, false, msg);
    return true;
}
