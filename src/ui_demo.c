// FirmSync — UI demo: the citro2d screens filled with sample data, for screenshots and for trying
// the screens without touching anything. Built only with -DFIRMSYNC_UI_DEMO (then it replaces the
// app's main): tools/dkp.sh make CFLAGS_EXTRA="-DFIRMSYNC_UI_DEMO [-DFIRMSYNC_UI_DEMO_SCREEN=n]
// [-DFIRMSYNC_UI_DEMO_LANG=1]". Screens: 0 main, 1 confirm dialog, 2 log viewer, 3 progress bar, 4 Universal-DB results
// with icons (the sheets are read from sdmc:/3ds/firmsync/udb/universal-db-{0,1}.t3x: seed them; without them: tiles).
// R or the EN/ES chip flips the language (English is the default); the sample data follows.
// D-pad left/right (or the tabs) switch between the Firmware and Apps pages; the Apps page has 8 sample rows, D-pad up/down moves
// the selection. -DFIRMSYNC_UI_DEMO_AUTOPLAY injects a fixed timeline of those actions (table AUTOPLAY below, ms since the start)
// through the same code path real input uses, and logs each one ("autoplay: <index> <action>") to log.txt so tools/azahar/drive.py's
// `until TEXT` can sync on it. Real input keeps working; without the flag nothing changes. The emulator harness can only touch
// the screen, so this is how motion (slide, glide) is photographed. sdmc:/3ds/firmsync must exist (seed it).
#ifdef FIRMSYNC_UI_DEMO
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/t3x.h"
#include "core/ui_text.h"
#include "core/ui_view.h"
#include "core/ui_layout.h"
#include "fsutil.h"
#include "log.h"
#include "ui/model.h"
#include "ui/ui.h"

#include "version.h"

#ifndef FIRMSYNC_UI_DEMO_SCREEN
#define FIRMSYNC_UI_DEMO_SCREEN 0
#endif
#ifndef FIRMSYNC_UI_DEMO_LANG
#define FIRMSYNC_UI_DEMO_LANG 0
#endif

/* Sample text in both languages: en for lang 0, es for lang 1. */
static const char *tr(int lang, const char *en, const char *es)
{
    return lang == 1 ? es : en;
}

static void set_field(fs_ui_field *f, const char *label, const char *value)
{
    snprintf(f->label, sizeof(f->label), "%s", label);
    snprintf(f->value, sizeof(f->value), "%s", value);
}

