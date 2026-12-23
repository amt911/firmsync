/* CTRNAND sync, app side (milestone 6): gathers the facts for core/ctrnand.c, asks the user, and calls fs_nand_sync. It opens
 * no file on the NAND itself: that is src/fsutil.c. */
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "core/ctrnand_text.h"
#include "fsutil.h"
#include "log.h"
#include "luma.h"

#define OPTOUT_PATH "sdmc:/luma/.i_am_fine_with_outdated_luma_on_nand"

/* MCU percent when it answers, else the PTM band; the adapter state. Each service is opened, read and closed at once. */
static void read_battery(fs_cn_battery *b)
{
    b->percent = -1;
    b->band = -1;
    b->charging_known = false;
    b->charger = false;
    Result rc = mcuHwcInit();
    if (R_SUCCEEDED(rc)) {
        u8 level = 0;
        rc = MCUHWC_GetBatteryLevel(&level);
        if (R_SUCCEEDED(rc) && level <= 100) {
            b->percent = level;
        } else if (R_FAILED(rc)) {
            fs_log("WARN MCUHWC_GetBatteryLevel 0x%08lX", (unsigned long)rc);
        }
        mcuHwcExit();
    } else {
        fs_log("WARN mcuHwcInit 0x%08lX", (unsigned long)rc);
    }
    rc = ptmuInit();
    if (R_SUCCEEDED(rc)) {
        u8 band = 0;
        bool adapter = false;
        if (R_SUCCEEDED(PTMU_GetBatteryLevel(&band)) && band <= 5) {
            b->band = band;
        }
        if (R_SUCCEEDED(PTMU_GetAdapterState(&adapter))) {
            b->charging_known = true;
            b->charger = adapter;
        }
        ptmuExit();
    } else {
        fs_log("WARN ptmuInit 0x%08lX", (unsigned long)rc);
    }
}

typedef struct {
    const fs_app *app;
} env_ctx;

/* What fs_nand_sync asks again right before it writes: everything that is not in the files. */
static void cn_env(fs_cn_input *now, void *vctx)
{
    const fs_app *app = ((const env_ctx *)vctx)->app;
    now->sync_enabled = fs_cn_paths_from_config(&app->cfg, now->comp).sync_enabled;
    now->min_battery_percent = app->cfg.min_battery_percent;
    now->luma_running = fs_luma_running_version(&now->running);
    now->running_valid = now->luma_running;
    now->optout = fs_file_exists(OPTOUT_PATH);
    read_battery(&now->batt);
#ifdef FIRMSYNC_FAKE_CTRNAND_ENV
    /* Emulator test build only (refused by make cia, drawn as TEST BUILD): the emulator has no Luma and no MCU, so the
     * running version is the SD one and the battery is full. Everything else is the real code. */
    now->luma_running = fs_file_version(app->cfg.luma.sd_path, "Luma3DS v", &now->running);
    now->running_valid = now->luma_running;
    now->batt = (fs_cn_battery){100, 5, true, true};
#endif
}

static const char *cn_src(const fs_app *app, int i)
{
    return fs_cn_paths_from_config(&app->cfg, i == 0 ? FS_CN_LUMA : FS_CN_GM9).sd_src;
}

static const char *cn_dest(const fs_app *app, int i)
{
    return fs_cn_paths_from_config(&app->cfg, i == 0 ? FS_CN_LUMA : FS_CN_GM9).dest;
}

static bool cn_wanted(const fs_app *app, int i)
{
    return app->comps[i].enabled && fs_cn_paths_from_config(&app->cfg, i == 0 ? FS_CN_LUMA : FS_CN_GM9).sync_enabled;
}

/* Both files read and hashed on the worker; the caller copies the result into app->cn[]. */
typedef struct {
    fs_cn_comp comp;
    const char *src, *dest;
    fs_cn_sd sd;
    fs_cn_ctr ctr;
    uint32_t ctr_code;
    bool dest_read;
} cn_read_job;

