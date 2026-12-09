// citro2d front end, style "A · Noche" (see include/ui/ui.h). Geometry of the bottom screen lives
// in src/core/ui_layout.c (pure, host-tested); everything here needs libctru/citro2d.
#include "ui/ui.h"

#include <3ds.h>
#include <citro2d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/ui_layout.h"
#include "icon_t3x.h"

/* The pure layer's key bits must be libctru's. */
typedef char key_a_matches_[(FS_UI_KEY_A == KEY_A) ? 1 : -1];
typedef char key_b_matches_[(FS_UI_KEY_B == KEY_B) ? 1 : -1];
typedef char key_select_matches_[(FS_UI_KEY_SELECT == KEY_SELECT) ? 1 : -1];
typedef char key_start_matches_[(FS_UI_KEY_START == KEY_START) ? 1 : -1];
typedef char key_l_matches_[(FS_UI_KEY_L == KEY_L) ? 1 : -1];
typedef char key_x_matches_[(FS_UI_KEY_X == KEY_X) ? 1 : -1];
typedef char key_y_matches_[(FS_UI_KEY_Y == KEY_Y) ? 1 : -1];

#define TOP_W 400
#define TOP_H 240
#define TEXT_GLYPHS 4096
/* Text scale for a "mockup pixel size" (the mockup was drawn in Noto Sans px). */
#define PX(n) ((n) * 0.043f)

/* Same layout as C2D_Color32(r, g, b, 255), but a constant expression (static tables). */
#define COL(r, g, b) ((u32)(r) | ((u32)(g) << 8) | ((u32)(b) << 16) | 0xFF000000u)
#define C_BG COL(20, 26, 46)
#define C_HEADER COL(14, 18, 34)
#define C_CARD COL(32, 42, 72)
#define C_CARD_LINE COL(48, 60, 96)
#define C_TEXT COL(238, 242, 250)
#define C_MUTED COL(150, 162, 190)
#define C_OK COL(98, 196, 160)
#define C_ON_OK COL(12, 40, 30)
#define C_WARN COL(242, 184, 75)
#define C_ON_WARN COL(60, 40, 0)
#define C_ERR COL(235, 105, 105)
#define C_ON_ERR COL(50, 10, 10)
#define C_DISABLED COL(26, 33, 58)
#define C_BTN_X COL(120, 160, 255)
#define C_BTN_L COL(220, 120, 200)
#define C_ON_BTN COL(14, 18, 34)
#define C_DIM COL(70, 82, 118)

struct fs_ui {
    C3D_RenderTarget *top;
    C3D_RenderTarget *bottom;
    C2D_TextBuf buf;
    C2D_Font font; /* NULL = system font */
    C2D_SpriteSheet sheet;
    C2D_Sprite icon;
    bool has_icon;
};

/* ---- drawing helpers ------------------------------------------------------------------------ */

enum { ALIGN_LEFT, ALIGN_RIGHT, ALIGN_CENTER };

/* Draws `str` with its vertical centre at y. `maxw` > 0 shrinks the text (down to 60 %) to fit.
 * Returns the drawn width. `bold` is faked by a second pass half a pixel to the right. */
static float text(fs_ui *ui, const char *str, float x, float y, float px, u32 color, int align,
                  bool bold, float maxw)
{
    C2D_Text t;
    float w, h, scale = PX(px);
    if (str == NULL || str[0] == '\0')
        return 0.0f;
    C2D_TextFontParse(&t, ui->font, ui->buf, str);
    C2D_TextOptimize(&t);
    C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    if (maxw > 0.0f && w > maxw) {
        float k = maxw / w;
        if (k < 0.6f)
            k = 0.6f;
        scale *= k;
        C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    }
    float left = align == ALIGN_RIGHT ? x - w : align == ALIGN_CENTER ? x - w / 2.0f : x;
    float top = y - h / 2.0f;
    C2D_DrawText(&t, C2D_WithColor, left, top, 0.0f, scale, scale, color);
    if (bold)
        C2D_DrawText(&t, C2D_WithColor, left + 0.6f, top, 0.0f, scale, scale, color);
    return w;
}

static float text_width(fs_ui *ui, const char *str, float px)
{
    C2D_Text t;
    float w, h;
    if (str == NULL || str[0] == '\0')
        return 0.0f;
    C2D_TextFontParse(&t, ui->font, ui->buf, str);
    C2D_TextGetDimensions(&t, PX(px), PX(px), &w, &h);
    return w;
}