static void fill_demo_model(fs_ui_model *m, int lang)
{
    memset(m, 0, sizeof(*m));
    m->lang = lang;
    m->sound_on = lang == 0; /* both looks of the chip */
    /* Like fs_ui_build_model: a git-describe version can outgrow the field, so cut it instead of truncating in snprintf. */
    char ver[64];
    snprintf(ver, sizeof(ver), "v%s", FIRMSYNC_VERSION);
    fs_ui_sanitize(ver, m->version, sizeof(m->version));
    m->battery_percent = 82;
    m->wifi_bars = 3;
    m->progress_permille = -1;

    fs_ui_card *l = &m->cards[0];
    snprintf(l->title, sizeof(l->title), "Luma3DS");
    l->status = FS_UI_UP_TO_DATE;
    snprintf(l->status_text, sizeof(l->status_text), "%s", tr(lang, "Up to date", "Al día"));
    set_field(&l->fields[0], tr(lang, "Running", "En ejecución"), "v13.5");
    set_field(&l->fields[1], tr(lang, "On the SD", "En la SD"), "v13.5");
    set_field(&l->fields[2], tr(lang, "Latest", "Última"), "v13.5");
    l->note_ok = true;
    snprintf(l->note, sizeof(l->note), "%s", tr(lang, "CTRNAND: same as the SD", "CTRNAND: igual que la SD"));

    fs_ui_card *g = &m->cards[1];
    snprintf(g->title, sizeof(g->title), "GodMode9");
    g->status = FS_UI_UPDATE_AVAILABLE;
    snprintf(g->status_text, sizeof(g->status_text), "%s",
             tr(lang, "Update available", "Actualización disponible"));
    set_field(&g->fields[0], tr(lang, "On the SD", "En la SD"), "v2.2.2");
    set_field(&g->fields[1], tr(lang, "Latest", "Última"), "v2.2.3");
    set_field(&g->fields[2], tr(lang, "gm9/ folder", "Carpeta gm9/"), tr(lang, "21 files", "21 archivos"));
    g->note_ok = false;
    snprintf(g->note, sizeof(g->note), "%s",
             tr(lang, "Your 2 custom scripts are kept", "Tus 2 scripts propios se conservan"));

    static const struct {
        const char *name, *versions;
        fs_ui_status st;
        const char *en, *es;
    } APPS[8] = {
        {"Checkpoint", "v3.9.1", FS_UI_UP_TO_DATE, "Up to date", "Al día"},
        {"FBI", "v2.6.0 -> v2.6.1", FS_UI_UPDATE_AVAILABLE, "Update available", "Actualización disponible"},
        {"Universal-Updater", "v3.3.0", FS_UI_UP_TO_DATE, "Up to date", "Al día"},
        {"GodMode9", "v2.2.2 -> v2.2.3", FS_UI_UPDATE_AVAILABLE, "Update available", "Actualización disponible"},
        {"3DShell", "v1.4", FS_UI_UP_TO_DATE, "Up to date", "Al día"},
        {"Anemone3DS", "not installed", FS_UI_UNKNOWN, "Not installed", "No instalada"},
        {"Mandy", "v0.6", FS_UI_UP_TO_DATE, "Up to date", "Al día"},
        {"ftpd", "v3.1.0", FS_UI_UP_TO_DATE, "Up to date", "Al día"},
    };
    m->napps = 8;
    for (int i = 0; i < 8; i++) {
        fs_ui_app_row *r = &m->apps[i];
        snprintf(r->name, sizeof(r->name), "%s", APPS[i].name);
        snprintf(r->versions, sizeof(r->versions), "%s", APPS[i].versions);
        r->status = APPS[i].st;
        snprintf(r->status_text, sizeof(r->status_text), "%s", tr(lang, APPS[i].en, APPS[i].es));
        snprintf(r->source, sizeof(r->source), "GitHub");
    }
    snprintf(m->install_line1, sizeof(m->install_line1), "%s", tr(lang, "Install", "Instalar"));
    snprintf(m->install_line2, sizeof(m->install_line2), "%s", APPS[0].name);

    m->action_enabled[FS_UI_ACT_CHECK] = true;
    m->action_enabled[FS_UI_ACT_UPDATE_GM9] = true;
    snprintf(m->footer, sizeof(m->footer), "%s",
             tr(lang, "Checked 1 min ago  —  GitHub: 58 requests left",
                "Comprobado hace 1 min  —  GitHub: 58 consultas libres"));
}

static bool demo_confirm(fs_ui *ui, const fs_ui_model *m)
{
    int l = m->lang;
    char file[64], dest[64];
    snprintf(file, sizeof(file), "%s GodMode9-v2.2.3.firm", tr(l, "File:", "Archivo:"));
    snprintf(dest, sizeof(dest), "%s /luma/payloads/GodMode9.firm", tr(l, "Destination:", "Destino:"));
    const char *lines[3] = {file, dest, "SHA-256: 3f7a9c1e…b2d40e86"};
    return fs_ui_confirm(ui, m, tr(l, "Write to the SD card?", "¿Escribir en la SD?"), lines, 3, true);
}

static void demo_log(fs_ui *ui, const fs_ui_model *m)
{
    char store[30][400];
    const char *lines[30];
    for (int i = 0; i < 30; i++) {
        snprintf(store[i], sizeof(store[i]), tr(m->lang, "[%02d:%02d] Sample log line number %d\n",
                                                 "[%02d:%02d] Línea de registro de ejemplo número %d\n"),
                 12, i, i + 1);
        if (i % 7 == 3) /* a few long lines: they wrap instead of shrinking */
            snprintf(store[i], sizeof(store[i]), "[12:%02d] ERROR: could not write sdmc:/luma/payloads/GodMode9.firm.new (a very long path that does not fit one row): 0xC8804478, the file stays as it was and nothing else was touched; Averiguaci\xC3\xB3n \xE2\x80\xA6 SupercalifragilisticexpialidociousSupercalifragilisticexpialidocious\n", i);
        lines[i] = store[i]; /* trailing '\n' on purpose: the UI draws control characters as spaces */
    }
    fs_ui_show_log(ui, m, lines, 30);
}

#if FIRMSYNC_UI_DEMO_SCREEN == 4
/* Sample results: the first ones have a sheet icon, then an entry without one (-1), one past the last sheet, the
 * background (0, never drawn as an icon) and a Japanese title. */
