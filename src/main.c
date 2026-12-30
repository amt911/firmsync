// FirmSync — milestone 4: check and download updates. The citro2d screens (src/ui.c) are the
// interface; if they cannot start, the old text console below keeps the app usable.
#ifndef FIRMSYNC_UI_DEMO /* the UI demo (src/ui_demo.c) brings its own main */
#include <3ds.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include "app.h"
#include "core/check_progress.h"
#include "core/ctrnand_text.h"
#include "core/msgfmt.h"
#include "core/perf.h"
#include "core/text.h"
#include "core/udb_search.h"
#include "core/ui_layout.h"
#include "core/ui_view.h"
#include "core/ui_view_gm9.h"
#include "log.h"
#include "net.h"
#include "sound.h"
#include "ui/ui.h"
#include "version.h"
#include "work.h"

typedef struct {
    PrintConsole top, bottom;
    int last_permille;
    fs_lang lang;
} screens;

/* printf through the CP437 converter: the console font has no UTF-8. */
static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *fmt, ...)
{
    char utf8[512], cp437[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(utf8, sizeof(utf8), fmt, ap);
    va_end(ap);
    fs_utf8_to_cp437(utf8, cp437, sizeof(cp437));
    fputs(cp437, stdout);
}

static const char *status_text(const fs_comp *c, fs_lang lang)
{
    switch (c->status) {
    case FS_CS_UNKNOWN: return FS_TR(lang, "not checked", "sin comprobar");
    case FS_CS_UP_TO_DATE: return FS_TR(lang, "up to date", "al día");
    case FS_CS_UPDATE:
        return c->latest.version_known ? FS_TR(lang, "update available", "actualización disponible")
                                       : FS_TR(lang, "unknown version", "versión desconocida");
    case FS_CS_DOWNLOADED: return FS_TR(lang, "downloaded and verified", "descargada y verificada");
    case FS_CS_ERROR: return FS_TR(lang, "error", "error");
    }
    return "?";
}

static void draw(screens *s, const fs_app *app)
{
    const fs_lang l = app->lang;
    char v[24];
    consoleSelect(&s->top);
    consoleClear();
    say("FirmSync v%s\n", FIRMSYNC_VERSION);
    say("--------------------------------------------------\n");
    if (app->luma_running) {
        fs_version_format(&app->running, v, sizeof(v));
        say(FS_TR(l, "Running Luma3DS: %s\n\n", "Luma3DS en ejecución: %s\n\n"), v);
    } else {
        say("%s", FS_TR(l, "Running Luma3DS: not detected\n\n", "Luma3DS en ejecución: no detectado\n\n"));
    }
    for (int i = 0; i < 2; i++) {
        const fs_comp *c = &app->comps[i];
        if (!c->enabled) {
            say(FS_TR(l, "%-9s disabled in config.ini\n\n", "%-9s desactivado en config.ini\n\n"), c->name);
            continue;
        }
        if (c->have_sd) {
            fs_version_format(&c->sd, v, sizeof(v));
        } else {
            snprintf(v, sizeof(v), "%s", FS_TR(l, "not found", "no encontrada"));
        }
        say("%-9s SD: %s", c->name, v);
        if (c->checked) {
            say(FS_TR(l, "   latest: %s", "   última: %s"), c->latest.tag);
        }
        say("\n          %s\n", status_text(c, l));
        if (c->status == FS_CS_ERROR && c->error[0]) {
            say("          %.80s\n", c->error);
        }
        say("\n");
    }
    if (app->cfg.napps > 0) { /* no install from the text console: the list only */
        say("%s", FS_TR(l, "Apps:\n", "Apps:\n"));
        for (size_t i = 0; i < app->cfg.napps && i < 6; i++) {
            const fs_app_rt *rt = &app->apps[i];
            const char *st = !app->cfg.apps[i].enabled ? FS_TR(l, "disabled", "desactivada")
                             : rt->failed             ? FS_TR(l, "error", "error")
                             : rt->checked            ? fs_app_status_message(rt->status, l)
                                                      : FS_TR(l, "not checked", "sin comprobar");
            say("  %-24.24s %s\n", app->cfg.apps[i].name, st);
        }
        if (app->cfg.napps > 6) {
            say(FS_TR(l, "  ... and %d more\n", "  ... y %d más\n"), (int)app->cfg.napps - 6);
        }
        say("\n");
    } else if (app->apps_error[0]) {
        say("%.100s\n\n", app->apps_error);
    }
    if (app->rate_remaining >= 0) {
        say(FS_TR(l, "GitHub: %d requests left this hour\n", "GitHub: %d consultas libres esta hora\n"),
            app->rate_remaining);
    }
    say("--------------------------------------------------\n");
    say("%s", FS_TR(l, "(A) Check for updates\n(B) Download the updates to tmp/\n",
                    "(A) Comprobar actualizaciones\n(B) Descargar las actualizaciones a tmp/\n"));
    say("%s", FS_TR(l, "(SELECT) Log  (R) Español  (START) Exit\n",
                    "(SELECT) Registro  (R) English  (START) Salir\n"));

    consoleSelect(&s->bottom);
    consoleClear();
    if (app->message[0]) {
        say("%s%s\n", app->message_is_error ? "ERROR: " : "", app->message);
    }
}

static bool on_progress(void *ctx, uint64_t done, uint64_t total)
{
    screens *s = ctx;
    int permille = total > 0 ? (int)(done * 1000 / total) : 0;
    if (permille / 50 != s->last_permille / 50) { /* every 5 % */
        s->last_permille = permille;
        consoleSelect(&s->bottom);
        say(FS_TR(s->lang, "\rDownloading... %3d %%  (%llu / %llu KB)", "\rDescargando... %3d %%  (%llu / %llu KB)"),
            permille / 10, (unsigned long long)(done / 1024), (unsigned long long)(total / 1024));
        gfxFlushBuffers();
        gfxSwapBuffers();
    }
    return aptMainLoop();
}

static void show_log(screens *s, fs_lang lang)
{
    char *lines[28];
    int n = fs_log_tail(lines, 28);
    consoleSelect(&s->top);
    consoleClear();
    for (int i = 0; i < n; i++) {
        say("%.49s\n", lines[i]);
    }
    fs_log_free_lines(lines, n);
    consoleSelect(&s->bottom);
    consoleClear();
    say("%s", FS_TR(lang, "Log: sdmc:/3ds/firmsync/log.txt\nPress B to go back.\n",
                    "Registro: sdmc:/3ds/firmsync/log.txt\nPulsa B para volver.\n"));
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_B) {
            break;
        }
        gspWaitForVBlank();
    }
}

static void download_all(screens *s, fs_app *app)
{
    for (int i = 0; i < 2; i++) {
        if (app->comps[i].enabled && app->comps[i].status == FS_CS_UPDATE) {
            s->last_permille = -100;
            s->lang = app->lang;
            consoleSelect(&s->bottom);
            say("\n%s %s\n", app->comps[i].name, app->comps[i].latest.tag);
            fs_app_download(app, i, on_progress, s);
        }
    }
}

/* The text-console interface: the fallback when the citro2d screens cannot start. */
static void run_console(fs_app *app_p)
{
    fs_app *app_ = app_p;
    gfxInitDefault();
    screens s;
    memset(&s, 0, sizeof(s));
    consoleInit(GFX_TOP, &s.top);
    consoleInit(GFX_BOTTOM, &s.bottom);
    draw(&s, app_);

#ifdef FIRMSYNC_AUTORUN
    fs_app_check(app_);
    download_all(&s, app_);
    draw(&s, app_);
#endif

    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown();
        if (down & KEY_START) {
            break;
        }
        if (down & KEY_A) {
            consoleSelect(&s.bottom);
            say("%s", FS_TR(app_->lang, "Checking...\n", "Comprobando...\n"));
            fs_app_check(app_);
            draw(&s, app_);
        } else if (down & KEY_B) {
            download_all(&s, app_);
            draw(&s, app_);
        } else if (down & KEY_R) {
            fs_app_set_language(app_, app_->lang == FS_LANG_ES ? FS_LANG_EN : FS_LANG_ES);
            draw(&s, app_);
        } else if (down & KEY_SELECT) {
            show_log(&s, app_->lang);
            draw(&s, app_);
        }
        gspWaitForVBlank();
    }
    gfxExit();
}

/* ---- the citro2d interface ------------------------------------------------------------------- */

typedef struct {
    fs_ui *ui;
    fs_app *app;
    fs_ui_view view;
    fs_ui_model model;
    char sd[2][24];
    char running[24];
    char ctrnand[2][64]; /* the CTRNAND line of each card (milestone 6) */
    fs_cue_gate cues;   /* which error message has already sounded */
    unsigned shown_seq; /* app->message_seq of the last long error already shown in full */
    char source_label[FS_UI_MAX_APPS][24]; /* "GitHub 3DSX+CIA" per app row */
    char label[64];
    bool counting; /* the label is on_busy_tick's count of files */
    const char *busy_msg; /* shown instead of app->message while an operation runs */
    bool busy;
    int page;     /* 0 = Firmware, 1 = Apps */
    int selected; /* Apps page: highlighted row */
    int scroll;   /* Apps page: first visible row */
    int permille;
    bool spinner;   /* a check is running: spinner and hint */
    char hint[24];  /* "B: cancel" */
    u64 check_ms;   /* last redraw from the net callback */
    u64 nav_ms;     /* last page or selection move made while busy (redraws faster for a moment) */
    u64 drawn_ms;   /* when the last frame ended, and how long it took */
    u32 draw_cost;
    bool go_home;   /* HOME was pressed during a request, which it cancels: leave once the operation has ended */
    bool cancelled; /* the user cancelled the download of the operation that is running */
    fs_perf perf;   /* the check that is running: its time and longest pause go to the log */
    bool ptmu; /* ptmuInit worked */
    int battery;
    bool charging;
    int wifi;
} session;