static void run_cn_read(void *arg)
{
    cn_read_job *j = arg;
    fs_cn_read_sd(j->comp, j->src, &j->sd);
    j->dest_read = fs_cn_dest_check(j->comp, j->dest) == FS_PATH_OK && j->sd.present;
    if (j->dest_read) {
        fs_nand_read(j->comp, j->dest, &j->ctr, &j->ctr_code);
    }
}

static void cn_check_one(fs_app *app, int i)
{
    fs_cn_item *it = &app->cn[i];
    memset(it, 0, sizeof(*it));
    if (!app->cfg_ok || !cn_wanted(app, i)) {
        return;
    }
    fs_cn_input *in = &it->in;
    in->comp = i == 0 ? FS_CN_LUMA : FS_CN_GM9;
    snprintf(it->src, sizeof(it->src), "%s", cn_src(app, i));
    snprintf(in->dest, sizeof(in->dest), "%s", cn_dest(app, i));
    cn_read_job job = {.comp = in->comp, .src = it->src, .dest = in->dest};
    fs_app_work(app, run_cn_read, &job);
    in->sd = job.sd;
    if (job.dest_read) {
        in->ctr = job.ctr;
        it->ctr_code = job.ctr_code;
#ifdef FIRMSYNC_FAKE_CTRNAND_ENV
        /* Emulator test build only: Azahar cannot open the CTRNAND archive (0xC8804478), so the file is shown as absent to
         * reach the confirmation screens. The write then fails at the real archive open: the failure path is the real one. */
        if (in->ctr.read == FS_CN_READ_FAILED) {
            in->ctr.read = FS_CN_READ_ABSENT;
        }
#endif
        if (in->ctr.read != FS_CN_READ_OK && in->ctr.read != FS_CN_READ_ABSENT) {
            fs_log("CTRNAND %s: could not read, code 0x%08lX", in->dest, (unsigned long)it->ctr_code);
        }
    } else {
        in->ctr.read = FS_CN_READ_FAILED;
    }
    cn_env(in, &(env_ctx){app});
    uint32_t code = 0;
    in->free_known = fs_nand_free_bytes(&in->free_bytes, &code);
    it->cmp = fs_cn_compare(in);
    it->dec = fs_cn_decide(in);
    it->checked = true;
    fs_log("CTRNAND %s: %s, decision %d (reason %d)%s%s", in->dest, fs_cn_cmp_label(it->cmp, FS_LANG_EN), (int)it->dec.action,
           (int)it->dec.reason, it->dec.action == FS_CN_REFUSED ? ": " : "",
           it->dec.action == FS_CN_REFUSED ? fs_cn_reason_message(it->dec.reason, in->comp, FS_LANG_EN) : "");
}

void fs_app_cn_check(fs_app *app)
{
    for (int i = 0; i < 2; i++) {
        cn_check_one(app, i);
    }
}

bool fs_app_cn_note(const fs_app *app, int i, char *out, size_t n, bool *ok)
{
    const fs_cn_item *it = &app->cn[i];
    out[0] = '\0';
    if (!it->checked) {
        return false;
    }
    const char *label = fs_cn_cmp_label(it->cmp, app->lang);
    if (it->cmp == FS_CN_UNREADABLE) {
        snprintf(out, n, "CTRNAND: %s (0x%08lX)", label, (unsigned long)it->ctr_code);
    } else {
        snprintf(out, n, "CTRNAND: %s", label);
    }
    *ok = it->cmp == FS_CN_SAME;
    return true;
}

/* The two files as core/ctrnand.c sees them for Y and for the notices. */
static void cn_states(const fs_app *app, fs_cn_state st[2])
{
    for (int i = 0; i < 2; i++) {
        const fs_cn_item *it = &app->cn[i];
        st[i] = (fs_cn_state){it->checked, it->in.comp, it->in.dest, it->cmp, it->dec};
    }
}

bool fs_app_cn_offered(const fs_app *app)
{
    fs_cn_state st[2];
    cn_states(app, st);
    return fs_cn_any_button(st, 2);
}