static const struct {
    const char *title, *author, *version;
    int icon;
    uint32_t color;
} DEMO_UDB[] = {
    {"Checkpoint", "FlagBrew", "v3.9.1", 1, 0x2f6fb5},
    {"Universal-Updater", "Universal-Team", "v3.3.0", 2, 0x6a3fb5},
    {"GodMode9", "d0k3", "v2.2.1", 3, 0x2a7f62},
    {"FBI", "Steveice10", "v2.6.1", 50, 0xb54a2f},
    {"A very long application title that cannot fit the row", "Someone With A Long Name", "v10.20.30", 120, 0x8a6a1f},
    {"Homebrew without an icon", "Nobody", "v1.0", -1, 0xc0392b},
    {"Newer than the sheets", "Nobody", "v2.0", 99999, 0x16a085},
    {"Index zero", "Nobody", "v0.1", 0, 0xf1c40f},
    {"\xE3\x83\x86\xE3\x82\xB9\xE3\x83\x88", "Japan", "v1", -1, 0x30406a},
};
#define DEMO_UDB_N ((int)(sizeof(DEMO_UDB) / sizeof(DEMO_UDB[0])))

static void demo_udb(fs_ui *ui, const fs_ui_model *m)
{
    fs_udb_sheet sheets[2];
    int ns = 0;
    char path[64];
    memset(sheets, 0, sizeof(sheets));
    for (int i = 0; i < 2; i++) {
        snprintf(path, sizeof(path), "sdmc:/3ds/firmsync/udb/universal-db-%d.t3x", i);
        char err[96] = "";
        if (!fs_read_file(path, FS_UDB_SHEET_BYTES_MAX, &sheets[i].data, &sheets[i].len))
            break;
        if (!fs_t3x_check((fs_lang)m->lang, sheets[i].data, sheets[i].len, &sheets[i].info, err, sizeof(err))) {
            free(sheets[i].data);
            sheets[i].data = NULL;
            break;
        }
        ns++;
    }
    if (ns > 0)
        (void)fs_ui_icons_load(ui, (fs_lang)m->lang, sheets, ns);
    fs_udb_sheets_free(sheets, ns);

    static fs_ui_app_row rows[DEMO_UDB_N];
    fs_ui_udb_entry e[DEMO_UDB_N];
    for (int i = 0; i < DEMO_UDB_N; i++) {
        memset(&e[i], 0, sizeof(e[i]));
        e[i].title = DEMO_UDB[i].title;
        e[i].author = DEMO_UDB[i].author;
        e[i].version = DEMO_UDB[i].version;
        e[i].has_3dsx = true;
        e[i].has_cia = i % 2 == 0;
        e[i].size_3dsx = 1500000;
        e[i].size_cia = 2400000;
        e[i].listed = i == 2;
        e[i].description = tr(m->lang, "A sample description of what the app does.", "Una descripción de ejemplo de lo que hace la app.");
        e[i].icon_index = DEMO_UDB[i].icon; /* explicit: a hand-built entry would default to 0 */
        e[i].color = DEMO_UDB[i].color;
        e[i].has_color = true;
        fs_ui_build_udb_row(m->lang, &e[i], &rows[i]);
    }
    for (;;) {
        int pick = fs_ui_pick_list(ui, m, "demo", rows, DEMO_UDB_N, tr(m->lang, "3 more: search for something longer", "3 más: busca algo más concreto"));
        if (pick < 0)
            break;
        char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
        const char *shown[FS_UI_CONFIRM_MAX_LINES];
        int n = fs_ui_build_udb_entry_confirm(m->lang, &e[pick], title, sizeof(title), lines);
        for (int k = 0; k < n; k++)
            shown[k] = lines[k];
        fs_ui_icon icon;
        fs_ui_build_udb_icon(&e[pick], &icon);
        (void)fs_ui_confirm_icon(ui, m, title, shown, n, false, &icon);
    }
    fs_ui_icons_free(ui);
}
#endif