static void sys_refresh(session *s)
{
    s->wifi = osGetWifiStrength();
    s->battery = -1;
    s->charging = false;
    if (!s->ptmu) {
        return;
    }
    static const int bucket[6] = {5, 20, 40, 60, 80, 100}; /* PTMU level 0-5 */
    u8 level = 0, charge = 0;
    Result rc = PTMU_GetBatteryLevel(&level);
    if (R_SUCCEEDED(rc) && level < 6) {
        s->battery = bucket[level];
    }
    rc = PTMU_GetBatteryChargeState(&charge);
    s->charging = R_SUCCEEDED(rc) && charge != 0;
}

static fs_uv_status view_status(fs_comp_status st)
{
    switch (st) {
    case FS_CS_UP_TO_DATE: return FS_UV_UP_TO_DATE;
    case FS_CS_UPDATE: return FS_UV_UPDATE;
    case FS_CS_DOWNLOADED: return FS_UV_DOWNLOADED;
    case FS_CS_ERROR: return FS_UV_ERROR;
    case FS_CS_UNKNOWN: break;
    }
    return FS_UV_UNKNOWN;
}

static void build_model(session *s)
{
    const fs_app *app = s->app;
    fs_ui_view *v = &s->view;
    memset(v, 0, sizeof(*v));
    v->lang = app->lang;
    v->version = FIRMSYNC_VERSION;
    v->battery_percent = s->battery;
    v->charging = s->charging;
    v->wifi_bars = s->wifi;
    for (int i = 0; i < 2; i++) {
        const fs_comp *c = &app->comps[i];
        fs_uv_comp *vc = &v->comps[i];
        s->sd[i][0] = '\0';
        if (c->have_sd) {
            fs_version_format(&c->sd, s->sd[i], sizeof(s->sd[i]));
        }
        vc->enabled = c->enabled;
        vc->title = c->name;
        vc->have_sd = c->have_sd;
        vc->sd_version = s->sd[i];
        vc->checked = c->checked;
        vc->latest_tag = c->latest.tag;
        vc->status = view_status(c->status);
        vc->latest_version_known = c->latest.version_known;
        vc->error = c->error;
        vc->folder_files = -1;
        bool cn_ok = false;
        if (fs_app_cn_note(app, i, s->ctrnand[i], sizeof(s->ctrnand[i]), &cn_ok)) {
            vc->ctrnand = s->ctrnand[i];
            vc->ctrnand_ok = cn_ok;
        }
    }
    v->sync_offered = fs_app_cn_offered(app);
    s->running[0] = '\0';
    if (app->luma_running) {
        fs_version_format(&app->running, s->running, sizeof(s->running));
        v->luma_running = s->running;
    }
    v->rate_remaining = app->rate_remaining;
    v->minutes_since_check = -1;
    if (app->last_check != 0) {
        time_t now = time(NULL);
        v->minutes_since_check = now > app->last_check ? (int)((now - app->last_check) / 60) : 0;
    }
    v->page = s->page;
    v->napps = (int)app->cfg.napps > FS_UI_MAX_APPS ? FS_UI_MAX_APPS : (int)app->cfg.napps;
    for (int i = 0; i < v->napps; i++) {
        const fs_app_entry_t *e = &app->cfg.apps[i];
        const fs_app_rt *rt = &app->apps[i];
        fs_uv_app *va = &v->apps[i];
        va->enabled = e->enabled;
        va->name = e->name;
        va->source = fs_ui_source_format_label(fs_source_label(e->source.kind), (e->format == FS_APP_FMT_CIA || e->format == FS_APP_FMT_BOTH) && (rt->has_cia || !rt->checked),
                                               (e->format == FS_APP_FMT_3DSX || e->format == FS_APP_FMT_BOTH) && (rt->has_3dsx || !rt->checked), s->source_label[i],
                                               sizeof(s->source_label[i]));
        va->present = rt->present;
        va->installed_tag = rt->installed_tag;
        va->latest_tag = rt->checked ? rt->latest.tag : "";
        va->error = rt->error;
        if (rt->failed) {
            va->status = FS_UV_APP_ERROR;
        } else if (!rt->checked) {
            va->status = FS_UV_APP_UNCHECKED;
        } else {
            switch (rt->status) {
            case FS_APP_NOT_INSTALLED: va->status = FS_UV_APP_NOT_INSTALLED; break;
            case FS_APP_UP_TO_DATE: va->status = FS_UV_APP_UP_TO_DATE; break;
            case FS_APP_UPDATE: va->status = FS_UV_APP_UPDATE; break;
            case FS_APP_UNKNOWN_VERSION: va->status = FS_UV_APP_UNKNOWN_VERSION; break;
            }
        }
    }
    {
        const fs_self_rt *sr = &app->self;
        v->self = FS_UV_SELF_NONE;
        v->self_tag = sr->check.release.tag;
        v->self_reason = "";
        if (sr->installed) { /* once installed, the pill and the chip go: restart */
        } else if (sr->checked && sr->check.state == FS_SELF_DEV) { /* a development build never updates: its latest release is the news */
            v->self = sr->check.have_release ? FS_UV_SELF_DEV : FS_UV_SELF_DEV_NONE;
        } else if (!sr->enabled) { /* off for this run: say why, never a bare "refused" */
            v->self = FS_UV_SELF_OFF;
            v->self_reason = sr->off;
        } else if (sr->checked) {
            switch (sr->check.state) {
            case FS_SELF_AVAILABLE: v->self = FS_UV_SELF_AVAILABLE; break;
            case FS_SELF_PUBLISHING: v->self = FS_UV_SELF_PUBLISHING; break;
            case FS_SELF_REFUSED:
                v->self = FS_UV_SELF_REFUSED;
                v->self_reason = fs_self_why_message(sr->check.why, app->lang);
                break;
            case FS_SELF_DEV:
            case FS_SELF_NO_RELEASE:
            case FS_SELF_UP_TO_DATE:
            default: break;
            }
        }
    }
    v->app_selected = s->selected;
    v->app_scroll = s->scroll;
    v->apps_error = app->apps_error;
    v->browser_on = app->cfg.universal_db_browser;
    v->sound_on = app->cfg.sound;
    v->nmissing = (int)fs_app_missing(app, NULL, 0);
    v->nupdates = (int)fs_app_updates(app, NULL, 0);
    v->can_check = app->cfg_ok && app->net_ready;
    v->busy = s->busy;
    v->message = s->busy_msg != NULL ? s->busy_msg : app->message;
    v->message_is_error = s->busy_msg != NULL ? false : app->message_is_error;
    v->progress_permille = s->busy ? s->permille : -1;
    v->progress_label = s->label;
    v->progress_spinner = s->busy && s->spinner;
    v->progress_hint = s->busy && s->hint[0] != '\0' ? s->hint : NULL;
    fs_ui_build_model(v, &s->model);
    s->selected = s->model.app_selected; /* the builder clamps and scrolls */
    s->scroll = s->model.app_scroll;
}

static void present(session *s)
{
    const u64 from = osGetTime();
    build_model(s);
    fs_ui_draw(s->ui, &s->model);
    s->drawn_ms = osGetTime();
    s->draw_cost = (u32)(s->drawn_ms - from);
    fs_perf_frame(&s->perf, s->drawn_ms);
}

static void perf_begin(session *s, const char *step)
{
    fs_net_stats old;
    fs_net_stats_take(&old); /* requests made before this one are not its own */
    fs_perf_begin(&s->perf, osGetTime(), step);
}

/* One line for log.txt: how long `what` took and its longest pause between two frames. */
static void perf_end(session *s, const char *what)
{
    fs_net_stats st;
    char line[200];
    fs_net_stats_take(&st);
    fs_perf_line(&s->perf, osGetTime(), what, st.requests, st.connections, st.connect_ms, line, sizeof(line));
    fs_log("%s", line);
}

/* A blocking operation is about to start: show it once, because nothing redraws during it. */
static void begin_busy(session *s, const char *msg, int permille)
{
    s->busy = true;
    s->cancelled = false;
    (void)aptCheckHomePressRejected(); /* libctru keeps a press refused during an earlier write: not meant for this operation */
    s->busy_msg = msg;
    s->permille = permille;
    present(s); /* the caller sets s->label first, so this first frame is not empty */
}

static void end_busy(session *s)
{
    s->busy = false;
    s->busy_msg = NULL;
    s->permille = -1;
    s->label[0] = '\0';
    s->spinner = false;
    s->hint[0] = '\0';
}

typedef struct {
    session *s;
    const char *name;
    u64 last_ms;
    bool cancelled;
} progress_ctx;

/* Megabytes with one decimal, in the language's own separator. */
static void mb_text(fs_lang lang, uint64_t bytes, char *out, size_t n)
{
    uint64_t tenths = bytes * 10 / (1024 * 1024);
    snprintf(out, n, "%llu%c%llu", (unsigned long long)(tenths / 10), lang == FS_LANG_ES ? ',' : '.',
             (unsigned long long)(tenths % 10));
}

/* While an operation runs: the progress callbacks call this to let the page and the Apps selection move
 * (fs_ui_pick_busy: nothing else starts). Returns the keys pressed in this scan, so a caller can still see B.
 * Operations work on the index they were given, never on s->selected read later. */
static u32 busy_nav(session *s)
{
    hidScanInput();
    u32 down = fs_ui_nav_keys(hidKeysDown(), hidKeysDownRepeat());
    touchPosition tp = {0, 0};
    bool touched = (down & KEY_TOUCH) != 0;
    if (touched)
        hidTouchRead(&tp);
    fs_ui_action act = fs_ui_pick_busy(down, touched, tp.px, tp.py);
    const int page = s->page, selected = s->selected;
    switch (act) {
    case FS_UI_ACT_PAGE_FIRMWARE:
    case FS_UI_ACT_PAGE_APPS:
        s->page = act == FS_UI_ACT_PAGE_APPS;
        break;
    case FS_UI_ACT_SELECT_UP:
    case FS_UI_ACT_SELECT_DOWN:
        if (s->page == 1)
            s->selected = fs_ui_select_move(s->selected, s->model.napps, act == FS_UI_ACT_SELECT_UP ? -1 : 1);
        break;
    default:
        return down;
    }
    fs_ui_press(s->ui, act);
    fs_sound_play(fs_cue_action(act, s->page != page || s->selected != selected));
    s->nav_ms = osGetTime();
    present(s); /* the move shows at once, whatever the redraw rate */
    return down;
}