static void rrect(float x, float y, float w, float h, float r, u32 c)
{
    if (r * 2.0f > h)
        r = h / 2.0f;
    if (r * 2.0f > w)
        r = w / 2.0f;
    C2D_DrawRectSolid(x + r, y, 0.0f, w - 2 * r, h, c);
    C2D_DrawRectSolid(x, y + r, 0.0f, r, h - 2 * r, c);
    C2D_DrawRectSolid(x + w - r, y + r, 0.0f, r, h - 2 * r, c);
    C2D_DrawCircleSolid(x + r, y + r, 0.0f, r, c);
    C2D_DrawCircleSolid(x + w - r - 1, y + r, 0.0f, r, c);
    C2D_DrawCircleSolid(x + r, y + h - r - 1, 0.0f, r, c);
    C2D_DrawCircleSolid(x + w - r - 1, y + h - r - 1, 0.0f, r, c);
}

/* Rounded rectangle with a border of `bw` px. */
static void rrect_outline(float x, float y, float w, float h, float r, u32 fill, u32 line, float bw)
{
    rrect(x, y, w, h, r, line);
    rrect(x + bw, y + bw, w - 2 * bw, h - 2 * bw, r - bw > 1 ? r - bw : 1, fill);
}

static void mark(float cx, float cy, bool ok)
{
    u32 col = ok ? C_OK : C_WARN;
    C2D_DrawCircleSolid(cx, cy, 0.0f, 6.0f, col);
    if (ok) {
        C2D_DrawLine(cx - 3, cy, C_CARD, cx - 1, cy + 3, C_CARD, 1.8f, 0.0f);
        C2D_DrawLine(cx - 1, cy + 3, C_CARD, cx + 4, cy - 3, C_CARD, 1.8f, 0.0f);
    } else {
        C2D_DrawRectSolid(cx - 0.8f, cy - 3.5f, 0.0f, 1.6f, 4.5f, C_CARD);
        C2D_DrawRectSolid(cx - 0.8f, cy + 2.0f, 0.0f, 1.6f, 1.6f, C_CARD);
    }
}

/* ---- top screen ----------------------------------------------------------------------------- */

static void draw_header(fs_ui *ui, const fs_ui_model *m)
{
    char buf[40];
    C2D_DrawRectSolid(0, 0, 0.0f, TOP_W, 28, C_HEADER);
    if (ui->has_icon) {
        C2D_SpriteSetPos(&ui->icon, 8, 3);
        C2D_SpriteSetScale(&ui->icon, 22.0f / 48.0f, 22.0f / 48.0f);
        C2D_DrawSprite(&ui->icon);
    }
    float w = text(ui, "FirmSync", 36, 14, 15, C_TEXT, ALIGN_LEFT, true, 0);
    text(ui, m->version, 36 + w + 8, 15, 10, C_MUTED, ALIGN_LEFT, false, 0);

    float right = 392;
    if (m->battery_percent >= 0 && m->battery_percent <= 100) {
        snprintf(buf, sizeof(buf), m->charging ? "Cargando %d %%" : "%d %%", m->battery_percent);
        right -= text(ui, buf, right, 14, 10, C_MUTED, ALIGN_RIGHT, false, 0) + 10;
    }
    for (int i = 0; i < 3; i++) {
        float h = 4.0f + 3.0f * i;
        u32 c = (m->wifi_bars >= 0 && i < m->wifi_bars) ? C_MUTED : C_DIM;
        C2D_DrawRectSolid(right - 14 + i * 5, 19 - h, 0.0f, 4, h, c);
    }
}

static void status_colors(fs_ui_status s, u32 *bg, u32 *fg)
{
    switch (s) {
    case FS_UI_UP_TO_DATE:
        *bg = C_OK, *fg = C_ON_OK;
        break;
    case FS_UI_UPDATE_AVAILABLE:
        *bg = C_WARN, *fg = C_ON_WARN;
        break;
    case FS_UI_DOWNLOADED:
        *bg = C_BTN_X, *fg = C_ON_BTN;
        break;
    case FS_UI_ERROR:
        *bg = C_ERR, *fg = C_ON_ERR;
        break;
    case FS_UI_CHECKING:
    case FS_UI_UNKNOWN:
    default:
        *bg = C_CARD_LINE, *fg = C_TEXT;
        break;
    }
}