/* The state.json record of a file that was written, saved through the safe write (never over an unreadable state.json). */
static void cn_record(fs_app *app, int i, const uint8_t hash[FS_SHA256_SIZE])
{
    fs_component_state_t *c = i == 0 ? &app->state.luma : &app->state.gm9;
    if (!app->state_ok) {
        fs_log("state.json is unreadable: the CTRNAND sync of %s is not recorded", cn_dest(app, i));
        return;
    }
    if (!fs_state_set_ctrnand_file(c, cn_dest(app, i), hash)) {
        fs_log("state.json: could not record the CTRNAND file %s", cn_dest(app, i));
        return;
    }
    char *json = fs_state_serialize(&app->state);
    if (json == NULL) {
        fs_log("state.json: out of memory, the CTRNAND sync is not recorded");
        return;
    }
    char err[200] = "";
    fs_write_req req = {FS_STATE_PATH, (const uint8_t *)json, strlen(json), FS_KIND_FILE, NULL, false, app->lang};
    if (!fs_safe_write(&req, err, sizeof(err))) {
        fs_log("state.json: the CTRNAND sync is not recorded: %s", err);
    }
    free(json);
}

static bool ask_lines(fs_cn_ask_fn ask, void *ctx, const char *title, char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX], int n)
{
    const char *shown[FS_UI_CONFIRM_MAX_LINES];
    for (int k = 0; k < n; k++) {
        shown[k] = lines[k];
    }
    return ask(ctx, title, shown, n, true);
}