/* The redraw rate while busy leaves at least half of the processor to the worker, except for a moment after a move. */
static bool busy_redraw_due(const session *s, u64 last_ms)
{
    return fs_perf_redraw_due(osGetTime(), s->nav_ms, last_ms, s->drawn_ms, s->draw_cost);
}

/* During a request: B, HOME (refused by the system meanwhile, src/net.c) or the system closing the app. `keys`: this scan's. */
static bool wants_out(session *s, u32 keys)
{
    if (aptCheckHomePressRejected()) {
        s->go_home = true;
    }
    return !aptMainLoop() || s->go_home || (keys & KEY_B) != 0;
}

/* Gone to the HOME Menu, by this or another press: not again on the way back. */
static void on_apt_home(APT_HookType what, void *ctx)
{
    if (what == APTHOOK_ONSUSPEND) {
        ((session *)ctx)->go_home = false;
    }
}

static bool on_ui_progress(void *ctx, uint64_t done, uint64_t total)
{
    progress_ctx *p = ctx;
    session *s = p->s;
    if (p->cancelled || wants_out(s, busy_nav(s))) { /* it sticks: the next file of the same operation does not start either */
        if (!p->cancelled) {
            p->cancelled = s->cancelled = true;
            snprintf(s->label, sizeof(s->label), "%s", FS_TR(s->app->lang, "Cancelling…", "Cancelando…"));
            s->hint[0] = '\0';
            present(s);
        }
        return false;
    }
    u64 now = osGetTime();
    if (busy_redraw_due(s, p->last_ms) || (total > 0 && done >= total)) { /* bounded redraw rate */
        char a[16], b[16];
        p->last_ms = now;
        mb_text(s->app->lang, done, a, sizeof(a));
        mb_text(s->app->lang, total, b, sizeof(b));
        s->permille = total > 0 ? (int)(done * 1000 / total) : 0;
        if (total > 0) {
            snprintf(s->label, sizeof(s->label), FS_TR(s->app->lang, "Downloading %s… %s / %s MB", "Descargando %s… %s / %s MB"),
                     p->name, a, b);
        } else { /* (the size is not known) */
            snprintf(s->label, sizeof(s->label), FS_TR(s->app->lang, "Downloading %s… %s MB", "Descargando %s… %s MB"), p->name, a);
        }
        snprintf(s->hint, sizeof(s->hint), "%s", FS_TR(s->app->lang, "B: cancel", "B: cancelar"));
        present(s);
    }
    if (total > 0 && done >= total) {
        s->hint[0] = '\0'; /* what follows is not a request: B does nothing */
    }
    return true;
}

/* B or closing during a check: read the keys now (the main loop is not running). True from then on. */
static bool check_wants_cancel(session *s)
{
    const u32 keys = busy_nav(s);
    if (wants_out(s, keys) && !s->app->check_cancelled) {
        s->app->check_cancelled = true;
        fs_sound_play((keys & KEY_B) != 0 ? FS_CUE_BACK : FS_CUE_NONE);
        snprintf(s->label, sizeof(s->label), "%s", FS_TR(s->app->lang, "Cancelling…", "Cancelando…"));
        s->hint[0] = '\0';
    }
    return s->app->check_cancelled;
}

/* A redraw while a request waits; nothing once the system has asked the app to close. */
static void present_waiting(session *s)
{
    if (!aptShouldClose() && busy_redraw_due(s, s->check_ms)) {
        s->check_ms = osGetTime();
        present(s);
    }
}

static void show_check_hint(session *s)
{
    s->spinner = true;
    snprintf(s->hint, sizeof(s->hint), "%s", FS_TR(s->app->lang, "B: cancel", "B: cancelar"));
}

static bool on_check_step(void *ctx, int done, int total, const char *name)
{
    session *s = ctx;
    if (check_wants_cancel(s))
        return false;
    fs_perf_step(&s->perf, name);
    fs_check_step_label(s->app->lang, name, done, total, s->label, sizeof(s->label));
    s->permille = fs_check_permille(done - 1, total);
    show_check_hint(s);
    present(s);
    return true;
}

/* While a long read or hash runs on the worker outside a check. Nothing to do when no operation is shown as running. */
static void on_busy_tick(void *ctx)
{
    session *s = ctx;
    if (s->busy) {
        if (s->app->work_total > 0) {
            s->permille = (int)(s->app->work_done * 1000ull / s->app->work_total);
            snprintf(s->label, sizeof(s->label), FS_TR(s->app->lang, "Files: %u of %u…", "Archivos: %u de %u…"), s->app->work_done, s->app->work_total);
            s->counting = true;
        } else if (s->counting) { /* the count is over and the work is not */
            snprintf(s->label, sizeof(s->label), "%s", FS_TR(s->app->lang, "Checking the SD card…", "Comprobando la SD…"));
            s->counting = false;
        }
        (void)busy_nav(s);
        (void)aptMainLoop();
        present_waiting(s);
    }
}

static bool on_check_net(void *ctx, uint64_t done, uint64_t total)
{
    (void)done;
    (void)total;
    session *s = ctx;
    bool cancel = check_wants_cancel(s);
    present_waiting(s); /* also after a cancel, until the request has ended */
    return !cancel;
}

/* The check of an app that has just been added: the screen stays alive, but B does not cancel it. */
static bool on_added_net(void *ctx, uint64_t done, uint64_t total)
{
    (void)done;
    (void)total;
    session *s = ctx;
    const bool out = wants_out(s, busy_nav(s) & ~KEY_B);
    present_waiting(s);
    return !out;
}

static void ui_keep_questions(session *s, int only);

static void ui_check(session *s)
{
    perf_begin(s, "start");
    begin_busy(s, FS_TR(s->app->lang, "Checking…", "Comprobando…"), -1);
    s->app->check_step = on_check_step;
    s->app->check_net = on_check_net;
    s->app->check_ctx = s; /* both callbacks take the session */
    s->check_ms = 0;
    fs_app_check(s->app);
    s->app->check_step = NULL;
    s->app->check_net = NULL;
    s->app->check_ctx = NULL;
    s->hint[0] = '\0'; /* what follows is short and local: B no longer cancels anything */
    snprintf(s->label, sizeof(s->label), "%s", FS_TR(s->app->lang, "Reading the SD and CTRNAND…", "Leyendo la SD y la CTRNAND…"));
    fs_perf_step(&s->perf, "CTRNAND");
    fs_app_cn_check(s->app); /* read-only look at CTRNAND for the card lines */
    fs_perf_step(&s->perf, "kept settings");
    fs_app_keep_sync(s->app, -1); /* kept settings: the SD only, so it runs even when the network part failed */
    perf_end(s, "check");
    end_busy(s);
    ui_keep_questions(s, -1);
}

/* Y on the Firmware page: copy the SD files to CTRNAND (src/app_ctrnand.c asks through this). */
static bool cn_ask(void *vs, const char *title, const char *const *lines, int n, bool danger)
{
    session *s = vs;
    build_model(s);
    return fs_ui_confirm(s->ui, &s->model, title, lines, n, danger);
}

static void ui_sync_ctrnand(session *s)
{
    fs_app_cn_sync(s->app, cn_ask, NULL, s); /* checks again, asks per file, writes, and says the result in the app message */
}

static void ui_download(session *s, int i)
{
    progress_ctx p = {s, s->app->comps[i].name, 0, false};
    snprintf(s->label, sizeof(s->label), FS_TR(s->app->lang, "Downloading %s…", "Descargando %s…"), p.name);
    begin_busy(s, FS_TR(s->app->lang, "Downloading from GitHub. Do not turn off the console.",
                        "Descargando de GitHub. No apagues la consola."), 0);
    fs_app_download(s->app, i, on_ui_progress, &p);
    end_busy(s);
}

/* "Download Luma3DS": download, then (when everything validated) one confirmation and the install on the SD. A second
 * question follows when the release is older, the same version with other bytes, or its version is not understood; a
 * boot.firm on the SD that is not Luma is refused unless the user says "replace anyway" (then the install confirmation is a
 * danger one: two questions). `auto_yes` (test builds only) answers the install questions itself, never the refusal. */
/* The main question before installing `tag` of `name`. For an update it also offers the author's notes (`notes`; NULL: a first install). */
static bool ask_install(session *s, const char *title, const char *const *lines, int n, bool danger, const char *name, const char *tag,
                        const fs_notes *notes)
{
    if (notes == NULL) {
        return fs_ui_confirm(s->ui, &s->model, title, lines, n, danger);
    }
    char heading[FS_APP_NAME_MAX + FS_TAG_MAX + 32];
    snprintf(heading, sizeof(heading), FS_TR(s->app->lang, "What's new in %s %s", "Novedades de %s %s"), name, tag);
    char *plain = fs_notes_plain(notes, s->app->lang);
    bool yes = fs_ui_confirm_notes(s->ui, &s->model, title, lines, n, danger, heading, plain);
    free(plain);
    return yes;
}