static void draw_card(fs_ui *ui, const fs_ui_card *c, float y)
{
    u32 pbg, pfg;
    rrect_outline(8, y, 384, 88, 10, C_CARD, C_CARD_LINE, 1);
    text(ui, c->title, 20, y + 16, 14, C_TEXT, ALIGN_LEFT, true, 150);

    if (c->status_text[0] != '\0') {
        status_colors(c->status, &pbg, &pfg);
        float tw = text_width(ui, c->status_text, 9) + 0.6f;
        float maxw = 240;
        if (tw > maxw)
            tw = maxw;
        rrect(382 - (tw + 14), y + 8, tw + 14, 16, 8, pbg);
        text(ui, c->status_text, 382 - 7, y + 16, 9, pfg, ALIGN_RIGHT, true, maxw);
    }

    for (int i = 0; i < 3; i++) {
        float x = 20 + 110 * i;
        text(ui, c->fields[i].label, x, y + 40, 9, C_MUTED, ALIGN_LEFT, false, 104);
        text(ui, c->fields[i].value, x, y + 55, 13, C_TEXT, ALIGN_LEFT, true, 104);
    }
    if (c->note[0] != '\0') {
        mark(26, y + 75, c->note_ok);
        text(ui, c->note, 38, y + 75, 9, C_MUTED, ALIGN_LEFT, false, 345);
    }
}

static void draw_top_main(fs_ui *ui, const fs_ui_model *m)
{
    draw_header(ui, m);
    draw_card(ui, &m->cards[0], 36);
    draw_card(ui, &m->cards[1], 132);
    text(ui, m->footer, 200, 231, 9, C_MUTED, ALIGN_CENTER, false, 384);
}

/* ---- bottom screen -------------------------------------------------------------------------- */

static const struct {
    const char *line1;
    const char *line2;
    const char *key;
    u32 color;
} ACTIONS[FS_UI_ACT_COUNT] = {
    {"Comprobar", "actualizaciones", "A", C_OK},
    {"Actualizar", "Luma3DS (SD)", "X", C_BTN_X},
    {"Sincronizar", "SD con CTRNAND", "Y", C_WARN},
    {"Actualizar", "GodMode9", "L", C_BTN_L},
};

static void draw_bottom_bar(fs_ui *ui)
{
    C2D_DrawRectSolid(0, 208, 0.0f, FS_UI_BOTTOM_W, 32, C_HEADER);
    text(ui, "SELECT  Registro", 12, 224, 10, C_MUTED, ALIGN_LEFT, false, 0);
    text(ui, "START  Salir", 308, 224, 10, C_MUTED, ALIGN_RIGHT, false, 0);
}

static void draw_bottom_main(fs_ui *ui, const fs_ui_model *m)
{
    bool busy = m->progress_permille >= 0;
    char buf[8];

    if (busy) {
        text(ui, m->progress_label, 12, 11, 11, C_TEXT, ALIGN_LEFT, true, 296);
        int pm = m->progress_permille > 1000 ? 1000 : m->progress_permille;
        rrect(12, 22, 296, 6, 3, C_CARD_LINE);
        if (pm > 0) {
            float fw = 296.0f * (float)pm / 1000.0f;
            rrect(12, 22, fw < 6.0f ? 6.0f : fw, 6, 3, C_OK);
        }
    } else {
        text(ui, "Acciones", 12, 16, 13, C_TEXT, ALIGN_LEFT, true, 0);
        text(ui, "Toca o pulsa el botón", 308, 16, 9, C_MUTED, ALIGN_RIGHT, false, 0);
    }

    for (int i = 0; i < FS_UI_ACT_COUNT; i++) {
        fs_ui_rect r = fs_ui_action_rect(i);
        bool on = m->action_enabled[i] && !busy;
        u32 accent = ACTIONS[i].color;
        rrect_outline((float)r.x, (float)r.y, (float)r.w, (float)r.h, 12, on ? C_CARD : C_DISABLED,
                      on ? accent : C_CARD_LINE, 2);
        C2D_DrawCircleSolid((float)r.x + 22, (float)r.y + 36, 0.0f, 13, on ? accent : C_CARD_LINE);
        snprintf(buf, sizeof(buf), "%s", ACTIONS[i].key);
        text(ui, buf, (float)r.x + 22, (float)r.y + 36, 12, C_ON_BTN, ALIGN_CENTER, true, 0);
        text(ui, ACTIONS[i].line1, (float)r.x + 44, (float)r.y + 28, 12, on ? C_TEXT : C_MUTED,
             ALIGN_LEFT, true, 97);
        text(ui, ACTIONS[i].line2, (float)r.x + 44, (float)r.y + 45, 10, on ? C_TEXT : C_MUTED,
             ALIGN_LEFT, false, 97);
    }

    if (m->message[0] != '\0')
        text(ui, m->message, 12, 195, 10, m->message_is_error ? C_ERR : C_TEXT, ALIGN_LEFT, false, 296);
    draw_bottom_bar(ui);
}

