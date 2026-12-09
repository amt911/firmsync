// FirmSync — milestone 4: check and download updates, shown on the text console.
// (The citro2d front end on feat/ui-citro2d replaces this screen when both are merged.)
#include <3ds.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "core/text.h"
#include "log.h"
#include "version.h"

typedef struct {
    PrintConsole top, bottom;
    int last_permille;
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

static const char *status_text(const fs_comp *c)
{
    switch (c->status) {
    case FS_CS_UNKNOWN: return "sin comprobar";
    case FS_CS_UP_TO_DATE: return "al día";
    case FS_CS_UPDATE: return c->latest.version_known ? "actualización disponible" : "versión desconocida";
    case FS_CS_DOWNLOADED: return "descargada y verificada";
    case FS_CS_ERROR: return "error";
    }
    return "?";
}

static void draw(screens *s, const fs_app *app)
{
    char v[24];
    consoleSelect(&s->top);
    consoleClear();
    say("FirmSync v%s\n", FIRMSYNC_VERSION);
    say("--------------------------------------------------\n");
    if (app->luma_running) {
        fs_version_format(&app->running, v, sizeof(v));
        say("Luma3DS en ejecución: %s\n\n", v);
    } else {
        say("Luma3DS en ejecución: no detectado\n\n");
    }
    for (int i = 0; i < 2; i++) {
        const fs_comp *c = &app->comps[i];
        if (!c->enabled) {
            say("%-9s desactivado en config.ini\n\n", c->name);
            continue;
        }
        if (c->have_sd) {
            fs_version_format(&c->sd, v, sizeof(v));
        } else {
            snprintf(v, sizeof(v), "no encontrada");
        }
        say("%-9s SD: %s", c->name, v);
        if (c->checked) {
            say("   última: %s", c->latest.tag);
        }
        say("\n          %s\n", status_text(c));
        if (c->status == FS_CS_ERROR && c->error[0]) {
            say("          %.80s\n", c->error);
        }
        say("\n");
    }
    if (app->rate_remaining >= 0) {
        say("GitHub: %d consultas libres esta hora\n", app->rate_remaining);
    }
    say("--------------------------------------------------\n");
    say("(A) Comprobar actualizaciones\n(B) Descargar las actualizaciones a tmp/\n");
    say("(SELECT) Ver registro   (START) Salir\n");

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
        say("\rDescargando... %3d %%  (%llu / %llu KB)", permille / 10, (unsigned long long)(done / 1024),
            (unsigned long long)(total / 1024));
        gfxFlushBuffers();
        gfxSwapBuffers();
    }
    return aptMainLoop();
}

static void show_log(screens *s)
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
    say("Registro: sdmc:/3ds/firmsync/log.txt\nPulsa B para volver.\n");
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_B) {
            break;
        }
        gspWaitForVBlank();
    }
}

int main(void)
{
    gfxInitDefault();
    screens s;
    memset(&s, 0, sizeof(s));
    consoleInit(GFX_TOP, &s.top);
    consoleInit(GFX_BOTTOM, &s.bottom);
    Result rc = romfsInit();

    static fs_app app; /* the app state: the one mutable "global", kept off the stack */
    fs_app_init(&app);
    if (R_FAILED(rc)) {
        snprintf(app.message, sizeof(app.message), "No se pudo abrir romfs (0x%08lX): sin certificados.",
                 (unsigned long)rc);
        app.message_is_error = true;
        fs_log("ERROR romfsInit 0x%08lX", (unsigned long)rc);
    }
    draw(&s, &app);

#ifdef FIRMSYNC_AUTORUN
    /* Smoke-test build only (make CFLAGS_EXTRA=-DFIRMSYNC_AUTORUN): check and download once without
     * input, for emulator runs that cannot press buttons. Never in a release build. */
    fs_app_check(&app);
    for (int i = 0; i < 2; i++) {
        if (app.comps[i].enabled && app.comps[i].status == FS_CS_UPDATE) {
            s.last_permille = -100;
            fs_app_download(&app, i, on_progress, &s);
        }
    }
    draw(&s, &app);
#endif

    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown();
        if (down & KEY_START) {
            break;
        }
        if (down & KEY_A) {
            consoleSelect(&s.bottom);
            say("Comprobando...\n");
            fs_app_check(&app);
            draw(&s, &app);
        } else if (down & KEY_B) {
            for (int i = 0; i < 2; i++) {
                if (app.comps[i].enabled && app.comps[i].status == FS_CS_UPDATE) {
                    s.last_permille = -100;
                    consoleSelect(&s.bottom);
                    say("\n%s %s\n", app.comps[i].name, app.comps[i].latest.tag);
                    fs_app_download(&app, i, on_progress, &s);
                }
            }
            draw(&s, &app);
        } else if (down & KEY_SELECT) {
            show_log(&s);
            draw(&s, &app);
        }
        gspWaitForVBlank();
    }

    fs_app_exit(&app);
    romfsExit();
    gfxExit();
    return 0;
}