static void ui_luma(session *s, bool auto_yes)
{
    fs_app *app = s->app;
    ui_download(s, 0);
    if (app->comps[0].status != FS_CS_DOWNLOADED) {
        return; /* the reason is on the bottom screen */
    }
    fs_luma_job *job = calloc(1, sizeof(*job)); /* holds the files: off the stack */
    if (job == NULL) {
        fs_app_notice(app, true, FS_TR(app->lang, "Luma3DS: out of memory.", "Luma3DS: sin memoria."));
        return;
    }
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    const char *shown[FS_UI_CONFIRM_MAX_LINES];
    if (!fs_app_luma_prepare(app, false, job)) {
        free(job);
        return;
    }
    if (job->plan.verdict == FS_LUMA_NOT_LUMA) {
        int n = fs_ui_build_notluma_confirm(app->lang, &job->plan, title, sizeof(title), lines);
        for (int k = 0; k < n; k++) {
            shown[k] = lines[k];
        }
        build_model(s);
        if (auto_yes || !fs_ui_confirm(s->ui, &s->model, title, shown, n, true)) {
            fs_app_notice(app, true, fs_luma_verdict_message(FS_LUMA_NOT_LUMA, app->lang));
            fs_app_luma_job_free(job);
            free(job);
            return;
        }
        fs_app_luma_job_free(job);
        if (!fs_app_luma_prepare(app, true, job)) {
            free(job);
            return;
        }
    }
    if (job->plan.verdict != FS_LUMA_OK) {
        fs_app_notice(app, job->plan.verdict != FS_LUMA_NOTHING, fs_luma_verdict_message(job->plan.verdict, app->lang));
        fs_app_luma_job_free(job);
        free(job);
        return;
    }
    fs_ui_luma_confirm c = {&job->plan, job->have_sd, job->sd, app->luma_running, app->running, app->cfg.dry_run};
    int n = fs_ui_build_luma_confirm(app->lang, &c, title, sizeof(title), lines);
    for (int k = 0; k < n; k++) {
        shown[k] = lines[k];
    }
    bool go = auto_yes;
    if (!go) {
        build_model(s);
        go = ask_install(s, title, shown, n, job->plan.not_luma_forced, app->comps[0].name, app->comps[0].latest.tag, job->have_sd ? &app->comps[0].notes : NULL);
    }
    if (go && job->plan.ask != FS_LUMA_ASK_NONE && !auto_yes) {
        char question[256];
        fs_luma_ask_text(&job->plan, app->lang, question, sizeof(question));
        n = fs_ui_build_sentence_confirm(FS_TR(app->lang, "Are you sure?", "¿Seguro?"), question, title, sizeof(title), lines);
        for (int k = 0; k < n; k++) {
            shown[k] = lines[k];
        }
        build_model(s);
        go = fs_ui_confirm(s->ui, &s->model, title, shown, n, true);
    }
    if (!go) {
        fs_app_notice(app, false, FS_TR(app->lang, "Luma3DS: cancelled, nothing was written to the SD.", "Luma3DS: cancelado, no se escribió nada en la SD."));
    } else {
        snprintf(s->label, sizeof(s->label), FS_TR(app->lang, "Installing Luma3DS…", "Instalando Luma3DS…"));
        begin_busy(s, FS_TR(app->lang, "Writing to the SD. Do not turn off the console.", "Escribiendo en la SD. No apagues la consola."), -1);
        fs_app_luma_install(app, job);
        fs_app_cn_check(app); /* the SD file changed: the CTRNAND comparison is read again (read-only) */
        end_busy(s);
    }
    fs_app_luma_job_free(job);
    free(job);
}

/* "Download GodMode9": download, then (when everything validated) one confirmation and the install on the SD: the gm9/ files
 * first, the payload last. The second question and the refusal work as in ui_luma. `auto_yes` (test builds only) answers
 * the install questions itself, never the refusal. */
static void ui_gm9(session *s, bool auto_yes)
{
    fs_app *app = s->app;
    ui_download(s, 1);
    if (app->comps[1].status != FS_CS_DOWNLOADED) {
        return; /* the reason is on the bottom screen */
    }
    fs_gm9_job *job = calloc(1, sizeof(*job)); /* holds the plan and the payload: off the stack */
    if (job == NULL) {
        fs_app_notice(app, true, FS_TR(app->lang, "GodMode9: out of memory.", "GodMode9: sin memoria."));
        return;
    }
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    const char *shown[FS_UI_CONFIRM_MAX_LINES];
    if (!fs_app_gm9_prepare(app, false, job)) {
        free(job);
        return;
    }
    if (job->plan.verdict == FS_GM9_V_NOT_GM9) {
        int n = fs_ui_build_notgm9_confirm(app->lang, &job->plan, title, sizeof(title), lines);
        if (n < 0) { /* the fixed lines and the sentence do not fit: fail loudly, never show a question with lines missing */
            fs_app_notice(app, true, FS_TR(app->lang, "GodMode9: the question does not fit the screen; nothing was written.", "GodMode9: la pregunta no cabe en la pantalla; no se escribió nada."));
            fs_app_gm9_job_free(job);
            free(job);
            return;
        }
        for (int k = 0; k < n; k++) {
            shown[k] = lines[k];
        }
        build_model(s);
        if (auto_yes || !fs_ui_confirm(s->ui, &s->model, title, shown, n, true)) {
            fs_app_notice(app, true, fs_gm9_verdict_message(FS_GM9_V_NOT_GM9, app->lang));
            fs_app_gm9_job_free(job);
            free(job);
            return;
        }
        fs_app_gm9_job_free(job);
        if (!fs_app_gm9_prepare(app, true, job)) {
            free(job);
            return;
        }
    }
    if (job->plan.verdict == FS_GM9_V_NOTHING) {
        fs_app_gm9_install(app, job); /* nothing to write: records the tag and hashes (not under a dry run), says so */
        fs_app_gm9_job_free(job);
        free(job);
        return;
    }
    if (job->plan.verdict != FS_GM9_V_OK) {
        fs_app_notice(app, true, fs_gm9_verdict_message(job->plan.verdict, app->lang));
        fs_app_gm9_job_free(job);
        free(job);
        return;
    }
    fs_ui_gm9_confirm c = {&job->plan, job->have_sd, job->sd, app->cfg.dry_run};
    int n = fs_ui_build_gm9_confirm(app->lang, &c, title, sizeof(title), lines);
    for (int k = 0; k < n; k++) {
        shown[k] = lines[k];
    }
    /* `auto_yes` is true only in FIRMSYNC_AUTORUN (test) builds: `make cia` refuses them, they draw TEST BUILD and they are never
     * packaged, so no released build answers these questions by itself. */
    bool go = auto_yes;
    if (!go) {
        build_model(s);
        go = ask_install(s, title, shown, n, job->plan.not_gm9_forced, app->comps[1].name, app->comps[1].latest.tag, job->have_sd ? &app->comps[1].notes : NULL);
    }
    if (go && job->plan.ask != FS_GM9_ASK_NONE && !auto_yes) {
        char question[256];
        fs_gm9_ask_text(&job->plan, app->lang, question, sizeof(question));
        n = fs_ui_build_sentence_confirm(FS_TR(app->lang, "Are you sure?", "¿Seguro?"), question, title, sizeof(title), lines);
        for (int k = 0; k < n; k++) {
            shown[k] = lines[k];
        }
        build_model(s);
        go = fs_ui_confirm(s->ui, &s->model, title, shown, n, true);
    }
    if (!go) {
        fs_app_notice(app, false, FS_TR(app->lang, "GodMode9: cancelled, nothing was written to the SD.", "GodMode9: cancelado, no se escribió nada en la SD."));
    } else {
        snprintf(s->label, sizeof(s->label), FS_TR(app->lang, "Installing GodMode9…", "Instalando GodMode9…"));
        begin_busy(s, FS_TR(app->lang, "Writing to the SD. Do not turn off the console.", "Escribiendo en la SD. No apagues la consola."), -1);
        if (fs_app_gm9_install(app, job) && !app->cfg.dry_run) {
            fs_app_cn_check(app); /* the SD payload changed: the CTRNAND comparison is read again (read-only) */
        }
        end_busy(s);
    }
    fs_app_gm9_job_free(job);
    free(job);
}

#ifdef FIRMSYNC_AUTORUN
static void ui_download_pending(session *s)
{
    for (int i = 0; i < 2; i++) {
        if (s->app->comps[i].enabled && s->app->comps[i].status == FS_CS_UPDATE) {
            if (i == 0) {
#ifdef FIRMSYNC_AUTORUN_CONFIRM
                ui_luma(s, false); /* screenshots: stops at the questions */
#else
                ui_luma(s, true); /* NO confirmation in an autorun build: never ship one */
#endif
            } else {
#ifdef FIRMSYNC_AUTORUN_CONFIRM
                ui_gm9(s, false); /* screenshots: stops at the questions */
#else
                ui_gm9(s, true); /* NO confirmation in an autorun build: never ship one */
#endif
            }
        }
    }
}
#endif

/* Downloads the app's CIA to tmp/ and validates it, so the confirmation can name the title. */
static void ui_prepare_cia(session *s, int i)
{
    progress_ctx p = {s, s->app->cfg.apps[i].name, 0, false};
    snprintf(s->label, sizeof(s->label), FS_TR(s->app->lang, "Downloading %s (CIA)…", "Descargando %s (CIA)…"), p.name);
    begin_busy(s, FS_TR(s->app->lang, "Downloading the CIA. Do not turn off the console.",
                        "Descargando el CIA. No apagues la consola."), 0);
    fs_app_prepare_cia(s->app, i, on_ui_progress, &p);
    end_busy(s);
}

static fs_ui_integrity integrity_of(const fs_release_t *r)
{
    return r->has_digest ? FS_UI_INTEGRITY_SHA256 : r->has_size ? FS_UI_INTEGRITY_SIZE : FS_UI_INTEGRITY_TLS;
}

static void discard_input(void);

/* The three-answer question for the kept settings of app `i` that differ on the SD and in the saved copy. Later (B) writes nothing. */
static void ui_keep_ask_app(session *s, int i)
{
#ifdef FIRMSYNC_AUTORUN
    (void)s; /* a smoke-test build never waits for a button */
    (void)i;
#else
    fs_app *app = s->app;
    char title[96];
    const char *lines[7];
    int n = 0;
    snprintf(title, sizeof(title), FS_TR(app->lang, "%s: settings differ", "%s: los ajustes no coinciden"), app->cfg.apps[i].name);
    fs_app_keep_lines(app, i, lines, 7, &n);
    build_model(s);
    fs_ui_choice_result r = fs_ui_ask_keep(s->ui, &s->model, title, lines, n);
    discard_input();
    fs_keep_choice c = r == FS_UI_CHOICE_FIRST ? FS_KEEP_CHOICE_SAVED : r == FS_UI_CHOICE_SECOND ? FS_KEEP_CHOICE_CONSOLE : FS_KEEP_CHOICE_NONE;
    if (c != FS_KEEP_CHOICE_NONE) {
        begin_busy(s, FS_TR(app->lang, "Syncing settings…", "Sincronizando ajustes…"), -1);
    }
    fs_app_keep_resolve(app, i, c);
    if (c != FS_KEEP_CHOICE_NONE) {
        end_busy(s);
    }
#endif
}