#ifdef FIRMSYNC_UI_DEMO_AUTOPLAY
/* The fixed timeline, ms since the first frame. Add entries (X to open the confirm, B to close it) at the end, in time order. */
static const struct {
    uint32_t at_ms;
    fs_ui_action act;
    const char *name;
} AUTOPLAY[] = {
#define AP_DOWN(t) {(t), FS_UI_ACT_SELECT_DOWN, "down"}
#define AP_UP(t) {(t), FS_UI_ACT_SELECT_UP, "up"}
    {4000, FS_UI_ACT_PAGE_APPS, "page apps"}, /* rest 4 s after the start-up, then to the Apps page */
    /* hold D-pad down: 7 steps 50 ms apart (all 8 rows), rest from 6000 */
    AP_DOWN(8000), AP_DOWN(8050), AP_DOWN(8100), AP_DOWN(8150), AP_DOWN(8200), AP_DOWN(8250), AP_DOWN(8300),
    /* hold D-pad up: 7 steps 50 ms apart, rest from 8300 */
    AP_UP(11000), AP_UP(11050), AP_UP(11100), AP_UP(11150), AP_UP(11200), AP_UP(11250), AP_UP(11300),
    /* 3 single steps down, 300 ms apart, rest after */
    AP_DOWN(14000), AP_DOWN(14300), AP_DOWN(14600),
    {17500, FS_UI_ACT_PAGE_FIRMWARE, "page firmware"}, /* back, then rest */
    {20000, FS_UI_ACT_NONE, "card 0 checking"},        /* demo only: card 0's pill pulses for 2.5 s ... */
    {22500, FS_UI_ACT_NONE, "card 0 update"},          /* ... then cross-fades to a wider "update available" */
};
#define AUTOPLAY_N ((int)(sizeof(AUTOPLAY) / sizeof(AUTOPLAY[0])))

/* The next action due `elapsed` ms after the start (one per frame), or FS_UI_ACT_NONE. */
static fs_ui_action autoplay_next(uint64_t elapsed, int *next)
{
    if (*next >= AUTOPLAY_N || elapsed < AUTOPLAY[*next].at_ms)
        return FS_UI_ACT_NONE;
    fs_log("autoplay: %d %s", *next, AUTOPLAY[*next].name); /* the index makes each line unique for `until` */
    return AUTOPLAY[(*next)++].act;
}
#endif

#ifdef FIRMSYNC_UI_DEMO_AUTOPLAY
/* Demo-only: card 0 changes its own status, to show the pill motion. */
static void demo_card0(fs_ui_model *m, fs_ui_status st)
{
    fs_ui_card *c = &m->cards[0];
    c->status = st;
    const char *en = st == FS_UI_CHECKING ? "Checking" : "Update available";
    const char *es = st == FS_UI_CHECKING ? "Comprobando" : "Actualización disponible";
    snprintf(c->status_text, sizeof(c->status_text), "%s", tr(m->lang, en, es));
}

#if FIRMSYNC_UI_DEMO_SCREEN == 3
/* Demo-only, screen 3: from 4 s after the start +150 permille every 400 ms up to 1000, then once more from 0 (a new operation: the bar jumps back). */
static void demo_progress(fs_ui_model *m)
{
    static uint64_t last = 0;
    static int restarts = 0;
    uint64_t now = osGetTime();
    if (last == 0)
        last = now + 4000; /* a pause first, so a recording can start at 285 */
    if (now < last + 400)
        return;
    last = now;
    if (m->progress_permille < 1000)
        m->progress_permille = m->progress_permille + 150 > 1000 ? 1000 : m->progress_permille + 150;
    else if (restarts == 0) {
        restarts = 1;
        m->progress_permille = 0;
    }
}
#endif
#endif /* AUTOPLAY */

static void console_fallback(const char *why)
{
    gfxInitDefault();
    PrintConsole top;
    consoleInit(GFX_TOP, &top);
    printf("FirmSync v%s\n", FIRMSYNC_VERSION);
    printf("Could not start the graphical interface:\n%s\nPress START to exit.\n", why);
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START)
            break;
        gspWaitForVBlank();
    }
    gfxExit();
}