static void draw_bottom_confirm(fs_ui *ui, const char *title, const char *const *lines, int nlines,
                                bool danger)
{
    u32 accent = danger ? C_WARN : C_OK;
    u32 on_accent = danger ? C_ON_WARN : C_ON_OK;
    fs_ui_rect p = fs_ui_confirm_panel_rect();
    rrect_outline((float)p.x, (float)p.y, (float)p.w, (float)p.h, 12, C_CARD, accent, 2);
    if (danger)
        mark((float)p.x + 20, (float)p.y + 20, false);
    text(ui, title, (float)p.x + (danger ? 34 : 16), (float)p.y + 20, 14, C_TEXT, ALIGN_LEFT, true,
         (float)p.w - 50);
    if (nlines > 6)
        nlines = 6;
    for (int i = 0; i < nlines; i++)
        text(ui, lines[i], (float)p.x + 16, (float)p.y + 46 + 17.0f * i, 11, i == 0 ? C_TEXT : C_MUTED,
             ALIGN_LEFT, false, (float)p.w - 32);

    fs_ui_rect yes = fs_ui_confirm_button_rect(true), no = fs_ui_confirm_button_rect(false);
    rrect((float)yes.x, (float)yes.y, (float)yes.w, (float)yes.h, 10, accent);
    text(ui, "Sí (A)", (float)yes.x + yes.w / 2.0f, (float)yes.y + yes.h / 2.0f, 14, on_accent,
         ALIGN_CENTER, true, 0);
    rrect_outline((float)no.x, (float)no.y, (float)no.w, (float)no.h, 10, C_DISABLED, C_CARD_LINE, 2);
    text(ui, "No (B)", (float)no.x + no.w / 2.0f, (float)no.y + no.h / 2.0f, 14, C_TEXT, ALIGN_CENTER,
         true, 0);
}

/* ---- log viewer ----------------------------------------------------------------------------- */

#define LOG_LINE_H 13.0f
#define LOG_TOP 32.0f
#define LOG_VISIBLE 14

static void draw_top_log(fs_ui *ui, const fs_ui_model *m, const char *const *lines, int n, int first)
{
    char buf[48];
    draw_header(ui, m);
    rrect(8, 32, 384, 194, 10, C_CARD);
    for (int i = 0; i < LOG_VISIBLE && first + i < n; i++)
        text(ui, lines[first + i], 18, LOG_TOP + 8 + LOG_LINE_H * i, 9, C_TEXT, ALIGN_LEFT, false, 366);
    int last = first + LOG_VISIBLE < n ? first + LOG_VISIBLE : n;
    snprintf(buf, sizeof(buf), "Líneas %d–%d de %d", n > 0 ? first + 1 : 0, last, n);
    text(ui, buf, 200, 233, 9, C_MUTED, ALIGN_CENTER, false, 0);
}

static void draw_bottom_log(fs_ui *ui, int n, int first)
{
    text(ui, "Registro", 12, 16, 13, C_TEXT, ALIGN_LEFT, true, 0);
    rrect(12, 36, 296, 120, 10, C_CARD);
    text(ui, "Cruceta o stick: desplazar", 26, 62, 11, C_TEXT, ALIGN_LEFT, false, 270);
    text(ui, "Arrastrar con el lápiz: desplazar", 26, 86, 11, C_TEXT, ALIGN_LEFT, false, 270);
    text(ui, "B: volver", 26, 110, 11, C_TEXT, ALIGN_LEFT, false, 270);
    /* scroll position track */
    rrect(296, 44, 6, 104, 3, C_CARD_LINE);
    if (n > LOG_VISIBLE) {
        float th = 104.0f * LOG_VISIBLE / (float)n;
        float ty = 44.0f + (104.0f - th) * (float)first / (float)(n - LOG_VISIBLE);
        rrect(296, ty, 6, th, 3, C_OK);
    }
    C2D_DrawRectSolid(0, 208, 0.0f, FS_UI_BOTTOM_W, 32, C_HEADER);
    text(ui, "B  Volver", 12, 224, 10, C_MUTED, ALIGN_LEFT, false, 0);
}

/* ---- frames --------------------------------------------------------------------------------- */

static void frame_begin(fs_ui *ui)
{
    C2D_TextBufClear(ui->buf);
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
}

static void scene(C3D_RenderTarget *t)
{
    C2D_TargetClear(t, C_BG);
    C2D_SceneBegin(t);
}

void fs_ui_draw(fs_ui *ui, const fs_ui_model *m)
{
    frame_begin(ui);
    scene(ui->top);
    draw_top_main(ui, m);
    scene(ui->bottom);
    draw_bottom_main(ui, m);
    C3D_FrameEnd(0);
}