/* Asks for every app (or only app `only` when >= 0) that has a kept-settings question waiting. */
static void ui_keep_questions(session *s, int only)
{
    if (s->go_home) {
        return; /* HOME was pressed: leave first. The next check asks again */
    }
    int apps[FS_APPS_MAX];
    int n = fs_app_keep_conflicts(s->app, apps, FS_APPS_MAX);
    for (int k = 0; k < n; k++) {
        if (only < 0 || apps[k] == only) {
            ui_keep_ask_app(s, apps[k]);
        }
    }
}

/* How installing one app ended. */
typedef enum {
    INST_DONE,     /* installed */
    INST_PARTIAL,  /* installed, but not all of it: its extra files or its record failed (said on screen and in the log) */
    INST_DECLINED, /* the user said No / B */
    INST_FAILED,   /* it failed for a reason that only concerns this app */
    INST_BROKEN,   /* the reinstall the user said yes to failed: AM may have removed the old copy, and the message on screen says what to do */
    INST_STOP,     /* it failed for a reason every other app would hit too: see app->fail_kind */
} inst_result;

static inst_result failed_result(const fs_app *app)
{
    return app->fail_kind == FS_FAIL_NONE || app->fail_kind == FS_FAIL_APP ? INST_FAILED : INST_STOP;
}

/* The second question: AM refused because that version (or a newer one) is installed. */
static inst_result ui_ask_reinstall(session *s, int i)
{
    const fs_app_entry_t *e = &s->app->cfg.apps[i];
    const fs_app_rt *rt = &s->app->apps[i];
    char title[48], lines[5][FS_UI_CONFIRM_LINE_MAX];
    const char *shown[5] = {lines[0], lines[1], lines[2], lines[3], lines[4]};
    fs_ui_build_reinstall_confirm(s->app->lang, e->name, rt->cia_title_id, rt->cia_title_version, title, sizeof(title), lines);
    build_model(s);
    if (fs_ui_confirm(s->ui, &s->model, title, shown, 5, true)) {
        begin_busy(s, FS_TR(s->app->lang, "Reinstalling. Do not turn off the console.", "Reinstalando. No apagues la consola."), -1);
        inst_result r;
        if (fs_app_cia_reinstall(s->app, i)) {
            bool problem = s->app->message_is_error;
            fs_app_keep_sync(s->app, i);
            r = problem || s->app->message_is_error ? INST_PARTIAL : INST_DONE;
        } else {
            r = INST_BROKEN;
        }
        end_busy(s);
        ui_keep_questions(s, i);
        return r;
    }
    fs_app_cia_discard(s->app, i);
    fs_app_notice(s->app, false, FS_TR(s->app->lang, "Reinstall cancelled: nothing was removed.", "Reinstalación cancelada: no se quitó nada."));
    return INST_DECLINED;
}

/* Downloads and writes app `i` (the confirmation, when there is one, came before); then, if AM said that
 * version is already installed, the second question, whose answer is then the result. */
static inst_result ui_install(session *s, int i)
{
    progress_ctx p = {s, s->app->cfg.apps[i].name, 0, false};
    snprintf(s->label, sizeof(s->label), FS_TR(s->app->lang, "Downloading %s…", "Descargando %s…"), p.name);
    begin_busy(s, FS_TR(s->app->lang, "Installing from GitHub. Do not turn off the console.",
                        "Instalando desde GitHub. No apagues la consola."), 0);
    bool ok = fs_app_install_app(s->app, i, on_ui_progress, &p);
    inst_result r = failed_result(s->app);
    if (ok) {
        bool problem = s->app->message_is_error; /* read before the sync's own message */
        fs_app_keep_sync(s->app, i); /* the settings kept for this app go back (or are saved) right away */
        r = problem || s->app->message_is_error ? INST_PARTIAL : INST_DONE;
    }
    end_busy(s);
    if (ok) {
        ui_keep_questions(s, i);
    }
    if (fs_app_cia_needs_reinstall(s->app, i)) {
        r = ui_ask_reinstall(s, i); /* never skipped, not even in an autorun build: it waits for a button */
    }
    return r;
}

/* The CIA left in tmp after an app ended without installing it goes away (except the one kept on purpose for a retry). */
static void drop_cia(session *s, int i)
{
    if (fs_app_zip_ready(s->app, i) || (s->app->apps[i].cia_ready && !fs_app_cia_kept(s->app, i))) {
        fs_app_cia_discard(s->app, i);
    }
}

static void discard_input(void);

/* The several-files picker for app `i`: asks the release for the candidates, lets the user mark, writes apps.ini and checks again.
 * True when apps.ini was changed. */
static bool ui_pick(session *s, int i)
{
    fs_app *app = s->app;
    begin_busy(s, FS_TR(app->lang, "Asking the release for its files…", "Preguntando a la versión por sus archivos…"), -1);
    bool ok = fs_app_pick_prepare(app, i);
    end_busy(s);
    if (!ok) {
        return false;
    }
    fs_pick_state st;
    fs_pick_init(&st, (int)app->pick->n);
    build_model(s);
    bool yes = fs_ui_pick_files(s->ui, &s->model, app->cfg.apps[i].name, app->pick, &st);
    discard_input();
    if (!yes) {
        fs_app_pick_free(app);
        return false;
    }
    fs_pick_mark marks[FS_APPSLIST_PICK_MAX];
    size_t n = fs_pick_marks(&st, app->pick, marks, FS_APPSLIST_PICK_MAX);
    begin_busy(s, FS_TR(app->lang, "Saving apps.ini and checking again…", "Guardando apps.ini y comprobando de nuevo…"), -1);
    ok = fs_app_pick_apply(app, i, marks, n);
    end_busy(s);
    if (ok) {
        char msg[200];
        snprintf(msg, sizeof(msg),
                 n > 1 ? FS_TR(app->lang, "apps.ini updated: %zu files chosen. The extra ones are sections of their own: press X on each.",
                               "apps.ini actualizado: %zu archivos elegidos. Los demás son secciones propias: pulsa X en cada una.")
                       : FS_TR(app->lang, "apps.ini updated: the file is chosen.", "apps.ini actualizado: el archivo está elegido."),
                 n);
        fs_app_notice(app, false, msg);
    }
    return ok;
}

/* The app's `keep` paths as written, ", " apart (the dialog cuts what does not fit). */
static void keep_join(const fs_app_entry_t *e, char *out, size_t cap)
{
    out[0] = '\0';
    for (size_t k = 0; k < e->nkeep; k++) {
        size_t used = strlen(out);
        if (used + 1 >= cap) {
            break;
        }
        snprintf(out + used, cap - used, "%s%s", k > 0 ? ", " : "", e->keep[k]);
    }
}

/* A zip app: the zip is downloaded and planned before the question, so the question can say what goes where. */
static inst_result ui_install_zip(session *s, int i)
{
    const fs_app_entry_t *e = &s->app->cfg.apps[i];
    progress_ctx p = {s, e->name, 0, false};
    snprintf(s->label, sizeof(s->label), FS_TR(s->app->lang, "Downloading %s (zip)…", "Descargando %s (zip)…"), p.name);
    begin_busy(s, FS_TR(s->app->lang, "Downloading the zip. Do not turn off the console.", "Descargando el zip. No apagues la consola."), 0);
    bool ok = fs_app_prepare_zip(s->app, i, on_ui_progress, &p);
    end_busy(s);
    if (!ok) {
        return failed_result(s->app); /* the reason is on screen and in the log */
    }
    char title[48], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    const char *shown[FS_UI_CONFIRM_MAX_LINES];
    fs_ui_zip_confirm c;
    if (!fs_app_zip_confirm_fill(s->app, i, &c)) {
        fs_app_cia_discard(s->app, i);
        return INST_FAILED;
    }
    char kept[200];
    keep_join(e, kept, sizeof(kept));
    c.kept = kept;
    int n = fs_ui_build_zip_confirm(s->app->lang, &c, title, sizeof(title), lines);
    for (int k = 0; k < n; k++) {
        shown[k] = lines[k];
    }
    build_model(s);
    if (ask_install(s, title, shown, n, false, e->name, s->app->apps[i].latest.tag, c.update ? &s->app->apps[i].notes : NULL)) {
        inst_result r = ui_install(s, i);
        if (r != INST_DONE && r != INST_PARTIAL) {
            drop_cia(s, i);
        }
        return r;
    }
    fs_app_cia_discard(s->app, i);
    return INST_DECLINED;
}

/* Install or update app `i`. With a CIA (or `ask`) the confirmation comes first: app, tag, path, title ID, version, checksum,
 * extras; an app with a CIA is downloaded and validated before the question so that it can show what the CIA is. */