int main(void)
{
    const char *why = "";
    fs_ui *ui = fs_ui_init(&why);
    if (ui == NULL) {
        console_fallback(why);
        return 0;
    }

    fs_ui_model m;
    if (R_SUCCEEDED(romfsInit()))
        fs_ui_load_fonts(ui);
    fill_demo_model(&m, FIRMSYNC_UI_DEMO_LANG);
#if FIRMSYNC_UI_DEMO_SCREEN == 3
    m.progress_permille = 285;
    m.progress_spinner = true;
    snprintf(m.progress_label, sizeof(m.progress_label), "%s",
             tr(m.lang, "Checking Checkpoint (5/14)…", "Comprobando Checkpoint (5/14)…"));
    snprintf(m.progress_hint, sizeof(m.progress_hint), "%s", tr(m.lang, "B: cancel", "B: cancelar"));
    snprintf(m.message, sizeof(m.message), "%s", tr(m.lang, "Checking…", "Comprobando…"));
#endif

    bool exiting = false;
#ifdef FIRMSYNC_UI_DEMO_AUTOPLAY
    int ap_next = 0;
    uint64_t ap_start = 0;
#endif
#if FIRMSYNC_UI_DEMO_SCREEN == 1
    (void)demo_confirm(ui, &m);
#elif FIRMSYNC_UI_DEMO_SCREEN == 2
    demo_log(ui, &m);
#elif FIRMSYNC_UI_DEMO_SCREEN == 4
    demo_udb(ui, &m); /* B on the list comes back here: the main screen, where START exits */
#endif

    while (!exiting && aptMainLoop()) {
        hidScanInput();
        touchPosition tp = {0, 0};
        u32 down = hidKeysDown();
        bool touched = (down & KEY_TOUCH) != 0;
        if (touched)
            hidTouchRead(&tp);

        fs_ui_action act = fs_ui_poll(&m, down, touched, tp.px, tp.py);
#ifdef FIRMSYNC_UI_DEMO_AUTOPLAY
        if (ap_start == 0)
            ap_start = osGetTime();
        if (act == FS_UI_ACT_NONE) {
            int idx = ap_next;
            act = autoplay_next(osGetTime() - ap_start, &ap_next);
            if (ap_next != idx && act == FS_UI_ACT_NONE) /* a model change of the demo itself */
                demo_card0(&m, idx == AUTOPLAY_N - 2 ? FS_UI_CHECKING : FS_UI_UPDATE_AVAILABLE);
        }
#endif
#if FIRMSYNC_UI_DEMO_SCREEN == 3 && defined(FIRMSYNC_UI_DEMO_AUTOPLAY)
        demo_progress(&m); /* steps the bar so the follow shows */
#endif
        if (fs_ui_press(ui, act)) /* as in main.c: one frame of the pressed control, then the action */
            fs_ui_draw(ui, &m);
        switch (act) {
        case FS_UI_ACT_PAGE_FIRMWARE:
            m.page = 0;
            break;
        case FS_UI_ACT_PAGE_APPS:
            m.page = 1;
            break;
        case FS_UI_ACT_SELECT_UP:
        case FS_UI_ACT_SELECT_DOWN:
            if (m.page == 1) {
                m.app_selected = fs_ui_select_move(m.app_selected, m.napps, act == FS_UI_ACT_SELECT_UP ? -1 : 1);
                m.app_scroll = fs_ui_apps_scroll(m.app_selected, m.app_scroll, m.napps);
            }
            break;
        case FS_UI_ACT_EXIT:
            exiting = true;
            break;
        case FS_UI_ACT_LOG:
            demo_log(ui, &m);
            break;
        case FS_UI_ACT_TOGGLE_LANG: {
            int lang = m.lang == 1 ? 0 : 1;
            int permille = m.progress_permille, page = m.page, sel = m.app_selected, scroll = m.app_scroll;
            fill_demo_model(&m, lang);
            m.progress_permille = permille;
            m.page = page;
            m.app_selected = sel;
            m.app_scroll = scroll;
            break;
        }
        case FS_UI_ACT_CHECK:
            m.message_is_error = false;
            snprintf(m.message, sizeof(m.message), "%s",
                     tr(m.lang, "Check: network not connected yet", "Comprobación: pendiente de conectar la red"));
            break;
        case FS_UI_ACT_UPDATE_LUMA:
        case FS_UI_ACT_SYNC_CTRNAND:
        case FS_UI_ACT_UPDATE_GM9:
            m.message_is_error = false;
            snprintf(m.message, sizeof(m.message), "%s", tr(m.lang, "Network not connected yet", "Pendiente de conectar la red"));
            if (demo_confirm(ui, &m)) {
                m.message_is_error = true;
                snprintf(m.message, sizeof(m.message), "%s",
                         tr(m.lang, "Demo: nothing was written", "Demostración: no se escribió nada"));
            }
            break;
        case FS_UI_ACT_NONE:
        case FS_UI_ACT_COUNT:
        default:
            break;
        }
        fs_ui_draw(ui, &m);
    }

    fs_ui_exit(ui);
    return 0;
}

#endif /* FIRMSYNC_UI_DEMO */