fs_ui_action fs_ui_poll(const fs_ui_model *m, uint32_t keys_down, bool touched, int touch_x, int touch_y)
{
    return fs_ui_pick_action(m->action_enabled, m->progress_permille >= 0, keys_down, touched, touch_x,
                             touch_y);
}

bool fs_ui_confirm(fs_ui *ui, const fs_ui_model *m, const char *title, const char *const *lines,
                   int nlines, bool danger)
{
    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown();
        if (down & KEY_B)
            return false;
        if (down & KEY_A)
            return true;
        if (down & KEY_TOUCH) {
            touchPosition tp;
            hidTouchRead(&tp);
            if (fs_ui_rect_contains(fs_ui_confirm_button_rect(true), tp.px, tp.py))
                return true;
            if (fs_ui_rect_contains(fs_ui_confirm_button_rect(false), tp.px, tp.py))
                return false;
        }
        frame_begin(ui);
        scene(ui->top);
        draw_top_main(ui, m);
        scene(ui->bottom);
        draw_bottom_confirm(ui, title, lines, nlines, danger);
        C3D_FrameEnd(0);
    }
    return false;
}

void fs_ui_show_log(fs_ui *ui, const fs_ui_model *m, const char *const *lines, int nlines)
{
    int max_first = nlines > LOG_VISIBLE ? nlines - LOG_VISIBLE : 0;
    float pos = (float)max_first; /* newest lines first in view */
    int last_touch_y = -1;

    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown(), held = hidKeysHeld();
        if (down & KEY_B)
            return;
        if (down & (KEY_DUP | KEY_DDOWN)) {
            pos += (down & KEY_DDOWN) ? 1.0f : -1.0f;
        } else if (held & (KEY_DUP | KEY_DDOWN)) {
            pos += (held & KEY_DDOWN) ? 0.25f : -0.25f;
        }
        circlePosition cp;
        hidCircleRead(&cp);
        if (abs(cp.dy) > 25)
            pos -= (float)cp.dy / 400.0f;
        if (held & KEY_TOUCH) {
            touchPosition tp;
            hidTouchRead(&tp);
            if (last_touch_y >= 0)
                pos -= (float)(tp.py - last_touch_y) / LOG_LINE_H;
            last_touch_y = tp.py;
        } else {
            last_touch_y = -1;
        }
        if (pos < 0.0f)
            pos = 0.0f;
        if (pos > (float)max_first)
            pos = (float)max_first;
        int first = (int)floorf(pos + 0.5f);

        frame_begin(ui);
        scene(ui->top);
        draw_top_log(ui, m, lines, nlines, first);
        scene(ui->bottom);
        draw_bottom_log(ui, nlines, first);
        C3D_FrameEnd(0);
    }
}

/* ---- init / exit ---------------------------------------------------------------------------- */

fs_ui *fs_ui_init(void)
{
    fs_ui *ui = calloc(1, sizeof(*ui));
    if (ui == NULL)
        return NULL;

    gfxInitDefault();
    if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) {
        gfxExit();
        free(ui);
        return NULL;
    }
    if (!C2D_Init(C2D_DEFAULT_MAX_OBJECTS)) {
        C3D_Fini();
        gfxExit();
        free(ui);
        return NULL;
    }
    C2D_Prepare();

    ui->top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    ui->bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    ui->buf = C2D_TextBufNew(TEXT_GLYPHS);
    /* ui->font stays NULL: citro2d then uses the console's own system font (its Latin set has every
     * Spanish accent). C2D_FontLoadSystem() fails under Azahar without dumped system files. */
    if (ui->top == NULL || ui->bottom == NULL || ui->buf == NULL) {
        fs_ui_exit(ui);
        return NULL;
    }
    /* The icon is cosmetic: without it the header just has no picture. */
    ui->sheet = C2D_SpriteSheetLoadFromMem(icon_t3x, icon_t3x_size);
    if (ui->sheet != NULL && C2D_SpriteSheetCount(ui->sheet) > 0) {
        C2D_SpriteFromSheet(&ui->icon, ui->sheet, 0);
        ui->has_icon = true;
    }
    hidSetRepeatParameters(15, 3);
    return ui;
}

void fs_ui_exit(fs_ui *ui)
{
    if (ui == NULL)
        return;
    if (ui->sheet != NULL)
        C2D_SpriteSheetFree(ui->sheet);
    if (ui->buf != NULL)
        C2D_TextBufDelete(ui->buf);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    free(ui);
}