static inst_result ui_install_app(session *s, int i, bool ask)
{
    if (fs_app_needs_pick(s->app, i)) {
        /* Several files match: never choose one. Ask when someone is there to answer (X), otherwise say so and go on. */
        if (fs_pick_decide(FS_GH_MANY_ASSETS, ask) != FS_PICK_ASK) {
            return INST_FAILED;
        }
        if (!ui_pick(s, i)) {
            return INST_DECLINED;
        }
    }
    if (!fs_app_install_offered(s->app, i)) {
        return INST_FAILED;
    }
    const fs_app_entry_t *e = &s->app->cfg.apps[i];
    if (e->format == FS_APP_FMT_ZIP) {
        return ui_install_zip(s, i);
    }
    const fs_app_rt *rt = &s->app->apps[i];
    bool with_cia = fs_app_cia_offered(s->app, i);
    bool with_3dsx = fs_app_part_offered(rt->part3, rt->part_cia);
    if (with_cia) {
        if (!fs_app_cia_kept(s->app, i)) {
            ui_prepare_cia(s, i);
        }
        if (!rt->cia_ready) {
            return failed_result(s->app); /* the reason is on screen and in the log */
        }
        ask = true; /* a CIA writes a ticket to NAND: always its own question */
    }
    if (!ask) {
        return ui_install(s, i);
    }
    char title[48], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    const char *shown[FS_UI_CONFIRM_MAX_LINES];
    fs_ui_app_confirm c = {0};
    c.update = rt->status != FS_APP_NOT_INSTALLED;
    c.name = e->name;
    c.tag = rt->latest.tag;
    c.path = with_3dsx ? e->path : NULL;
    c.site = fs_source_label(e->source.kind);
    c.integrity = integrity_of(&rt->latest);
    c.sha256 = rt->latest.asset_sha256;
    c.has_cia = with_cia;
    c.title_id = rt->cia_title_id;
    c.title_version = rt->cia_title_version;
    c.cia_size = rt->cia_size;
    c.cia_integrity = integrity_of(&rt->latest_cia);
    c.cia_sha256 = rt->latest_cia.asset_sha256;
    fs_app_plan_extras(s->app, i);
    c.extras = s->app->extras_state == 1 ? FS_UI_EXTRAS_PLAN : s->app->extras_state == 2 ? FS_UI_EXTRAS_REFUSED : FS_UI_EXTRAS_NONE;
    c.extras_files = s->app->extras_files;
    c.extras_replaced = s->app->extras_replaced;
    c.extras_conflicts = s->app->extras_conflicts;
    c.extras_error = s->app->extras_error[0] != '\0' ? s->app->extras_error : NULL;
    char kept[200];
    keep_join(e, kept, sizeof(kept));
    c.kept = kept;
    int n = fs_ui_build_app_confirm(s->app->lang, &c, title, sizeof(title), lines);
    for (int k = 0; k < n; k++) {
        shown[k] = lines[k];
    }
    build_model(s);
    if (ask_install(s, title, shown, n, false, e->name, s->app->apps[i].latest.tag, c.update ? &s->app->apps[i].notes : NULL)) {
        inst_result r = ui_install(s, i);
        if (r != INST_DONE && r != INST_PARTIAL) {
            drop_cia(s, i);
        }
        return r;
    }
    if (with_cia) {
        fs_app_cia_discard(s->app, i);
    }
    return INST_DECLINED;
}

static void ui_install_selected(session *s)
{
    (void)ui_install_app(s, s->selected, true);
}


static void discard_input(void);

/* ---- Universal-DB browser ------------------------------------------------------------------- */

static void ui_toggle_browser(session *s)
{
    fs_app_set_browser(s->app, !s->app->cfg.universal_db_browser);
    fs_app_cn_check(s->app); /* config.ini was rewritten: read the CTRNAND comparison again (read-only) */
}

/* The entry as plain data for the view builders (strings point into `h` and `desc`). */
static fs_ui_udb_entry udb_entry(const fs_udb_hit *h, const char *desc)
{
    fs_ui_udb_entry e = {.title = h->title, .author = h->author, .version = h->version, .has_3dsx = h->has_3dsx, .has_cia = h->has_cia,
                         .size_3dsx = h->size_3dsx, .size_cia = h->size_cia, .ambiguous = h->ambiguous, .listed = h->listed,
                         .description = desc,
                         .icon_index = h->icon_index, .color = h->color, .has_color = h->has_color};
    return e;
}

/* The entry screen; Yes adds the app to apps.ini and goes on to the usual install question. True when it was added and installed
 * (or the install was declined): the browser is then left. */
static bool ui_udb_entry(session *s, const fs_udb_t *db, const fs_udb_hit *h)
{
    fs_app *app = s->app;
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX], desc[160];
    const char *shown[FS_UI_CONFIRM_MAX_LINES];
    if (!fs_udb_description(db, h->slug, desc, sizeof(desc))) {
        desc[0] = '\0';
    }
    fs_ui_udb_entry e = udb_entry(h, desc);
    int n = fs_ui_build_udb_entry_confirm(app->lang, &e, title, sizeof(title), lines);
    for (int k = 0; k < n; k++) {
        shown[k] = lines[k];
    }
    build_model(s);
    fs_ui_icon icon;
    fs_ui_build_udb_icon(&e, &icon);
    if (!fs_ui_confirm_icon(s->ui, &s->model, title, shown, n, false, &icon) || h->listed) {
        return false; /* back to the results */
    }
    fs_ui_icons_free(s->ui); /* the browser is left from here: the install gets the linear memory back */
    char name[FS_APP_NAME_MAX];
    int idx = fs_app_apps_add(app, h->slug, h->title, name);
    if (idx < 0) {
        return true; /* leave the browser: the reason is on the bottom screen (and in the log) */
    }
    s->selected = idx;
    s->scroll = fs_ui_apps_scroll(idx, s->scroll, (int)app->cfg.napps); /* the new row is in view */
    s->spinner = true;
    begin_busy(s, FS_TR(app->lang, "Checking…", "Comprobando…"), -1);
    app->check_net = on_added_net;
    app->check_ctx = s;
    s->check_ms = 0;
    bool ok = fs_app_check_app(app, idx);
    app->check_net = NULL;
    app->check_ctx = NULL;
    end_busy(s);
    fs_app_udb_close(app); /* the multi-MB tree is not needed any more: free it before the install's own buffers */
    if (!ok || !fs_app_install_offered(app, idx)) {
        fs_app_notice(app, !ok, ok ? FS_TR(app->lang, "Added to apps.ini. Nothing to install right now.", "Añadida a apps.ini. Nada que instalar ahora.")
                                   : FS_TR(app->lang, "Added to apps.ini, but the check failed: see the log.", "Añadida a apps.ini, pero la comprobación falló: mira el registro."));
        return true;
    }
    ui_install_selected(s);
    return true;
}

/* Y on the Apps page: ask for a text, search Universal-DB (downloaded once, freed when this returns), list, entry. */
static void ui_search(session *s)
{
    static fs_udb_results res; /* 16 KB: kept off the stack */
    static fs_ui_app_row rows[FS_UDB_HITS_MAX];
    fs_app *app = s->app;
    char query[128];
    if (!fs_ui_text_input(s->ui, FS_TR(app->lang, "Search Universal-DB", "Buscar en Universal-DB"), query, sizeof(query))) {
        return;
    }
    progress_ctx p = {s, "Universal-DB", 0, false};
    snprintf(s->label, sizeof(s->label), "%s", FS_TR(app->lang, "Downloading Universal-DB…", "Descargando Universal-DB…"));
    begin_busy(s, FS_TR(app->lang, "Downloading the Universal-DB list.", "Descargando la lista de Universal-DB."), -1);
    const fs_udb_t *db = fs_app_udb_open(app, on_ui_progress, &p);
    if (db != NULL) { /* the icon sheets: fetched or read from the SD under the same busy screen; failing only costs the pictures */
        fs_udb_sheet sheets[FS_UDB_SHEETS_MAX];
        int ns = fs_app_udb_sheets(app, sheets, FS_UDB_SHEETS_MAX, on_ui_progress, &p);
        if (ns > 0) {
            (void)fs_ui_icons_load(s->ui, app->lang, sheets, ns); /* false = placeholders; the reason is in the log */
            fs_udb_sheets_free(sheets, ns);
        }
    }
    end_busy(s);
    if (db == NULL) {
        return; /* the reason is on screen */
    }
    while (!s->go_home) { /* HOME, pressed during any of its downloads, leaves the list too */
        fs_udb_search(db, query, &app->cfg, &res);
        if (res.n == 0) {
            char msg[160];
            snprintf(msg, sizeof(msg), FS_TR(app->lang, "No 3DS apps match \"%s\".", "Ninguna app de 3DS coincide con \"%s\"."), query);
            fs_app_notice(app, false, msg);
            break;
        }
        for (size_t k = 0; k < res.n; k++) {
            fs_ui_udb_entry e = udb_entry(&res.hits[k], "");
            fs_ui_build_udb_row(app->lang, &e, &rows[k]);
        }
        char footer[96] = "";
        if (res.more > 0) {
            snprintf(footer, sizeof(footer), FS_TR(app->lang, "%u more: search for something longer", "%u más: busca algo más concreto"), (unsigned)res.more);
        }
        build_model(s);
        int pick = fs_ui_pick_list(s->ui, &s->model, query, rows, (int)res.n, footer);
        if (pick < 0 || ui_udb_entry(s, db, &res.hits[pick])) {
            break;
        }
    }
    fs_ui_icons_free(s->ui);
    fs_app_udb_close(app);
    discard_input();
}

/* B on an app row: remove its section from apps.ini after asking; the installed app stays. */
static void ui_remove_selected(session *s)
{
    fs_app *app = s->app;
    int i = s->selected;
    if (i < 0 || (size_t)i >= app->cfg.napps) {
        return;
    }
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX], name[FS_APP_NAME_MAX];
    const char *shown[FS_UI_CONFIRM_MAX_LINES];
    snprintf(name, sizeof(name), "%s", app->cfg.apps[i].name);
    int n = fs_ui_build_remove_confirm(app->lang, name, title, sizeof(title), lines);
    for (int k = 0; k < n; k++) {
        shown[k] = lines[k];
    }
    build_model(s);
    if (!fs_ui_confirm(s->ui, &s->model, title, shown, n, false)) {
        return;
    }
    if (fs_app_apps_remove(app, i)) {
        char msg[160];
        snprintf(msg, sizeof(msg), FS_TR(app->lang, "%s removed from the list; the app stays installed.", "%s quitada de la lista; la app sigue instalada."), name);
        fs_app_notice(app, false, msg);
    }
}

/* L on the Apps page: one question listing the apps with an update (with none, the missing ones), then one install after another. An app that installs a CIA
 * (a ticket goes to NAND) asks its own question first; B skips it. Something every app would hit too (network, rate limit,
 * SD, memory, battery, HOME) stops the run; a failure that only concerns one app goes on to the next. Every app leaves a line in the log. */
