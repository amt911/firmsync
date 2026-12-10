// FirmSync — UI demo: the citro2d screens filled with sample data, for screenshots and for trying
// the screens without touching anything. Built only with -DFIRMSYNC_UI_DEMO (then it replaces the
// app's main): tools/dkp.sh make CFLAGS_EXTRA="-DFIRMSYNC_UI_DEMO [-DFIRMSYNC_UI_DEMO_SCREEN=n]
// [-DFIRMSYNC_UI_DEMO_LANG=1]". Screens: 0 main, 1 confirm dialog, 2 log viewer, 3 progress bar.
// R or the EN/ES chip flips the language (English is the default); the sample data follows.
#ifdef FIRMSYNC_UI_DEMO
#include <3ds.h>
#include <stdio.h>
#include <string.h>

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
    snprintf(m->version, sizeof(m->version), "v%s", FIRMSYNC_VERSION);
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
#if FIRMSYNC_UI_DEMO_SCREEN == 1
    (void)demo_confirm(ui, &m);
#elif FIRMSYNC_UI_DEMO_SCREEN == 2
    demo_log(ui, &m);
#endif

    while (!exiting && aptMainLoop()) {
        hidScanInput();
        touchPosition tp = {0, 0};
        u32 down = hidKeysDown();
        bool touched = (down & KEY_TOUCH) != 0;
        if (touched)
            hidTouchRead(&tp);

        switch (fs_ui_poll(&m, down, touched, tp.px, tp.py)) {
        case FS_UI_ACT_EXIT:
            exiting = true;
            break;
        case FS_UI_ACT_LOG:
            demo_log(ui, &m);
            break;
        case FS_UI_ACT_TOGGLE_LANG: {
            int lang = m.lang == 1 ? 0 : 1;
            int permille = m.progress_permille;
            fill_demo_model(&m, lang);
            m.progress_permille = permille;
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