void fs_app_cn_sync(fs_app *app, fs_cn_ask_fn ask, fs_cn_show_fn show, void *ctx)
{
    fs_lang lang = app->lang;
    fs_cn_file_result res[FS_CN_MAX_FILES];
    char detail[FS_CN_MAX_FILES][200];
    size_t nres = 0;
    int idx[FS_CN_MAX_FILES];
    bool dry = app->cfg.dry_run, stop = false;

    fs_app_cn_check(app); /* fresh: what the confirmation shows is what was just read */
    for (int i = 0; i < 2; i++) {
        const fs_cn_item *it = &app->cn[i];
        if (it->checked && (it->dec.action == FS_CN_OFFER || it->dec.action == FS_CN_NEEDS_FORCE)) {
            idx[nres] = i;
            res[nres] = (fs_cn_file_result){it->in.comp, it->in.dest, FS_CN_O_NOT_RUN, NULL, FS_CN_HINT_STRANDED};
            detail[nres][0] = '\0';
            nres++;
        }
    }
    fs_cn_state st[2];
    cn_states(app, st);
    if (nres == 0) {
        char msg[400];
        bool refused = fs_cn_explain(lang, st, 2, false, msg, sizeof(msg)); /* a refusal is an error: shown whole */
        if (msg[0] == '\0') {
            snprintf(msg, sizeof(msg), "%s", FS_TR(lang, "CTRNAND sync is off in config.ini.", "La copia a CTRNAND está desactivada en config.ini."));
        }
        fs_log("CTRNAND sync: nothing to do: %s", msg);
        fs_app_notice(app, refused, msg);
        return;
    }

    char refused_note[300]; /* a file refused while the other is copied: its reason is said at the end */
    bool other_refused = fs_cn_explain(lang, st, 2, true, refused_note, sizeof(refused_note));
    for (size_t r = 0; r < nres && !stop; r++) {
        int i = idx[r];
        if (r > 0) {
            cn_check_one(app, i); /* the first write took time and battery: look again */
        }
        const fs_cn_item *it = &app->cn[i];
        fs_cn_input planned = it->in;
        if (it->dec.action != FS_CN_OFFER && it->dec.action != FS_CN_NEEDS_FORCE) {
            res[r].outcome = FS_CN_O_FAILED;
            snprintf(detail[r], sizeof(detail[r]), "%s", it->dec.action == FS_CN_NOOP ? FS_TR(lang, "it is already the same as the SD", "ya es igual que la SD")
                                                                                        : fs_cn_reason_message(it->dec.reason, planned.comp, lang));
            res[r].detail = detail[r];
            stop = true;
            break;
        }
        fs_cn_confirm_in ci = {planned.comp, it->src, planned.dest, {0}, planned.sd.size, planned.ctr.read == FS_CN_READ_OK, {0},
                               planned.batt.percent, planned.batt.charging_known && planned.batt.charger, dry};
        memcpy(ci.sd_hash, planned.sd.hash, sizeof(ci.sd_hash));
        memcpy(ci.ctr_hash, planned.ctr.hash, sizeof(ci.ctr_hash));
        char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
        int n = fs_cn_build_confirm(lang, &ci, title, sizeof(title), lines);
        if (n <= 0 || !ask_lines(ask, ctx, title, lines, n)) {
            fs_log("CTRNAND %s: not confirmed, skipped", planned.dest);
            continue; /* a "no" skips this file only: it stays NOT_RUN */
        }
        bool forced = it->dec.action == FS_CN_NEEDS_FORCE;
        if (forced) {
            n = fs_cn_build_force_confirm(lang, &planned, it->dec.force_mask, title, sizeof(title), lines);
            if (n < 0) { /* the reasons did not fit the screen: a reason is never dropped, so nothing is written */
                res[r].outcome = FS_CN_O_FAILED;
                snprintf(detail[r], sizeof(detail[r]), "%s", FS_TR(lang, "the reasons for forcing could not be shown", "no se pudieron mostrar los motivos para forzar"));
                res[r].detail = detail[r];
                stop = true;
                break;
            }
            if (!ask_lines(ask, ctx, title, lines, n)) {
                fs_log("CTRNAND %s: forced copy not confirmed, skipped", planned.dest);
                continue;
            }
        }
        env_ctx ec = {app};
        fs_nand_req req = {planned.comp, it->src, planned.dest, &planned, forced, dry, lang, cn_env, &ec};
        uint8_t new_hash[FS_SHA256_SIZE];
        fs_cn_outcome o = fs_nand_sync(&req, new_hash, &res[r].hint, detail[r], sizeof(detail[r]));
        res[r].outcome = o;
        res[r].detail = detail[r][0] != '\0' ? detail[r] : NULL;
        if (o == FS_CN_O_WRITTEN) {
            cn_record(app, i, new_hash);
        } else if (o != FS_CN_O_DRY_OK) {
            stop = true;
        }
    }

    char text[700];
    fs_cn_build_result(lang, res, nres, dry, text, sizeof(text));
    if (other_refused) {
        size_t tl = strlen(text);
        snprintf(text + tl, sizeof(text) - tl, " %s", refused_note);
        fs_log("CTRNAND sync: not copied: %s", refused_note);
    }
    for (size_t r = 0; r < nres; r++) {
        char line[300];
        fs_cn_build_log_line(lang, &res[r], line, sizeof(line));
        fs_log("%s", line);
    }
    bool failed = false;
    for (size_t r = 0; r < nres; r++) {
        failed = failed || res[r].outcome == FS_CN_O_FAILED || res[r].outcome == FS_CN_O_FAILED_RESTORED || res[r].outcome == FS_CN_O_FAILED_RESTORE_FAILED;
    }
    failed = failed || other_refused; /* shown whole, like a failure */
    fs_app_notice(app, failed, text);
    if (failed && show != NULL) { /* the message line is one short line: a failure is also shown in full, wrapped */
        char lines[16][FS_UI_CONFIRM_LINE_MAX];
        const char *shown[16];
        int n = fs_cn_wrap_clip(text, 46, 16, lines); /* up to 700 bytes: what does not fit ends in "…"; log.txt has it all */
        for (int k = 0; k < n; k++) {
            shown[k] = lines[k];
        }
        if (n > 0) {
            show(ctx, shown, n);
        }
    }
    fs_app_cn_check(app); /* the cards show what is on CTRNAND now */
}