static void ui_install_all(session *s)
{
    static unsigned char flags[FS_APPS_MAX];
    fs_app *app = s->app;
    size_t idx[FS_APPS_MAX];
    /* The list is taken once: an app that fails keeps its status and is not tried again in this run. */
    size_t n = fs_app_updates(app, idx, FS_APPS_MAX);
    const bool update = n > 0;
    if (!update) {
        n = fs_app_missing(app, idx, FS_APPS_MAX);
    }
    const char *what = update ? FS_TR(app->lang, "Update all", "Actualizar todo") : FS_TR(app->lang, "Install everything missing", "Instalar lo que falta");
    for (size_t k = 0; k < app->cfg.napps; k++) {
        if (app->cfg.apps[k].enabled && fs_app_needs_pick(app, (int)k) && fs_pick_decide(FS_GH_MANY_ASSETS, false) == FS_PICK_SKIP) {
            fs_log(FS_TR(app->lang, "%s: %s skipped: %s", "%s: %s omitida: %s"), what, app->cfg.apps[k].name,
                   fs_pick_needed_message(app->lang));
        }
    }
    if (n == 0) {
        return;
    }
    fs_app_udb_close(app); /* nothing here needs the Universal-DB tree */
    static char named[FS_APPS_MAX][FS_UI_CONFIRM_LINE_MAX];
    const char *names[FS_APPS_MAX];
    for (size_t k = 0; k < n; k++) {
        int i = (int)idx[k];
        names[k] = app->cfg.apps[i].name;
        if (update) { /* the versions too: a tag that cannot be ordered also counts as an update, and the user decides */
            fs_ui_update_name(names[k], app->apps[i].installed_tag, app->apps[i].latest.tag, named[k], sizeof(named[k]));
            names[k] = named[k];
        }
        flags[k] = 0;
        if (fs_app_cia_offered(app, i) || app->cfg.apps[i].format == FS_APP_FMT_ZIP) { /* a zip may hold a CIA: it asks its own question too */
            flags[k] |= FS_UI_ALL_CIA;
        }
        fs_app_plan_extras(app, i);
        if (app->extras_state != 0) {
            flags[k] |= FS_UI_ALL_EXTRAS;
        }
    }
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    const char *shown[FS_UI_CONFIRM_MAX_LINES];
    int nl = fs_ui_build_install_all_confirm(app->lang, names, flags, n, title, sizeof(title), lines, update);
    for (int k = 0; k < nl; k++) {
        shown[k] = lines[k];
    }
    build_model(s);
    if (!fs_ui_confirm(s->ui, &s->model, title, shown, nl, false)) {
        return;
    }
    unsigned ok = 0, nfailed = 0, skipped = 0;
    const char *failed[FS_APPS_MAX];
    const char *stopped_at = NULL;
    fs_all_stop stop = FS_ALL_STOP_NONE;
    for (size_t k = 0; k < n && stop == FS_ALL_STOP_NONE; k++) {
        int i = (int)idx[k];
        const char *nm = app->cfg.apps[i].name;
        s->selected = i;
        if (!aptMainLoop()) {
            stop = FS_ALL_STOP_CANCELLED;
            stopped_at = nm;
            break;
        }
        if (!fs_app_install_offered(app, i)) {
            fs_log(FS_TR(app->lang, "%s: %s skipped (nothing to install)", "%s: %s omitida (nada que instalar)"), what, nm);
            skipped++;
            continue;
        }
        if ((flags[k] & FS_UI_ALL_CIA) && s->battery >= 0 && s->battery < app->cfg.min_battery_percent && !s->charging) {
            stop = FS_ALL_STOP_BATTERY;
            stopped_at = nm;
            fs_log(FS_TR(app->lang, "%s: stopped at %s: battery %d %% is below the minimum %d %%", "%s: parada en %s: batería %d %% por debajo del mínimo %d %%"), what,
                   nm, s->battery, app->cfg.min_battery_percent);
            break;
        }
        inst_result r = ui_install_app(s, i, false); /* a .3dsx-only app asks nothing more; a CIA one asks its own question */
        drop_cia(s, i);
        switch (r) {
        case INST_DONE:
            ok++;
            fs_log(update ? FS_TR(app->lang, "%s: %s updated", "%s: %s actualizada") : FS_TR(app->lang, "%s: %s installed", "%s: %s instalada"), what, nm);
            break;
        case INST_PARTIAL: /* not a success: the summary names it, the log has the reason */
            failed[nfailed++] = nm;
            fs_log(FS_TR(app->lang, "%s: %s installed with problems (see the lines above)", "%s: %s instalada con problemas (mira las líneas de arriba)"), what, nm);
            break;
        case INST_BROKEN: /* the run ends here: its message must stay on screen */
            fs_log(FS_TR(app->lang, "%s: ended at %s, whose reinstall failed; %u of %u done", "%s: terminada en %s, cuya reinstalación falló; %u de %u hechas"), what, nm, ok, (unsigned)n);
            return;
        case INST_DECLINED:
            skipped++;
            fs_log(FS_TR(app->lang, "%s: %s skipped by the user", "%s: %s omitida por el usuario"), what, nm);
            break;
        case INST_FAILED:
            failed[nfailed++] = nm;
            fs_log(FS_TR(app->lang, "%s: %s failed: %s", "%s: %s falló: %s"), what, nm, app->message);
            break;
        case INST_STOP:
            stopped_at = nm;
            stop = s->cancelled ? FS_ALL_STOP_CANCELLED : app->fail_kind == FS_FAIL_RATE ? FS_ALL_STOP_RATE : app->fail_kind == FS_FAIL_SD ? FS_ALL_STOP_SD
                 : app->fail_kind == FS_FAIL_MEMORY ? FS_ALL_STOP_MEMORY : FS_ALL_STOP_NETWORK;
            fs_log(FS_TR(app->lang, "%s: stopped at %s: %s", "%s: parada en %s: %s"), what, nm, app->message);
            break;
        }
        if (!aptMainLoop()) {
            stop = FS_ALL_STOP_CANCELLED;
            stopped_at = nm;
        }
    }
    char msg[240];
    fs_ui_build_install_all_result(app->lang, ok, (unsigned)n, failed, nfailed, skipped, stopped_at, stop, msg, sizeof(msg), update);
    if (n == 1 && nfailed == 1 && app->message_is_error) {
        return; /* the app's own message, already on screen and in the log, says more than "0 of 1" */
    }
    fs_app_notice(app, nfailed > 0 || stop != FS_ALL_STOP_NONE, msg); /* says it on screen and in the log */
}

/* The "Update FirmSync" chip: one confirmation (versions, file, size, destination, checksum), then the update. */
static void ui_self_update(session *s)
{
    fs_app *app = s->app;
    if (!fs_app_self_available(app)) {
        return;
    }
    const fs_release_t *r = &app->self.check.release;
    char title[48], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    const char *shown[FS_UI_CONFIRM_MAX_LINES];
    int n = fs_ui_build_self_confirm(app->lang, app->self.version, r->tag, r->asset_name, r->asset_size, r->asset_sha256, fs_app_self_dest(app),
                                     app->cfg.dry_run, title, sizeof(title), lines);
    for (int k = 0; k < n; k++) {
        shown[k] = lines[k];
    }
    build_model(s);
    if (!fs_ui_confirm(s->ui, &s->model, title, shown, n, true)) {
        return;
    }
    progress_ctx p = {s, "FirmSync", 0, false};
    snprintf(s->label, sizeof(s->label), FS_TR(app->lang, "Downloading %s…", "Descargando %s…"), p.name);
    begin_busy(s, FS_TR(app->lang, "Updating FirmSync. Do not turn off the console.", "Actualizando FirmSync. No apagues la consola."), 0);
    fs_app_self_update(app, on_ui_progress, &p);
    end_busy(s);
}

/* Start-up: FirmSync's own release, one request with progress (B cancels); a newer one is offered at once.
 * The A check no longer asks about FirmSync (spec 2026-12-11-busy-nav-self-launch). */
static void ui_self_launch(session *s)
{
    fs_app *app = s->app;
    if (!app->net_ready || !app->self.repo_ok) {
        return;
    }
    snprintf(s->label, sizeof(s->label), "%s", FS_TR(app->lang, "Checking FirmSync…", "Comprobando FirmSync…"));
    perf_begin(s, "FirmSync");
    begin_busy(s, s->label, -1);
    show_check_hint(s);
    app->check_net = on_check_net;
    app->check_ctx = s;
    s->check_ms = 0;
    fs_app_self_check_at_launch(app);
    perf_end(s, "launch check");
    app->check_net = NULL;
    app->check_ctx = NULL;
    end_busy(s);
    discard_input();
    if (fs_app_self_available(app) && !s->go_home) { /* (HOME was pressed: its chip still offers it later) */
        present(s);
        ui_self_update(s);
        discard_input();
    }
}

static void ui_log(session *s)
{
    enum { MAX_LINES = 60 };
    char *lines[MAX_LINES];
    const char *shown[MAX_LINES];
    int n = fs_log_tail(lines, MAX_LINES);
    for (int i = 0; i < n; i++) {
        shown[i] = lines[i];
    }
    build_model(s);
    fs_ui_show_log(s->ui, &s->model, shown, n);
    fs_log_free_lines(lines, n);
}

/* Keys pressed during a blocking call would show up as fresh presses on the next scan (a mashed A
 * would start a second check, START could exit right after a download): read them and drop them. */
static void discard_input(void)
{
    hidScanInput();
}

/* The message line is one short line: an error that does not fit it (the renderer would shrink it to nothing) is also shown in
 * full, wrapped, on the log screen (B returns). Once per message: fs_msg_show_long decides from the message sequence number. */
