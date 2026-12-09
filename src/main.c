// FirmSync — UI demo (milestone 9, step 1): the citro2d screens filled with sample data.
// The real app wiring (network, files, state) replaces fill_demo_model() and the action handlers.
// Compile-time screenshot switch: -DFIRMSYNC_UI_DEMO_SCREEN=n opens straight on screen n
// (0 main, 1 confirm dialog, 2 log viewer, 3 progress bar); see docs/agents/testing.md.
#include <3ds.h>
#include <stdio.h>
#include <string.h>

#include "ui/model.h"
#include "ui/ui.h"

#ifndef FIRMSYNC_VERSION
#error "FIRMSYNC_VERSION must be defined by the Makefile"
#endif

#ifndef FIRMSYNC_UI_DEMO_SCREEN
#define FIRMSYNC_UI_DEMO_SCREEN 0
#endif

static void set_field(fs_ui_field *f, const char *label, const char *value)
{
    snprintf(f->label, sizeof(f->label), "%s", label);
    snprintf(f->value, sizeof(f->value), "%s", value);
}

static void fill_demo_model(fs_ui_model *m)
{
    memset(m, 0, sizeof(*m));
    snprintf(m->version, sizeof(m->version), "v%s", FIRMSYNC_VERSION);
    m->battery_percent = 82;
    m->wifi_bars = 3;
    m->progress_permille = -1;

    fs_ui_card *l = &m->cards[0];
    snprintf(l->title, sizeof(l->title), "Luma3DS");
    l->status = FS_UI_UP_TO_DATE;
    snprintf(l->status_text, sizeof(l->status_text), "Al día");
    set_field(&l->fields[0], "En ejecución", "v13.5");
    set_field(&l->fields[1], "En la SD", "v13.5");
    set_field(&l->fields[2], "Última", "v13.5");
    l->note_ok = true;
    snprintf(l->note, sizeof(l->note), "CTRNAND: igual que la SD");

    fs_ui_card *g = &m->cards[1];
    snprintf(g->title, sizeof(g->title), "GodMode9");
    g->status = FS_UI_UPDATE_AVAILABLE;
    snprintf(g->status_text, sizeof(g->status_text), "Actualización disponible");
    set_field(&g->fields[0], "En la SD", "v2.2.2");
    set_field(&g->fields[1], "Última", "v2.2.3");
    set_field(&g->fields[2], "Carpeta gm9/", "21 archivos");
    g->note_ok = false;
    snprintf(g->note, sizeof(g->note), "Tus 2 scripts propios se conservan");

    m->action_enabled[FS_UI_ACT_CHECK] = true;
    m->action_enabled[FS_UI_ACT_UPDATE_GM9] = true;
    snprintf(m->footer, sizeof(m->footer), "Comprobado hace 1 min  —  GitHub: 58 consultas libres");
}

static const char *const DEMO_CONFIRM[] = {
    "Archivo: GodMode9-v2.2.3.firm",
    "Destino: /luma/payloads/GodMode9.firm",
    "SHA-256: 3f7a9c1e…b2d40e86",
};

static bool demo_confirm(fs_ui *ui, const fs_ui_model *m)
{
    return fs_ui_confirm(ui, m, "¿Escribir en la SD?", DEMO_CONFIRM, 3, true);
}

static void demo_log(fs_ui *ui, const fs_ui_model *m)
{
    static char store[30][72];
    const char *lines[30];
    for (int i = 0; i < 30; i++) {
        snprintf(store[i], sizeof(store[i]), "[%02d:%02d] Línea de registro de ejemplo número %d", 12, i, i + 1);
        lines[i] = store[i];
    }
    fs_ui_show_log(ui, m, lines, 30);
}

static void console_fallback(void)
{
    gfxInitDefault();
    PrintConsole top;
    consoleInit(GFX_TOP, &top);
    printf("FirmSync v%s\n", FIRMSYNC_VERSION);
    printf("No se pudo iniciar la interfaz grafica.\nPulsa START para salir.\n");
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
    fs_ui *ui = fs_ui_init();
    if (ui == NULL) {
        console_fallback();
        return 0;
    }

    fs_ui_model m;
    fill_demo_model(&m);
#if FIRMSYNC_UI_DEMO_SCREEN == 3
    m.progress_permille = 360;
    snprintf(m.progress_label, sizeof(m.progress_label), "Descargando GodMode9… 1,2 / 3,4 MB");
    snprintf(m.message, sizeof(m.message), "Descargando desde GitHub. No apagues la consola.");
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
        case FS_UI_ACT_CHECK:
            m.message_is_error = false;
            snprintf(m.message, sizeof(m.message), "Comprobación: pendiente de conectar la red");
            break;
        case FS_UI_ACT_UPDATE_LUMA:
        case FS_UI_ACT_SYNC_CTRNAND:
        case FS_UI_ACT_UPDATE_GM9:
            m.message_is_error = false;
            snprintf(m.message, sizeof(m.message), "Pendiente de conectar la red");
            if (demo_confirm(ui, &m)) {
                m.message_is_error = true;
                snprintf(m.message, sizeof(m.message), "Demostración: no se escribió nada");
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