static void show_long_error(session *s)
{
    if (s->go_home) {
        return; /* HOME was pressed: leave first, the message waits for the way back */
    }
    const fs_app *app = s->app;
    if (fs_cue_new_error(&s->cues, app->message_is_error, app->message_seq)) {
        fs_sound_play(FS_CUE_ERROR);
    }
    if (!fs_msg_show_long(app->message_is_error, strlen(app->message), app->message_seq, s->shown_seq)) {
        return;
    }
    s->shown_seq = app->message_seq;
    char lines[16][FS_UI_CONFIRM_LINE_MAX];
    const char *shown[16];
    int n = fs_cn_wrap_clip(app->message, 46, 16, lines); /* a longer one ends in "…"; log.txt has it all */
    for (int k = 0; k < n; k++) {
        shown[k] = lines[k];
    }
    if (n > 0) {
        build_model(s);
        fs_ui_show_log(s->ui, &s->model, shown, n);
    }
}

static void run_ui(fs_ui *ui, fs_app *app)
{
    static session s; /* ~25 KB with 64 app rows: off the stack */
    memset(&s, 0, sizeof(s));
    s.ui = ui;
    s.app = app;
    s.permille = -1;
    Result rc = ptmuInit();
    s.ptmu = R_SUCCEEDED(rc);
    if (!s.ptmu) {
        fs_log(FS_TR(app->lang, "WARN ptmuInit 0x%08lX: no battery information",
                     "AVISO ptmuInit 0x%08lX: sin información de la batería"),
               (unsigned long)rc);
    }
    sys_refresh(&s);
#ifdef FIRMSYNC_START_PAGE /* screenshots: open on that page (make CFLAGS_EXTRA="-DFIRMSYNC_START_PAGE=1") */
    s.page = FIRMSYNC_START_PAGE;
#endif
    app->busy_tick = on_busy_tick;
    app->busy_ctx = &s;
    s.spinner = true;
    begin_busy(&s, FS_TR(app->lang, "Reading the SD and CTRNAND…", "Leyendo la SD y la CTRNAND…"), -1);
    fs_app_cn_check(app); /* read-only: the cards say how CTRNAND compares with the SD from the start */
    end_busy(&s);
    aptHookCookie home_hook;
    aptHook(&home_hook, on_apt_home, &s);
    present(&s);
    show_long_error(&s); /* a config.ini or apps.ini error from start-up */
    ui_self_launch(&s);

#ifdef FIRMSYNC_AUTORUN
    /* Smoke-test build only (make CFLAGS_EXTRA=-DFIRMSYNC_AUTORUN): check and download once without
     * input, for emulator runs that cannot press buttons. Never in a release build. */
    ui_check(&s);
    ui_download_pending(&s);
    for (size_t i = 0; i < app->cfg.napps; i++) { /* the first app with something to do */
        if (fs_app_install_offered(app, (int)i)) {
#ifdef FIRMSYNC_AUTORUN_CONFIRM /* screenshots: stop at the confirmation dialog instead of installing */
            s.selected = (int)i;
            ui_install_selected(&s);
#else
            (void)ui_install(&s, (int)i); /* NO confirmation in an autorun build: never ship one */
#endif
            break;
        }
    }
    discard_input();
#endif

    bool exiting = false;
    unsigned frame = 0;
    while (!exiting && aptMainLoop()) {
        hidScanInput();
        touchPosition tp = {0, 0};
        u32 down = fs_ui_nav_keys(hidKeysDown(), hidKeysDownRepeat());
        bool touched = (down & KEY_TOUCH) != 0;
        if (touched) {
            hidTouchRead(&tp);
        }
        if (frame++ % 120 == 0) {
            sys_refresh(&s);
        }
        build_model(&s);
        const fs_ui_action act = fs_ui_poll(&s.model, down, touched, tp.px, tp.py);
        const int page = s.page, selected = s.selected;
        const bool idle_b = act == FS_UI_ACT_REMOVE && s.model.napps == 0; /* B on an empty list does nothing */
        if (act != FS_UI_ACT_TOGGLE_SOUND && !idle_b) {
            fs_sound_play(fs_cue_action(act, false)); /* before the action, which may take long; moves sound after it */
        }
        if (fs_ui_press(s.ui, act)) /* one frame of the pressed control, then the action */
            present(&s);
        switch (act) {
        case FS_UI_ACT_EXIT:
            exiting = true; /* never mid-operation: those run inside the calls below */
            break;
        case FS_UI_ACT_LOG:
            ui_log(&s);
            discard_input();
            break;
        case FS_UI_ACT_TOGGLE_LANG:
            fs_app_set_language(app, app->lang == FS_LANG_ES ? FS_LANG_EN : FS_LANG_ES);
            discard_input();
            break;
        case FS_UI_ACT_CHECK:
            ui_check(&s);
            discard_input();
            break;
        case FS_UI_ACT_UPDATE_LUMA:
            if (s.page == 1) {
                ui_install_selected(&s);
            } else {
                ui_luma(&s, false);
            }
            discard_input();
            break;
        case FS_UI_ACT_PAGE_FIRMWARE:
            s.page = 0;
            break;
        case FS_UI_ACT_PAGE_APPS:
            s.page = 1;
            break;
        case FS_UI_ACT_SELECT_UP:
        case FS_UI_ACT_SELECT_DOWN:
            if (s.page == 1) {
                s.selected = fs_ui_select_move(s.selected, s.model.napps, act == FS_UI_ACT_SELECT_UP ? -1 : 1);
            }
            break;
        case FS_UI_ACT_UPDATE_GM9:
            if (s.page == 1) {
                ui_install_all(&s);
            } else {
                ui_gm9(&s, false);
            }
            discard_input();
            break;
        case FS_UI_ACT_SYNC_CTRNAND: /* Apps page, switch on: Y searches Universal-DB; Firmware page: Y copies the SD files to CTRNAND */
            if (s.page == 1) {
                ui_search(&s);
            } else {
                ui_sync_ctrnand(&s);
            }
            discard_input();
            break;
        case FS_UI_ACT_TOGGLE_BROWSER:
            ui_toggle_browser(&s);
            discard_input();
            break;
        case FS_UI_ACT_TOGGLE_SOUND:
            if (fs_app_set_sound(app, !app->cfg.sound)) {
                fs_sound_set(app->cfg.sound, app->lang);
                fs_sound_play(FS_CUE_ACCEPT); /* heard only when it has just been turned on */
            }
            fs_app_cn_check(app); /* config.ini was rewritten: read the CTRNAND comparison again (read-only) */
            discard_input();
            break;
        case FS_UI_ACT_SELF_UPDATE:
            ui_self_update(&s);
            discard_input();
            break;
        case FS_UI_ACT_REMOVE:
            if (s.page == 1) {
                ui_remove_selected(&s);
                discard_input();
            }
            break;
        case FS_UI_ACT_NONE:
        case FS_UI_ACT_COUNT:
        default:
            break;
        }
        fs_sound_play(fs_cue_after(act, s.page != page || s.selected != selected));
        show_long_error(&s); /* after every action: the sequence number says whether this message was already shown */
        present(&s);
        fs_net_rest(); /* no operation is running here */
        if (s.go_home && !aptShouldClose()) { /* (closed meanwhile: nobody would wake us up) */
            aptJumpToHomeMenu(); /* returns when the user comes back or closes the app: aptMainLoop tells */
        }
    }
    aptUnhook(&home_hook);
    app->busy_tick = NULL; /* its session ends with this function */
    app->busy_ctx = NULL;
    if (s.ptmu) {
        ptmuExit();
    }
}

int main(int argc, char **argv)
{
    osSetSpeedupEnable(true); /* New 3DS: 804 MHz and the L2 cache, also for the .3dsx; nothing on an Old 3DS */
    const char *why = "";
    fs_ui *ui = fs_ui_init(&why); /* starts gfx itself */
    Result rc = romfsInit();
    if (ui != NULL && R_SUCCEEDED(rc))
        fs_ui_load_fonts(ui);

    static fs_app app; /* the app state: the one mutable "global", kept off the stack */
    fs_app_init(&app);
    const char *a0 = argc > 0 && argv != NULL && argv[0] != NULL ? argv[0] : "";
#ifdef FIRMSYNC_FAKE_SELF_RELEASE
    /* Emulator tests only: Azahar starts a .3dsx with no argv at all, so the path (and the CIA mode) is made up. */
    if (a0[0] == '\0') {
        a0 = "sdmc:/3ds/FirmSync.3dsx";
    }
#endif
    fs_app_set_self(&app, a0); /* normalises argv[0] once: the apps list and the self-update both use that value */
    {
        /* A CIA run needs positive proof: the program ID the system gives this process is FirmSync's own title ID.
         * Anything else is a .3dsx if argv[0] says so, and otherwise self-update is off. */
        bool have_title = false;
        uint64_t title = 0;
#ifdef FIRMSYNC_FAKE_SELF_RELEASE
        /* Emulator tests: the program ID of a .3dsx run there is not ours, so the CIA case is made up. */
#ifdef FIRMSYNC_FAKE_SELF_RELEASE_AS_CIA
        have_title = true;
        title = fs_self_title_id(FS_SELF_UNIQUE_ID);
#endif
#else
        have_title = R_SUCCEEDED(APT_GetProgramID(&title));
#endif
        fs_app_self_init(&app, FIRMSYNC_SELF_REPO, FIRMSYNC_VERSION, have_title, title);
    }
    if (R_FAILED(rc)) {
        snprintf(app.message, sizeof(app.message),
                 FS_TR(app.lang, "Could not open romfs (0x%08lX): no certificates.",
                       "No se pudo abrir romfs (0x%08lX): sin certificados."),
                 (unsigned long)rc);
        app.message_is_error = true;
        fs_log("ERROR romfsInit 0x%08lX", (unsigned long)rc);
    }
    if (ui != NULL) {
        fs_sound_set(app.cfg.sound, app.lang);
        run_ui(ui, &app);
        fs_sound_exit();
        fs_ui_exit(ui);
    } else {
        fs_log(FS_TR(app.lang, "ERROR graphical interface did not start (%s): using the text console",
                     "ERROR la interfaz gráfica no arrancó (%s): se usa la consola de texto"),
               why);
        run_console(&app);
    }

    fs_work_exit(); /* before the network it uses goes away */
    fs_app_exit(&app);
    romfsExit();
    return 0;
}

#endif /* !FIRMSYNC_UI_DEMO */
