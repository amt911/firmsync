// citro2d front end, style "A · Noche" (see include/ui/ui.h). Geometry of the bottom screen lives
// in src/core/ui_layout.c (pure, host-tested); everything here needs libctru/citro2d.
#include "ui/ui.h"

#include <3ds.h>
#include <citro2d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/anim.h"
#include "core/check_progress.h"
#include "core/logwrap.h"
#include "core/shape.h"
#include "core/textcache.h"
#include "core/ui_font.h"
#include "core/ui_layout.h"
#include "core/ui_text.h"
#include "core/stereo.h"
#include "core/ui_view.h"
#include "log.h"
#include "sound.h"
#include "ui.h"      /* build/ui.h: the atlas sprite indices (tex3ds, gfx/ui.t3s) */
#include "ui_t3x.h" /* build/ui_t3x.h: the atlas itself, embedded */

/* The pure layer's key bits must be libctru's. */
typedef char key_a_matches_[(FS_UI_KEY_A == KEY_A) ? 1 : -1];
typedef char key_b_matches_[(FS_UI_KEY_B == KEY_B) ? 1 : -1];
typedef char key_select_matches_[(FS_UI_KEY_SELECT == KEY_SELECT) ? 1 : -1];
typedef char key_start_matches_[(FS_UI_KEY_START == KEY_START) ? 1 : -1];
typedef char key_r_matches_[(FS_UI_KEY_R == KEY_R) ? 1 : -1];
typedef char key_touch_matches_[(FS_UI_KEY_TOUCH == KEY_TOUCH) ? 1 : -1];
typedef char key_dright_matches_[(FS_UI_KEY_DRIGHT == KEY_DRIGHT) ? 1 : -1];
typedef char key_dleft_matches_[(FS_UI_KEY_DLEFT == KEY_DLEFT) ? 1 : -1];
typedef char key_dup_matches_[(FS_UI_KEY_DUP == KEY_DUP) ? 1 : -1];
typedef char key_ddown_matches_[(FS_UI_KEY_DDOWN == KEY_DDOWN) ? 1 : -1];
typedef char key_l_matches_[(FS_UI_KEY_L == KEY_L) ? 1 : -1];
typedef char key_x_matches_[(FS_UI_KEY_X == KEY_X) ? 1 : -1];
typedef char key_y_matches_[(FS_UI_KEY_Y == KEY_Y) ? 1 : -1];

#define TOP_W 400
#define TOP_H 240
#define TEXT_GLYPHS 4096
#define MAX_OBJECTS (C2D_DEFAULT_MAX_OBJECTS * 3 / 2) /* shapes and glyphs of one frame; citro2d drops what is over it, and 3D draws the top twice */
#define TEXT_MAX 192 /* bytes of one drawn string (>= its glyph count) */
/* Text scale of the system font for a "mockup pixel size" (the mockup was drawn in Noto Sans px). Only the fallback path
 * uses it: the bundled fonts are baked at the exact pixel size and drawn 1:1. */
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

/* How one string is drawn. */
typedef struct {
    C2D_Font font; /* NULL = system font */
    float scale;   /* native_scale() for a bundled font; PX() of the size for the system font */
    float base;    /* pixels from the top of the line to its baseline (bundled fonts); 0 for the system font */
    bool half;     /* 800 px mode: x may fall on a half pixel */
    float lift;    /* pixels the line is moved up so the letters, not the line box, are centred on y */
} face;

/* A string ready to draw. */
typedef struct {
    C2D_Text t;
    face f;
    float w, h;
} laid;

struct fs_ui {
    C3D_RenderTarget *top;
    C3D_RenderTarget *bottom;
    C2D_TextBuf kept;    /* glyphs of the strings kept between frames (tc says which, laid[] how) */
    fs_textcache tc;
    laid laid[FS_TC_SLOTS];
    C2D_TextBuf buf;     /* glyphs of the strings drawn this frame that could not be kept */
    C2D_TextBuf measure; /* scratch for width measurements */
    bool wide;           /* the top screen is in its 800x240 mode (every console but the Old 2DS) */
    bool on_top;         /* the screen being drawn, or measured for */
    C3D_RenderTarget *eyes[2]; /* 3D: the 400 px picture of each eye (fs_eye); both NULL on a console without a 3D screen */
    bool stereo;         /* 3D is on: `eyes` are shown and not `top`, and the 800 px mode is off */
    float depth;         /* how much of the depth is shown, 0..1: follows the 3D slider */
    fs_eye eye;          /* the eye being drawn */
    float shift_x, shift_y; /* where shift(ui, ) put the view ... */
    float lift_x;           /* ... and what lift() adds for this eye */
    uint64_t frame_ms;   /* the time this frame shows: one value, or the two eyes would see two moments of a movement */
    C2D_Font fonts[2][2][FS_UI_FONT_SLOTS]; /* [wide set][bold][slot]: the bundled Noto Sans (romfs:/fonts), baked per pixel size; NULL until first used */
    bool font_failed[2][2][FS_UI_FONT_SLOTS]; /* that one could not be loaded (logged once): strings of that size use the system font */
    bool fonts_ok;                       /* romfs was mounted at start: the bundled fonts may be used */
    C2D_SpriteSheet atlas; /* gfx/ui.t3s: white anti-aliased discs, marks, ring, dot and the logo, tinted at draw time; NULL = plain shapes */
    C2D_SpriteSheet udb_sheets[FS_UDB_SHEETS_MAX]; /* Universal-DB's icon sheets, loaded while its browser is open */
    int udb_counts[FS_UDB_SHEETS_MAX];             /* sub-images of each */
    int udb_n;                                     /* sheets loaded (0 = placeholders only) */
    /* motion (include/core/anim.h): every value is a function of osGetTime(), nothing runs by itself */
    uint64_t start_ms;  /* first frame of fs_ui_draw: the start-up entrance counts from here */
    bool started;
    bool startup_over;  /* a page change inside the entrance ended it */
    int drawn_page;     /* the page the tweens below were last aimed at */
    int page_dir;       /* +1 = went right (to Apps), -1 = went left */
    fs_tween page;      /* 0 -> 1 over FS_ANIM_PAGE_MS after a page change; rests on 1 */
    fs_tween tab_x;     /* x of the green tab highlight */
    fs_tween sel_y;     /* Apps list: 38 * selected row, in px */
    fs_tween scroll_y;  /* Apps list: 38 * first row shown, in px */
    struct fs_pill_slot {  /* the status pills of card 0, card 1 and the footer: what each shows while its status changes */
        bool seen;         /* has had a pill before: the first one just appears */
        fs_ui_status status;
        u32 from_bg;       /* the pill's colour when the status last changed */
        u32 shown_bg;      /* what was drawn last */
        uint64_t since_ms; /* ... and when */
        fs_tween w;        /* pill width */
    } pills[3];
    float shown_permille;  /* progress bar fill, follows the model's value */
    uint64_t progress_ms;  /* when it was last advanced */
    fs_ui_action pressed;  /* the control last pressed (fs_ui_press) and when: drawn pressed for FS_ANIM_PRESS_MS */
    uint64_t pressed_ms;
};

/* The last frame may still be drawing with textures about to be freed: C3D_FrameBegin waits until the GPU has finished the
 * queued work; the empty frame draws nothing (docs/FINDINGS.md). */
static void gpu_idle(void)
{
    C3D_FrameBegin(0);
    C3D_FrameEnd(0);
}

/* Sprites in the atlas (gfx/ui.t3s); fewer = a wrong atlas, treated as missing. */
#define ATLAS_SPRITES 16

/* ---- drawing helpers ------------------------------------------------------------------------ */

enum { ALIGN_LEFT, ALIGN_RIGHT, ALIGN_CENTER };

/* Width of `str` in `font` (NULL = the console's system font) at `scale`. */
static float measure(fs_ui *ui, C2D_Font font, const char *str, float scale)
{
    C2D_Text t;
    float w, h;
    C2D_TextBufClear(ui->measure);
    C2D_TextFontParse(&t, font, ui->measure, str);
    C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    return w;
}

/* citro2d's scale 1.0 is a font whose glyph cell is 30 px high (its docs say "native size", but only the console's system font
 * has that height; measured: a bundled font drew 2x too big at 1.0). A bundled font with cell height H is drawn at its own
 * pixel size, one texel per pixel, with scale H / 30. */
static float native_scale(C2D_Font font)
{
    return (float)C2D_FontGetInfo(font)->tglp->cellHeight / 30.0f;
}

/* The font set of the screen being drawn. */
static bool wide_now(const fs_ui *ui)
{
    return ui->wide && ui->on_top; /* in 3D too: the same letters in the same places, every 2x2 texels averaged into one pixel */
}

/* Scale a font of the current set is drawn at: a wide one is baked at twice its size (include/core/ui_font.h). */
static float set_scale(const fs_ui *ui, C2D_Font font)
{
    return native_scale(font) * (wide_now(ui) ? 0.5f : 1.0f);
}

/* The touch screen has no 800 px mode: its text is drawn this much larger than the mockup's sizes instead, where it fits
 * (layout() steps down to the size that does). */
#define BOTTOM_PX_UP 2.0f

/* `f` = `font`, slot `slot` of the current set. */
static void set_face(const fs_ui *ui, face *f, C2D_Font font, int slot);

/* Noto Sans: the middle of lower-case and capital letters sits about 0.08 em below the middle of the line box (ascent 1.069,
 * descent 0.293, x-height 0.536, caps 0.714); a little more is lifted so a pill's text looks centred (checked in Azahar). */
#define LIFT 0.1f

typedef struct {
    fs_ui *ui;
    face f;
} width_ctx;

static float width_cb(void *ctx, const char *s)
{
    width_ctx *c = ctx;
    return measure(c->ui, c->f.font, s, c->f.scale);
}

/* A glyph the bundled font has. mkbcfnt gives a missing character the alternate glyph (the one of '?', index 31), so '?' itself
 * comes back as the alternate index too: fs_ui_glyph_present() knows. */
static bool glyph_cb(void *font, uint32_t cp)
{
    return fs_ui_glyph_present(cp, C2D_FontGlyphIndexFromCodePoint((C2D_Font)font, cp), C2D_FontGetInfo((C2D_Font)font)->alterCharIndex);
}

static C2D_Font font_at(fs_ui *ui, int bold, int slot);

static void set_face(const fs_ui *ui, face *f, C2D_Font font, int slot)
{
    f->font = font;
    f->scale = set_scale(ui, font);
    f->lift = LIFT * (float)fs_ui_font_slot_px(wide_now(ui), slot);
    f->half = wide_now(ui);
    f->base = (float)C2D_FontGetInfo(font)->tglp->baselinePos * (f->half ? 0.5f : 1.0f);
}

/* Decides how the sanitized string `b` is drawn at "mockup size" px, and returns its width in that face.
 * - Bundled fonts (one texel per pixel, or exactly two rows per pixel on the 800 px top screen; never another scale of a bitmap): the baked size for px; when `maxw` > 0 and it is too wide,
 *   the next smaller baked size that fits, else the string is cut with "…" at the size asked for.
 * - A string with a character the bundled font lacks (Japanese in a Universal-DB name) or bundled fonts that did not load:
 *   the system font as before: shrunk to at most 60 % when too wide, then cut with "…".
 * *shown is `b` or the cut copy in `e` (TEXT_MAX + 4 bytes). */
static float layout(fs_ui *ui, const char *b, float px, bool bold, float maxw, face *f, char *e, const char **shown)
{
    width_ctx wc = { ui, { NULL, 1.0f, 0.0f, 0.0f, false } }; /* filled in below */
    float w;
    *shown = b;
    int slot = fs_ui_font_slot(wide_now(ui), (int)(px + 0.5f));
    C2D_Font reg = font_at(ui, 0, slot), main_font = font_at(ui, bold, slot);
    if (reg != NULL && main_font != NULL) {
        if (fs_ui_font_has_all(b, glyph_cb, reg)) {
            int n = 1, fit;
            float widths[FS_UI_FONT_SLOTS];
            C2D_Font sizes[FS_UI_FONT_SLOTS];
            sizes[0] = main_font;
            widths[0] = measure(ui, main_font, b, set_scale(ui, main_font));
            if (maxw > 0.0f && widths[0] > maxw) {
                n = slot + 1; /* every smaller baked size, the smallest is 8 px */
                for (int i = 1; i < n; i++) {
                    sizes[i] = font_at(ui, bold, slot - i);
                    if (sizes[i] == NULL) { /* could not be loaded: stop at the sizes there are */
                        n = i;
                        break;
                    }
                    widths[i] = measure(ui, sizes[i], b, set_scale(ui, sizes[i]));
                    if (widths[i] <= maxw) { /* the largest size that fits: smaller ones are never loaded for it */
                        n = i + 1;
                        break;
                    }
                }
            }
            fit = fs_ui_font_fit(widths, n, maxw);
            if (fit >= 0) {
                set_face(ui, f, sizes[fit], slot - fit);
                return widths[fit];
            }
            set_face(ui, f, main_font, slot);
            wc.f = *f;
            fs_ui_font_ellipsize(b, e, TEXT_MAX + 4, maxw, width_cb, &wc);
            *shown = e;
            return measure(ui, f->font, e, f->scale);
        }
    }
    f->font = NULL;
    f->lift = 0.0f;
    f->base = 0.0f;
    f->half = false;
    f->scale = PX(px);
    w = measure(ui, NULL, b, f->scale);
    if (maxw > 0.0f && w > maxw) {
        float k = maxw / w;
        f->scale *= k < 0.6f ? 0.6f : k;
        w = measure(ui, NULL, b, f->scale);
        if (w > maxw) {
            wc.f = *f;
            fs_ui_font_ellipsize(b, e, TEXT_MAX + 4, maxw, width_cb, &wc);
            *shown = e;
            w = measure(ui, NULL, e, f->scale);
        }
    }
    return w;
}

/* `str` laid out as layout() says: kept from an earlier frame, or done now and kept when there is room. False when there is
 * nothing to draw. */
static bool lay_out(fs_ui *ui, const char *str, float px, bool bold, float maxw, laid *out)
{
    bool wide = wide_now(ui);
    if (!ui->on_top)
        px += BOTTOM_PX_UP;
    int slot = fs_tc_find(&ui->tc, str, px, bold, wide, maxw);
    if (slot >= 0) {
        *out = ui->laid[slot];
        return true;
    }
    char b[TEXT_MAX], e[TEXT_MAX + 4];
    const char *shown;
    fs_ui_sanitize(str, b, sizeof(b));
    if (b[0] == '\0')
        return false;
    layout(ui, b, px, bold, maxw, &out->f, e, &shown);
    slot = fs_tc_add(&ui->tc, str, px, bold, wide, maxw, (int)strlen(shown), TEXT_GLYPHS); /* bytes >= glyphs */
    /* Never drop text silently: when this frame's glyph buffer could overflow, submit what is queued
     * (drawing copies the glyphs into the GPU command queue) and start the buffer again. */
    if (slot < 0 && C2D_TextBufGetNumGlyphs(ui->buf) + TEXT_MAX > TEXT_GLYPHS) {
        C2D_Flush();
        C2D_TextBufClear(ui->buf);
    }
    C2D_TextFontParse(&out->t, out->f.font, slot >= 0 ? ui->kept : ui->buf, shown);
    C2D_TextOptimize(&out->t);
    C2D_TextGetDimensions(&out->t, out->f.scale, out->f.scale, &out->w, &out->h);
    if (slot >= 0)
        ui->laid[slot] = *out;
    return true;
}

/* Draws `str` with its vertical centre at y, on whole pixels (half ones across in the 800 px mode). Control characters are drawn as spaces. `maxw` > 0: the text
 * never exceeds it (see layout()), except a lone "…" when maxw is narrower than that. Returns the drawn width. `bold` picks the Bold font; with the system font, the fallback,
 * it is faked by a second pass half a pixel right. */
static float text(fs_ui *ui, const char *str, float x, float y, float px, u32 color, int align,
                  bool bold, float maxw)
{
    laid l;
    if (!lay_out(ui, str, px, bold, maxw, &l))
        return 0.0f;
    float left = align == ALIGN_RIGHT ? x - l.w : align == ALIGN_CENTER ? x - l.w / 2.0f : x;
    left = l.f.half ? floorf(left * 2.0f + 0.5f) / 2.0f : floorf(left + 0.5f);
    float top = fs_ui_font_top(y, l.h, l.f.lift, l.f.base);
    C2D_DrawText(&l.t, C2D_WithColor, left, top, 0.0f, l.f.scale, l.f.scale, color);
    if (bold && l.f.font == NULL)
        C2D_DrawText(&l.t, C2D_WithColor, left + 0.6f, top, 0.0f, l.f.scale, l.f.scale, color);
    return l.w;
}

/* Width `str` takes when drawn by text() without a limit (same font, same size). The system font's faked bold is 0.6 px wider. */
static float text_width(fs_ui *ui, const char *str, float px, bool bold)
{
    laid l;
    if (!lay_out(ui, str, px, bold, 0.0f, &l))
        return 0.0f;
    return bold && l.f.font == NULL ? l.w + 0.6f : l.w;
}

/* One baked disc per radius (half pixels), ascending; src/ui_sprites.inc is made by tools/gen-ui-sprites.py. */
static const struct {
    int radius2;
    size_t idx;
} DISCS[FS_SHAPE_NRADII] = {
#include "ui_sprites.inc"
};

/* An atlas sprite, white (the logo: full colour) tinted to `color` (C2D_PlainImageTint blend 1 = the tint's colour with the
 * texture's alpha), top-left corner on a whole pixel, scale 1: texels land 1:1 on pixels. */
static void sprite(fs_ui *ui, size_t idx, float x, float y, u32 color)
{
    if (ui == NULL || ui->atlas == NULL)
        return;
    C2D_ImageTint tint;
    C2D_PlainImageTint(&tint, color, 1.0f);
    C2D_DrawImageAt(C2D_SpriteSheetGetImage(ui->atlas, idx), fs_shape_snap(x), fs_shape_snap(y), 0.0f, &tint, 1.0f, 1.0f);
}

/* Today's geometric drawing, used when the atlas is missing. */
static void rrect_plain(float x, float y, float w, float h, float r, u32 c)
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

/* Rounded rectangle, filled, on whole pixels: three opaque rects and the full anti-aliased disc at each corner (its inner
 * part lies under the rects: same opaque colour, so nothing blends twice). Radius 0 (none fits) = one rect. */
static void rrect(fs_ui *ui, float x, float y, float w, float h, float r, u32 c)
{
    if (ui->atlas == NULL) {
        rrect_plain(x, y, w, h, r, c);
        return;
    }
    float x1 = fs_shape_snap(x + w), y1 = fs_shape_snap(y + h);
    x = fs_shape_snap(x);
    y = fs_shape_snap(y);
    w = x1 - x;
    h = y1 - y;
    if (w <= 0.0f || h <= 0.0f)
        return;
    int r2 = fs_shape_radius2(r, w, h);
    if (r2 == 0) {
        C2D_DrawRectSolid(x, y, 0.0f, w, h, c);
        return;
    }
    size_t idx = DISCS[0].idx;
    for (int i = 0; i < FS_SHAPE_NRADII; i++)
        if (DISCS[i].radius2 == r2)
            idx = DISCS[i].idx;
    float d = (float)(r2 / 2); /* the disc is r2 px wide; the rects start at its centre line (rounded down) */
    float dd = (float)r2;
    C2D_DrawRectSolid(x + d, y, 0.0f, w - 2 * d, h, c);
    if (h - 2 * d > 0.0f) {
        C2D_DrawRectSolid(x, y + d, 0.0f, d, h - 2 * d, c);
        C2D_DrawRectSolid(x + w - d, y + d, 0.0f, d, h - 2 * d, c);
    }
    sprite(ui, idx, x, y, c);
    sprite(ui, idx, x + w - dd, y, c);
    sprite(ui, idx, x, y + h - dd, c);
    sprite(ui, idx, x + w - dd, y + h - dd, c);
}

/* Rounded rectangle with a border of `bw` px. */
static void rrect_outline(fs_ui *ui, float x, float y, float w, float h, float r, u32 fill, u32 line, float bw)
{
    rrect(ui, x, y, w, h, r, line);
    rrect(ui, x + bw, y + bw, w - 2 * bw, h - 2 * bw, r - bw > 1 ? r - bw : 1, fill);
}

/* The 2 px selection frame, no fill: the four 8 px quarters of the baked ring (r 8, 2 px wide) in the corners and four edge
 * rects. The rect must be at least 16 px each way. Without the atlas: square corners. */
static void ring(fs_ui *ui, float x, float y, float w, float h, u32 color)
{
    float x1 = fs_shape_snap(x + w), y1 = fs_shape_snap(y + h);
    x = fs_shape_snap(x);
    y = fs_shape_snap(y);
    w = x1 - x;
    h = y1 - y;
    if (ui == NULL || ui->atlas == NULL || w < 16.0f || h < 16.0f) {
        C2D_DrawRectSolid(x, y, 0.0f, w, 2, color);
        C2D_DrawRectSolid(x, y + h - 2, 0.0f, w, 2, color);
        C2D_DrawRectSolid(x, y + 2, 0.0f, 2, h - 4, color);
        C2D_DrawRectSolid(x + w - 2, y + 2, 0.0f, 2, h - 4, color);
        return;
    }
    C2D_DrawRectSolid(x + 8, y, 0.0f, w - 16, 2, color);
    C2D_DrawRectSolid(x + 8, y + h - 2, 0.0f, w - 16, 2, color);
    C2D_DrawRectSolid(x, y + 8, 0.0f, 2, h - 16, color);
    C2D_DrawRectSolid(x + w - 2, y + 8, 0.0f, 2, h - 16, color);
    C2D_ImageTint tint;
    C2D_PlainImageTint(&tint, color, 1.0f);
    C2D_Image full = C2D_SpriteSheetGetImage(ui->atlas, ui_ring_r8_w2_idx);
    for (int q = 0; q < 4; q++) { /* quarter q: bit 0 = right, bit 1 = bottom (v runs from `top` down to `bottom`) */
        Tex3DS_SubTexture sub = *full.subtex;
        float um = (sub.left + sub.right) / 2.0f, vm = (sub.top + sub.bottom) / 2.0f;
        sub.width = 8;
        sub.height = 8;
        if (q & 1)
            sub.left = um;
        else
            sub.right = um;
        if (q & 2)
            sub.top = vm;
        else
            sub.bottom = vm;
        C2D_Image part = {full.tex, &sub};
        C2D_DrawImageAt(part, x + ((q & 1) ? w - 8 : 0), y + ((q & 2) ? h - 8 : 0), 0.0f, &tint, 1.0f, 1.0f);
    }
}

static void mark(fs_ui *ui, float cx, float cy, bool ok)
{
    u32 col = ok ? C_OK : C_WARN;
    if (ui->atlas != NULL) {
        sprite(ui, ui_disc_r6_idx, cx - 6, cy - 6, col);
        sprite(ui, ok ? ui_mark_ok_idx : ui_mark_warn_idx, cx - 6, cy - 6, C_CARD);
        return;
    }
    C2D_DrawCircleSolid(cx, cy, 0.0f, 6.0f, col);
    if (ok) {
        C2D_DrawLine(cx - 3, cy, C_CARD, cx - 1, cy + 3, C_CARD, 1.8f, 0.0f);
        C2D_DrawLine(cx - 1, cy + 3, C_CARD, cx + 4, cy - 3, C_CARD, 1.8f, 0.0f);
    } else {
        C2D_DrawRectSolid(cx - 0.8f, cy - 3.5f, 0.0f, 1.6f, 4.5f, C_CARD);
        C2D_DrawRectSolid(cx - 0.8f, cy + 2.0f, 0.0f, 1.6f, 1.6f, C_CARD);
    }
}

/* The round key badge of an action button (26 px) and a spinner dot (4 px), centred on cx, cy. */
static void badge(fs_ui *ui, float cx, float cy, u32 col)
{
    if (ui->atlas != NULL)
        sprite(ui, ui_disc_r13_idx, cx - 13, cy - 13, col);
    else
        C2D_DrawCircleSolid(cx, cy, 0.0f, 13, col);
}

static void dot(fs_ui *ui, float cx, float cy, u32 col)
{
    if (ui->atlas != NULL)
        sprite(ui, ui_dot_idx, cx - 2, cy - 2, col);
    else
        C2D_DrawCircleSolid(cx, cy, 0.0f, 1.8f, col);
}

/* The note of the sound chip, 12x12 at (x, y). Without the atlas a dot stands for it. */
static void note(fs_ui *ui, float x, float y, u32 col)
{
    if (ui->atlas != NULL)
        sprite(ui, ui_note_idx, x, y, col);
    else
        dot(ui, x + 6, y + 6, col);
}

/* ---- top screen ----------------------------------------------------------------------------- */

/* ---- Universal-DB icons --------------------------------------------------------------------- */

#define UDB_ICON_SRC 48.0f  /* side of a store icon: drawn at size / 48 */
#define UDB_LOAD_SLACK (2u * 1024u * 1024u)

void fs_ui_icons_free(fs_ui *ui)
{
    if (ui == NULL || ui->udb_n == 0)
        return;
    gpu_idle();
    for (int i = 0; i < ui->udb_n; i++) {
        C2D_SpriteSheetFree(ui->udb_sheets[i]);
        ui->udb_sheets[i] = NULL;
        ui->udb_counts[i] = 0;
    }
    ui->udb_n = 0;
}

bool fs_ui_icons_load(fs_ui *ui, fs_lang lang, const fs_udb_sheet *s, int n)
{
    size_t need = UDB_LOAD_SLACK;
    if (ui == NULL || s == NULL || n <= 0 || n > FS_UDB_SHEETS_MAX)
        return false;
    fs_ui_icons_free(ui);
    for (int i = 0; i < n; i++)
        need += s[i].info.tex_bytes;
    u32 avail = linearSpaceFree();
    if (avail < need) {
        fs_log(FS_TR(lang, "Universal-DB icons: not enough linear memory (%lu bytes free, %lu needed): placeholders only",
                     "Iconos de Universal-DB: no hay memoria lineal suficiente (%lu bytes libres, %lu necesarios): solo marcadores"),
               (unsigned long)avail, (unsigned long)need);
        return false;
    }
    for (int i = 0; i < n; i++) {
        C2D_SpriteSheet sh = C2D_SpriteSheetLoadFromMem(s[i].data, s[i].len);
        int count = sh != NULL ? (int)C2D_SpriteSheetCount(sh) : -1;
        if (sh == NULL || count != s[i].info.nsub) {
            if (sh == NULL)
                fs_log(FS_TR(lang, "Universal-DB icons: sheet %d could not be loaded: placeholders only",
                             "Iconos de Universal-DB: la hoja %d no se pudo cargar: solo marcadores"), i);
            else
                fs_log(FS_TR(lang, "Universal-DB icons: sheet %d has %d sub-images, %d were checked: placeholders only",
                             "Iconos de Universal-DB: la hoja %d tiene %d subimágenes y se comprobaron %d: solo marcadores"),
                       i, count, s[i].info.nsub);
            if (sh != NULL)
                C2D_SpriteSheetFree(sh);
            fs_ui_icons_free(ui);
            return false;
        }
        /* Drawn at 24 px from 48: linear filtering averages the texels instead of dropping every other one. */
        C3D_TexSetFilter(C2D_SpriteSheetGetImage(sh, 0).tex, GPU_LINEAR, GPU_LINEAR);
        ui->udb_sheets[i] = sh;
        ui->udb_counts[i] = count;
        ui->udb_n = i + 1;
    }
    return true;
}

/* A store icon centred in a size x size box (scale size / 48; a smaller sub-image keeps its aspect), or the placeholder: a
 * rounded tile in the entry's colour with the first character of its title, bold. Index < 1 never has a sheet icon (sub-image
 * 0 of sheet 0 is the 400x214 background), nor has one past the last sheet's table. */
static void draw_icon(fs_ui *ui, const fs_ui_icon *ic, float x, float y, float size)
{
    int sheet, sub;
    if (ic->index >= 1 && ui->udb_n > 0 && fs_udb_icon_locate(ic->index, ui->udb_counts, ui->udb_n, &sheet, &sub)) {
        C2D_Sprite spr;
        C2D_SpriteFromSheet(&spr, ui->udb_sheets[sheet], (size_t)sub);
        float k = size / UDB_ICON_SRC, w = spr.params.pos.w * k, h = spr.params.pos.h * k;
        C2D_SpriteSetCenter(&spr, 0.0f, 0.0f);
        C2D_SpriteSetScale(&spr, k, k);
        C2D_SpriteSetPos(&spr, floorf(x + (size - w) / 2.0f + 0.5f), floorf(y + (size - h) / 2.0f + 0.5f));
        C2D_DrawSprite(&spr);
        return;
    }
    u32 r = (ic->rgb >> 16) & 0xFF, g = (ic->rgb >> 8) & 0xFF, b = ic->rgb & 0xFF;
    rrect(ui, x, y, size, size, size / 6.0f, COL(r, g, b));
    /* the initial in dark or white, whichever reads on the tile */
    bool light = (r * 299 + g * 587 + b * 114) / 1000 > 140;
    text(ui, ic->initial, x + size / 2.0f, y + size / 2.0f, size >= 48.0f ? 26 : 13, light ? C_ON_BTN : C_TEXT, ALIGN_CENTER, true,
         size - 4.0f);
}

/* ---- motion helpers ------------------------------------------------------------------------- */

/* Colour `c` with alpha `a` (0..1). */
static u32 with_alpha(u32 c, float a)
{
    if (a < 0.0f)
        a = 0.0f;
    if (a > 1.0f)
        a = 1.0f;
    return (c & 0x00FFFFFFu) | ((u32)(a * 255.0f + 0.5f) << 24);
}

/* A fade is a rectangle of the background colour over the area, never alpha on each shape. */
static void fade(float x, float y, float w, float h, u32 bg, float alpha)
{
    if (alpha > 0.0f)
        C2D_DrawRectSolid(x, y, 0.0f, w, h, with_alpha(bg, alpha));
}

/* Everything drawn after this moves by (dx, dy) whole pixels; (0, 0) puts the view back. */
static void view(fs_ui *ui, float dx, float dy, float lift_x)
{
    ui->shift_x = dx;
    ui->shift_y = dy;
    ui->lift_x = lift_x;
    C2D_Flush();
    C2D_ViewReset();
    C2D_ViewTranslate(dx + lift_x, dy);
}

static void shift(fs_ui *ui, float dx, float dy)
{
    view(ui, dx, dy, ui->lift_x);
}

/* What is drawn after this stands `level` out of the screen (core/stereo.h) until lift(ui, 0). Nothing without 3D, or on the touch screen. */
static void lift(fs_ui *ui, float level)
{
    float x = ui->stereo && ui->on_top ? fs_stereo_dx(level, ui->depth, ui->eye) : 0.0f;
    if (x != ui->lift_x)
        view(ui, ui->shift_x, ui->shift_y, x);
}

/* A control pressed less than FS_ANIM_PRESS_MS ago: fill 25 % toward the header colour, content 1 px lower. */
static bool is_pressed(const fs_ui *ui, fs_ui_action act)
{
    uint64_t now = ui->frame_ms;
    return ui->pressed == act && now >= ui->pressed_ms && now - ui->pressed_ms < FS_ANIM_PRESS_MS;
}

static u32 press_fill(const fs_ui *ui, fs_ui_action act, u32 fill)
{
    return is_pressed(ui, act) ? fs_anim_mix(fill, C_HEADER, 0.25f) : fill;
}

static float press_dy(const fs_ui *ui, fs_ui_action act)
{
    return is_pressed(ui, act) ? 1.0f : 0.0f;
}

bool fs_ui_press(fs_ui *ui, fs_ui_action act)
{
    bool control = (act >= 0 && act < FS_UI_ACT_COUNT) || act == FS_UI_ACT_PAGE_FIRMWARE || act == FS_UI_ACT_PAGE_APPS ||
                   act == FS_UI_ACT_TOGGLE_LANG || act == FS_UI_ACT_TOGGLE_BROWSER || act == FS_UI_ACT_TOGGLE_SOUND || act == FS_UI_ACT_SELF_UPDATE;
    if (!control)
        return false;
    ui->pressed = act;
    ui->pressed_ms = (uint64_t)osGetTime();
    return true;
}

/* Dialog and picker entrance: eased 0 -> 1 over FS_ANIM_DIALOG_MS from open_ms (1 if the clock went back). Content drawn
 * between entrance_begin and entrance_end sits FS_ANIM_DIALOG_RISE_PX * (1 - e) px lower, under a C_BG cover of alpha
 * 1 - e. Hit rectangles never move: only the drawing does. */
static float entrance_p(uint64_t open_ms)
{
    uint64_t now = (uint64_t)osGetTime();
    if (now < open_ms)
        return 1.0f;
    return fs_anim_ease_out((float)(now - open_ms) / (float)FS_ANIM_DIALOG_MS);
}

static void entrance_begin(fs_ui *ui, float e)
{
    if (e < 1.0f)
        shift(ui, 0, fs_shape_snap((float)FS_ANIM_DIALOG_RISE_PX * (1.0f - e)));
}

static void entrance_end(fs_ui *ui, float e, float x, float y, float w, float h)
{
    if (e < 1.0f) {
        shift(ui, 0, 0);
        fade(x, y, w, h, C_BG, 1.0f - e);
    }
}

#define STARTUP_TOTAL_MS (2 * FS_ANIM_STARTUP_STAGGER_MS + FS_ANIM_STARTUP_ITEM_MS)

/* Start-up progress 0..1 of item 0 (logo), 1 (first card / rows), 2 (second card); 1 when it is over or has not begun. */
static float startup_p(const fs_ui *ui, int item)
{
    if (!ui->started || ui->startup_over)
        return 1.0f;
    return fs_anim_startup(ui->frame_ms - ui->start_ms, item);
}

#define LIST_ROW_PITCH 38 /* a row is 34 px high, 4 px between rows */

/* Once per frame, before anything is drawn: aim the tweens at the model. */
static void motion_update(fs_ui *ui, const fs_ui_model *m)
{
    uint64_t now = (uint64_t)osGetTime();
    float tx = (float)fs_ui_tab_rect(m->page == 1 ? 1 : 0).x;
    if (!ui->started) {
        ui->started = true;
        ui->start_ms = now;
        ui->drawn_page = m->page;
        fs_tween_jump(&ui->page, 1.0f);
        fs_tween_jump(&ui->tab_x, tx);
    }
    if (m->page != ui->drawn_page) {
        ui->page_dir = m->page > ui->drawn_page ? 1 : -1;
        ui->drawn_page = m->page;
        fs_tween_jump(&ui->page, 0.0f);
        fs_tween_to(&ui->page, 1.0f, now, FS_ANIM_PAGE_MS);
        if (now - ui->start_ms < STARTUP_TOTAL_MS)
            ui->startup_over = true;
    }
    fs_tween_to(&ui->tab_x, tx, now, FS_ANIM_PAGE_MS);
    float sy = (float)(LIST_ROW_PITCH * m->app_selected), cy = (float)(LIST_ROW_PITCH * m->app_scroll);
    if (m->page != 1) { /* not on screen: no glide when it comes back */
        fs_tween_jump(&ui->sel_y, sy);
        fs_tween_jump(&ui->scroll_y, cy);
    } else { /* a new selection re-targets from where the frame is, input never waits */
        fs_tween_to(&ui->sel_y, sy, now, FS_ANIM_SELECT_MS);
        fs_tween_to(&ui->scroll_y, cy, now, FS_ANIM_SELECT_MS);
    }
}

static void draw_header(fs_ui *ui, const fs_ui_model *m)
{
    char buf[40];
    C2D_DrawRectSolid(0, 0, 0.0f, TOP_W, 28, C_HEADER);
    if (ui->atlas != NULL) { /* the sharp 22 px logo; its "FS" is text, drawn at run time */
        C2D_DrawImageAt(C2D_SpriteSheetGetImage(ui->atlas, ui_logo_idx), 8, 3, 0.0f, NULL, 1.0f, 1.0f); /* full colour, untinted */
        text(ui, "FS", 19, 14, 8, C_TEXT, ALIGN_CENTER, true, 0);
        fade(8, 3, 22, 22, C_HEADER, 1.0f - startup_p(ui, 0));
    }
    float w = text(ui, "FirmSync", 36, 14, 15, C_TEXT, ALIGN_LEFT, true, 0);
    text(ui, m->version, 36 + w + 8, 15, 10, C_MUTED, ALIGN_LEFT, false, 0);

    float right = 392;
    if (m->battery_percent >= 0 && m->battery_percent <= 100) {
        if (m->charging)
            snprintf(buf, sizeof(buf), fs_ui_text(m->lang, FS_STR_CHARGING), m->battery_percent);
        else
            snprintf(buf, sizeof(buf), "%d %%", m->battery_percent);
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

/* What a pill shows now. A changed status cross-fades the colour and tweens the width over FS_ANIM_PILL_MS; the text is drawn in
 * the colour fading from the pill's own, in at most the current inner width, so it never leaves the pill. CHECKING breathes. */
typedef struct {
    float w;     /* pill width */
    u32 bg, fg;  /* fill, text */
    float inner; /* text's max width */
} pill_look;

static pill_look pill_update(struct fs_pill_slot *s, fs_ui_status status, float tw, uint64_t now)
{
    u32 bg, fg;
    status_colors(status, &bg, &fg);
    if (status == FS_UI_CHECKING)
        bg = fs_anim_mix(bg, COL(0, 0, 0), 0.15f * (1.0f - fs_anim_pulse(now)));
    if (!s->seen) { /* the first pill just appears */
        s->seen = true;
        s->status = status;
        s->shown_bg = s->from_bg = bg;
        s->since_ms = now - FS_ANIM_PILL_MS;
        fs_tween_jump(&s->w, tw + 14);
    } else if (s->status != status) { /* fade from what is on screen */
        s->status = status;
        s->from_bg = s->shown_bg;
        s->since_ms = now;
    }
    fs_tween_to(&s->w, tw + 14, now, FS_ANIM_PILL_MS);
    float t = now - s->since_ms >= FS_ANIM_PILL_MS ? 1.0f : fs_anim_ease_out((float)(now - s->since_ms) / (float)FS_ANIM_PILL_MS);
    pill_look p;
    p.bg = t >= 1.0f ? bg : fs_anim_mix(s->from_bg, bg, t);
    p.fg = t >= 1.0f ? fg : fs_anim_mix(p.bg, fg, t);
    s->shown_bg = p.bg;
    bool rest = fs_tween_done(&s->w, now);
    p.w = rest ? tw + 14 : fs_tween_value(&s->w, now);
    p.inner = rest ? tw : p.w - 14;
    return p;
}

static void draw_card(fs_ui *ui, const fs_ui_card *c, float y, int slot)
{
    float pillw = 0;
    rrect_outline(ui, 8, y, 384, 88, 10, C_CARD, C_CARD_LINE, 1);

    if (c->status_text[0] != '\0') {
        float tw = text_width(ui, c->status_text, 9, true);
        if (tw > 200)
            tw = 200;
        pill_look p = pill_update(&ui->pills[slot], c->status, tw, ui->frame_ms);
        pillw = p.w;
        lift(ui, FS_STEREO_PILL);
        rrect(ui, 382 - pillw, y + 8, pillw, 16, 8, p.bg);
        text(ui, c->status_text, 382 - 7, y + 16, 9, p.fg, ALIGN_RIGHT, true, p.inner);
        lift(ui, FS_STEREO_CARD);
    } else {
        ui->pills[slot].seen = false;
    }
    /* the title never runs under the pill */
    text(ui, c->title, 20, y + 16, 14, C_TEXT, ALIGN_LEFT, true, 360 - (pillw > 0 ? pillw + 8 : 0));

    for (int i = 0; i < 3; i++) {
        float x = 20 + 110 * i;
        text(ui, c->fields[i].label, x, y + 40, 9, C_MUTED, ALIGN_LEFT, false, 104);
        text(ui, c->fields[i].value, x, y + 55, 13, C_TEXT, ALIGN_LEFT, true, 104);
    }
    if (c->note[0] != '\0') {
        mark(ui, 26, y + 75, c->note_ok);
        text(ui, c->note, 38, y + 75, 9, C_MUTED, ALIGN_LEFT, false, 345);
    }
}

/* The footer line; with a FirmSync release to tell about, a pill on its left and the footer text on its right. */
static void draw_footer(fs_ui *ui, const fs_ui_model *m)
{
    if (m->self_pill[0] == '\0') {
        ui->pills[2].seen = false;
        text(ui, m->footer, 200, 231, 9, C_MUTED, ALIGN_CENTER, false, 384);
        return;
    }
    float tw = text_width(ui, m->self_pill, 9, true);
    if (tw > 230)
        tw = 230;
    pill_look p = pill_update(&ui->pills[2], m->self_status, tw, ui->frame_ms);
    rrect(ui, 8, 223, p.w, 16, 8, p.bg);
    text(ui, m->self_pill, 15, 231, 9, p.fg, ALIGN_LEFT, true, p.inner);
    text(ui, m->footer, 392, 231, 9, C_MUTED, ALIGN_RIGHT, false, 384 - p.w - 8);
}

static void draw_top_main(fs_ui *ui, const fs_ui_model *m, float dx)
{
    for (int i = 0; i < 2; i++) { /* start-up: card i + 1 rises 12 px while it fades in */
        float p = startup_p(ui, i + 1);
        float y = i == 0 ? 36 : 132;
        shift(ui, dx, fs_shape_snap((float)FS_ANIM_STARTUP_RISE_PX * (1.0f - p)));
        lift(ui, FS_STEREO_CARD);
        draw_card(ui, &m->cards[i], y, i);
        lift(ui, 0);
        fade(0, y, TOP_W, 88, C_BG, 1.0f - p); /* the whole width: in 3D a card is a little to the side */
    }
    shift(ui, dx, 0);
    draw_footer(ui, m);
}

/* `out` (0..1): how far the row stands out in 3D; its card is larger and lighter then, its contents stay. */
static void draw_app_row(fs_ui *ui, const fs_ui_app_row *r, float y, float out)
{
    u32 pbg, pfg;
    const float gx = fs_shape_snap(FS_STEREO_GROW_X * out), gy = fs_shape_snap(FS_STEREO_GROW_Y * out);
    const u32 fill = r->dimmed ? C_DISABLED : C_CARD;
    rrect_outline(ui, 8 - gx, y - gy, 384 + 2 * gx, 34 + 2 * gy, 8, out > 0.0f ? fs_anim_mix(fill, C_CARD_LINE, 0.5f * out) : fill, C_CARD_LINE, 1);
    status_colors(r->status, &pbg, &pfg);
    float tw = 0;
    if (r->status_text[0] != '\0') { /* a row without a pill (Universal-DB results) has none */
        tw = text_width(ui, r->status_text, 9, true);
        if (tw > 150)
            tw = 150;
        rrect(ui, 382 - (tw + 14), y + 5, tw + 14, 16, 8, r->dimmed ? C_CARD_LINE : pbg);
        text(ui, r->status_text, 382 - 7, y + 13, 9, r->dimmed ? C_MUTED : pfg, ALIGN_RIGHT, true, tw);
    }
    float tx = 20;
    if (r->icon.shown) { /* Universal-DB results: the 24 px icon, the text 30 px to the right */
        draw_icon(ui, &r->icon, 14, y + 5, 24);
        tx += 30;
    }
    text(ui, r->name, tx, y + 11, 12, r->dimmed ? C_MUTED : C_TEXT, ALIGN_LEFT, true, 340 - (tw > 0 ? tw + 14 : 0) - (tx - 20));
    text(ui, r->versions, tx, y + 25, 9, C_MUTED, ALIGN_LEFT, false, 260 - (tx - 20));
    text(ui, r->source, 380, y + 27, 8, C_MUTED, ALIGN_RIGHT, false, 100); /* where its releases come from */
}

/* Clips what is drawn to the rows' area, or no longer. */
static void list_scissor(fs_ui *ui, bool on, int top, int bottom)
{
    C2D_Flush();
    if (on)
        C3D_SetScissor(GPU_SCISSOR_NORMAL, (u32)(240 - bottom), 0, (u32)(240 - top), ui->wide && !ui->stereo ? 800 : 400);
    else
        C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
}

/* Rows of an Apps-style list, `scroll_px` px scrolled, the 2 px frame at `sel_px` (both are tween values, 38 px per row). The rows are
 * clipped to the list area (y 36 to 222) with the scissor: the top screen is rotated, so the framebuffer is 240 wide (x = 239 - y of the
 * screen) and 400 high, 800 in the wide mode (y = x of the screen), and the rectangle given is left 240 - 222, right 240 - 36 (docs/FINDINGS.md). */
static void draw_app_list(fs_ui *ui, const fs_ui_app_row *rows, int n, float sel_px, float scroll_px)
{
    const int top = 36, bottom = top + LIST_ROW_PITCH * FS_UI_APPS_VISIBLE - 4;
    int first = (int)floorf(scroll_px / (float)LIST_ROW_PITCH);
    if (first < 0)
        first = 0;
    const float depth = ui->stereo ? ui->depth : 0.0f;
    lift(ui, FS_STEREO_ROW);
    list_scissor(ui, true, top, bottom);
    for (int i = first; i <= first + FS_UI_APPS_VISIBLE && i < n; i++)
        if (fs_stereo_row_lift(sel_px, (float)(LIST_ROW_PITCH * i), (float)LIST_ROW_PITCH) == 0.0f)
            draw_app_row(ui, &rows[i], fs_shape_snap((float)(top + LIST_ROW_PITCH * i) - scroll_px), 0.0f);
    list_scissor(ui, false, top, bottom);
    lift(ui, 0);
    if (n > FS_UI_APPS_VISIBLE) { /* scroll position */
        const float bx = 394 + fs_shape_snap(2.0f * depth); /* in 3D, clear of every row in both eyes */
        float th = 188.0f * FS_UI_APPS_VISIBLE / (float)n;
        float ty = 36.0f + (188.0f - th) * scroll_px / (float)(LIST_ROW_PITCH * (n - FS_UI_APPS_VISIBLE));
        rrect(ui, bx, 36, 3, 188, 1.5f, C_CARD_LINE);
        rrect(ui, bx, ty, 3, th, 1.5f, C_OK); /* rrect snaps the edges: the thumb moves in whole pixels, its height may change by 1 px while it moves */
    }
    if (n <= 0)
        return; /* an empty list has no row to frame */
    /* The selected row (two of them while the frame moves) last: in 3D it is in front of everything else. */
    const int over = depth > 0.0f ? (int)FS_STEREO_GROW_Y : 0;
    list_scissor(ui, true, top - over, bottom + over);
    float most = 0.0f; /* the frame goes with the row that is further out */
    for (int i = first; i <= first + FS_UI_APPS_VISIBLE && i < n; i++) {
        float out = fs_stereo_row_lift(sel_px, (float)(LIST_ROW_PITCH * i), (float)LIST_ROW_PITCH);
        if (out > 0.0f) {
            most = out > most ? out : most;
            const float y = fs_shape_snap((float)(top + LIST_ROW_PITCH * i) - scroll_px);
            lift(ui, FS_STEREO_ROW + (FS_STEREO_SELECTED - FS_STEREO_ROW) * out);
            draw_app_row(ui, &rows[i], y, out * depth);
        }
    }
    lift(ui, FS_STEREO_ROW + (FS_STEREO_SELECTED - FS_STEREO_ROW) * most);
    const float gx = fs_shape_snap(FS_STEREO_GROW_X * most * depth), gy = fs_shape_snap(FS_STEREO_GROW_Y * most * depth);
    ring(ui, 8 - gx, (float)top + sel_px - scroll_px - gy, 384 + 2 * gx, 34 + 2 * gy, C_OK);
    lift(ui, 0);
    list_scissor(ui, false, top, bottom);
}

static void draw_top_apps(fs_ui *ui, const fs_ui_model *m, float dx)
{
    shift(ui, dx, 0);
    draw_footer(ui, m); /* before the rows: in 3D the selected one is in front, and may reach over the footer's first line */
    float p = startup_p(ui, 1); /* the rows area is start-up item 1 */
    shift(ui, dx, fs_shape_snap((float)FS_ANIM_STARTUP_RISE_PX * (1.0f - p)));
    if (m->napps == 0) {
        lift(ui, FS_STEREO_CARD);
        rrect_outline(ui, 8, 36, 384, 110, 10, C_CARD, C_CARD_LINE, 1);
        text(ui, m->apps_notice[0], 200, 76, 14, C_TEXT, ALIGN_CENTER, true, 360);
        text(ui, m->apps_notice[1], 200, 106, 10, C_MUTED, ALIGN_CENTER, false, 360);
        lift(ui, 0);
    } else {
        draw_app_list(ui, m->apps, m->napps, fs_tween_value(&ui->sel_y, ui->frame_ms),
                      fs_tween_value(&ui->scroll_y, ui->frame_ms));
    }
    fade(0, 34, TOP_W, 189, C_BG, 1.0f - p);
    shift(ui, dx, 0);
}

static void draw_top(fs_ui *ui, const fs_ui_model *m)
{
    draw_header(ui, m); /* the header never moves */
    float e = fs_anim_ease_out(fs_tween_value(&ui->page, ui->frame_ms)); /* page switch: 1 at rest */
    float dx = fs_shape_snap((float)(ui->page_dir * FS_ANIM_PAGE_SLIDE_PX) * (1.0f - e));
    if (m->page == 1)
        draw_top_apps(ui, m, dx);
    else
        draw_top_main(ui, m, dx);
    shift(ui, 0, 0);
    fade(0, 28, TOP_W, 212, C_BG, 1.0f - e); /* below the header */
#if defined(FIRMSYNC_AUTORUN) || defined(FIRMSYNC_FAKE_AM_REFUSAL) || defined(FIRMSYNC_TEST_QUERY) || defined(FIRMSYNC_FAKE_SELF_RELEASE) || defined(FIRMSYNC_FAKE_LUMA_RELEASE) || defined(FIRMSYNC_FAKE_CTRNAND_ENV)
    /* A build made for emulator tests (no confirmation, or a faked AM refusal) must never pass for a real one. */
    rrect(ui, 190, 5, 112, 18, 9, C_ERR);
    text(ui, "TEST BUILD", 246, 14, 11, C_HEADER, ALIGN_CENTER, true, 100);
#endif
}

/* ---- bottom screen -------------------------------------------------------------------------- */

static const struct {
    fs_ui_str line1;
    fs_ui_str line2;
    const char *key;
    u32 color;
} ACTIONS[FS_UI_ACT_COUNT] = {
    {FS_STR_BTN_CHECK_1, FS_STR_BTN_CHECK_2, "A", C_OK},
    {FS_STR_BTN_DL_LUMA_1, FS_STR_BTN_DL_LUMA_2, "X", C_BTN_X},
    {FS_STR_BTN_SYNC_1, FS_STR_BTN_SYNC_2, "Y", C_WARN},
    {FS_STR_BTN_DL_GM9_1, FS_STR_BTN_DL_GM9_2, "L", C_BTN_L},
};

/* Bottom bar: SELECT / language chip (also R) / sound chip / START. `left` replaces the SELECT text; right == NULL
 * hides the chips. */
static void draw_bottom_bar(fs_ui *ui, int lang, bool sound_on, const char *left, float left_px, const char *right)
{
    C2D_DrawRectSolid(0, 208, 0.0f, FS_UI_BOTTOM_W, 32, C_HEADER);
    text(ui, left, 12, 224, left_px, C_MUTED, ALIGN_LEFT, false, 100);
    if (right == NULL)
        return;
    text(ui, right, 308, 224, 10, C_MUTED, ALIGN_RIGHT, false, 72);
    fs_ui_rect c = fs_ui_lang_chip_rect();
    float dy = press_dy(ui, FS_UI_ACT_TOGGLE_LANG);
    rrect_outline(ui, (float)c.x, (float)c.y, (float)c.w, (float)c.h, 13, press_fill(ui, FS_UI_ACT_TOGGLE_LANG, C_DISABLED), C_CARD_LINE, 1);
    for (int i = 0; i < 2; i++) {
        float hx = (float)c.x + 3 + i * (float)(c.w / 2 - 3);
        float hw = (float)(c.w / 2 - 3);
        bool active = (lang == 1) == (i == 1);
        if (active)
            rrect(ui, hx, (float)c.y + 3, hw, (float)c.h - 6, 10, C_OK);
        text(ui, i == 0 ? "EN" : "ES", hx + hw / 2, (float)c.y + (float)c.h / 2 + dy, 11,
             active ? C_ON_OK : C_MUTED, ALIGN_CENTER, true, 0);
    }
    fs_ui_rect n = fs_ui_sound_chip_rect();
    if (sound_on)
        rrect(ui, (float)n.x, (float)n.y, (float)n.w, (float)n.h, 13, press_fill(ui, FS_UI_ACT_TOGGLE_SOUND, C_OK));
    else
        rrect_outline(ui, (float)n.x, (float)n.y, (float)n.w, (float)n.h, 13, press_fill(ui, FS_UI_ACT_TOGGLE_SOUND, C_DISABLED), C_CARD_LINE, 1);
    note(ui, (float)n.x + 7, (float)n.y + 7 + press_dy(ui, FS_UI_ACT_TOGGLE_SOUND), sound_on ? C_ON_OK : C_MUTED);
}

static void draw_bottom_main(fs_ui *ui, const fs_ui_model *m)
{
    bool busy = m->progress_permille >= 0;

    if (busy) {
        text(ui, m->progress_label, 12, 11, 11, C_TEXT, ALIGN_LEFT, true, m->progress_spinner ? 266 : 296);
        if (m->progress_spinner) { /* 8 dots, the lit one walks round */
            int lit = fs_check_spinner_phase(ui->frame_ms, 8);
            for (int d = 0; d < 8; d++) {
                float a = (float)d * 6.2831853f / 8.0f;
                dot(ui, 300.0f + 7.0f * sinf(a), 11.0f - 7.0f * cosf(a), d == lit ? C_OK : C_CARD_LINE);
            }
        }
        uint64_t now = ui->frame_ms;
        uint32_t dt = ui->progress_ms == 0 || now < ui->progress_ms ? 0 : (uint32_t)(now - ui->progress_ms);
        ui->shown_permille = fs_anim_follow(ui->shown_permille, (float)m->progress_permille, dt);
        ui->progress_ms = now;
        float pm = ui->shown_permille;
        rrect(ui, 12, 22, 296, 6, 3, C_CARD_LINE);
        if (pm > 0.0f) {
            float fw = 296.0f * pm / 1000.0f;
            rrect(ui, 12, 22, fw < 6.0f ? 6.0f : fw, 6, 3, C_OK);
        }
    } else {
        ui->shown_permille = 0.0f; /* the next operation starts from empty */
        ui->progress_ms = 0;
        float hx = fs_shape_snap(fs_tween_value(&ui->tab_x, ui->frame_ms));
        fs_ui_rect r0 = fs_ui_tab_rect(0);
        float cover[2]; /* how much of each tab the green highlight is under, 0..1 */
        for (int t = 0; t < 2; t++) {
            fs_ui_rect r = fs_ui_tab_rect(t);
            float lo = hx > (float)r.x ? hx : (float)r.x;
            float hi = hx < (float)r.x ? hx + (float)r.w : (float)(r.x + r.w); /* the highlight is as wide as a tab */
            cover[t] = hi > lo ? (hi - lo) / (float)r.w : 0.0f;
            if (cover[t] < 1.0f)
                rrect_outline(ui, (float)r.x, (float)r.y, (float)r.w, (float)r.h, 8,
                              press_fill(ui, t == 0 ? FS_UI_ACT_PAGE_FIRMWARE : FS_UI_ACT_PAGE_APPS, C_DISABLED), C_CARD_LINE, 1);
        }
        rrect(ui, hx, (float)r0.y, (float)r0.w, (float)r0.h, 8, C_OK);
        for (int t = 0; t < 2; t++) {
            fs_ui_rect r = fs_ui_tab_rect(t);
            text(ui, fs_ui_text(m->lang, t == 0 ? FS_STR_TAB_FIRMWARE : FS_STR_TAB_APPS), (float)r.x + r.w / 2.0f,
                 (float)r.y + r.h / 2.0f + press_dy(ui, t == 0 ? FS_UI_ACT_PAGE_FIRMWARE : FS_UI_ACT_PAGE_APPS), 11, fs_anim_mix(C_MUTED, C_ON_OK, cover[t]), ALIGN_CENTER, true, (float)r.w - 8);
        }
        if (m->page == 1) { /* Universal-DB switch: a chip you can touch */
            fs_ui_rect c = fs_ui_browser_chip_rect();
            if (m->browser_on)
                rrect(ui, (float)c.x, (float)c.y, (float)c.w, (float)c.h, 8, press_fill(ui, FS_UI_ACT_TOGGLE_BROWSER, C_OK));
            else
                rrect_outline(ui, (float)c.x, (float)c.y, (float)c.w, (float)c.h, 8, press_fill(ui, FS_UI_ACT_TOGGLE_BROWSER, C_DISABLED),
                              C_CARD_LINE, 1);
            text(ui, fs_ui_text(m->lang, m->browser_on ? FS_STR_CHIP_UDB_ON : FS_STR_CHIP_UDB_OFF), (float)c.x + c.w / 2.0f,
                 (float)c.y + c.h / 2.0f + press_dy(ui, FS_UI_ACT_TOGGLE_BROWSER), 9, m->browser_on ? C_ON_OK : C_MUTED, ALIGN_CENTER, true, (float)c.w - 6);
        } else if (m->self_chip) { /* a FirmSync update is waiting: a chip to touch */
            fs_ui_rect c = fs_ui_self_chip_rect();
            rrect(ui, (float)c.x, (float)c.y, (float)c.w, (float)c.h, 8, press_fill(ui, FS_UI_ACT_SELF_UPDATE, C_WARN));
            text(ui, fs_ui_text(m->lang, FS_STR_CHIP_SELF), (float)c.x + c.w / 2.0f,
                 (float)c.y + c.h / 2.0f + press_dy(ui, FS_UI_ACT_SELF_UPDATE), 9, C_ON_WARN, ALIGN_CENTER, true,
                 (float)c.w - 6);
        } else {
            text(ui, fs_ui_text(m->lang, FS_STR_APPS_HINT), 308, 16, 8, C_MUTED, ALIGN_RIGHT, false, 90);
        }
    }

    for (int i = 0; i < FS_UI_ACT_COUNT; i++) {
        fs_ui_rect r = fs_ui_action_rect(i);
        bool on = m->action_enabled[i] && !busy;
        u32 accent = ACTIONS[i].color;
        float dy = press_dy(ui, (fs_ui_action)i);
        rrect_outline(ui, (float)r.x, (float)r.y, (float)r.w, (float)r.h, 12, press_fill(ui, (fs_ui_action)i, on ? C_CARD : C_DISABLED),
                      on ? accent : C_CARD_LINE, 2);
        badge(ui, (float)r.x + 22, (float)r.y + 36 + dy, on ? accent : C_CARD_LINE);
        text(ui, ACTIONS[i].key, (float)r.x + 22, (float)r.y + 36 + dy, 12, C_ON_BTN, ALIGN_CENTER, true, 0);
        const char *l1 = fs_ui_text(m->lang, ACTIONS[i].line1), *l2 = fs_ui_text(m->lang, ACTIONS[i].line2);
        if (m->page == 1 && i == FS_UI_ACT_UPDATE_LUMA) { /* X installs or updates the selected app */
            l1 = m->install_line1;
            l2 = m->install_line2;
        } else if (m->page == 1 && i == FS_UI_ACT_SYNC_CTRNAND) { /* Y searches Universal-DB (when the switch is on) */
            l1 = fs_ui_text(m->lang, FS_STR_BTN_SEARCH_1);
            l2 = fs_ui_text(m->lang, FS_STR_BTN_SEARCH_2);
        } else if (m->page == 1 && i == FS_UI_ACT_UPDATE_GM9) { /* L updates every app with an update; with none, installs every app that is missing */
            l1 = fs_ui_text(m->lang, m->nupdates > 0 ? FS_STR_BTN_UPD_ALL_1 : FS_STR_BTN_ALL_1);
            l2 = fs_ui_text(m->lang, m->nupdates > 0 ? FS_STR_BTN_UPD_ALL_2 : FS_STR_BTN_ALL_2);
        }
        text(ui, l1, (float)r.x + 44, (float)r.y + 28 + dy, 12, on ? C_TEXT : C_MUTED, ALIGN_LEFT, true, 97);
        text(ui, l2, (float)r.x + 44, (float)r.y + 45 + dy, 10, on ? C_TEXT : C_MUTED, ALIGN_LEFT, false, 97);
    }

    if (m->message[0] == '\0' && m->page == 1 && !busy && m->napps > 0)
        text(ui, fs_ui_text(m->lang, FS_STR_APPS_HINT_REMOVE), 12, 195, 9, C_MUTED, ALIGN_LEFT, false, 296);
    if (m->message[0] != '\0')
        text(ui, m->message, 12, 195, 10, m->message_is_error ? C_ERR : C_TEXT, ALIGN_LEFT, false, 296);
    /* while a check runs the hint takes the place of the Log label */
    draw_bottom_bar(ui, m->lang, m->sound_on, busy && m->progress_hint[0] != '\0' ? m->progress_hint : fs_ui_text(m->lang, FS_STR_BAR_LOG),
                    busy && m->progress_hint[0] != '\0' ? 9 : 10, fs_ui_text(m->lang, FS_STR_BAR_EXIT));
}

/* The panel of a confirmation: frame, optional icon and warning mark, title and lines. Shared by the Yes/No and the three-answer dialogs. */
static void draw_confirm_panel(fs_ui *ui, const char *title, const char *const *lines, int nlines, bool danger,
                               const fs_ui_icon *icon)
{
    u32 accent = danger ? C_WARN : C_OK;
    fs_ui_rect p = fs_ui_confirm_panel_rect();
    rrect_outline(ui, (float)p.x, (float)p.y, (float)p.w, (float)p.h, 12, C_CARD, accent, 2);
    if (danger)
        mark(ui, (float)p.x + 20, (float)p.y + 20, false);
    /* With an icon (48 px, y + 6 .. y + 54) the title and the first line sit to its right. */
    float ix = icon != NULL && icon->shown ? 58.0f : 0.0f;
    if (ix > 0.0f)
        draw_icon(ui, icon, (float)p.x + 12, (float)p.y + 6, 48);
    text(ui, title, (float)p.x + (danger ? 34 : 16) + ix, (float)p.y + 20, 14, C_TEXT, ALIGN_LEFT, true,
         (float)p.w - 50 - ix);
    if (lines == NULL || nlines < 0)
        nlines = 0;
    if (nlines > 7)
        nlines = 7;
    for (int i = 0; i < nlines; i++)
        text(ui, lines[i], (float)p.x + 16 + (i == 0 ? ix : 0.0f), (float)p.y + 46 + 17.0f * i, 11, i == 0 ? C_TEXT : C_MUTED,
             ALIGN_LEFT, false, (float)p.w - 32 - (i == 0 ? ix : 0.0f));
}

/* A button label "row 1|row 2" drawn on two rows, centred in `r`. */
static void draw_two_row_label(fs_ui *ui, const char *label, fs_ui_rect r, u32 color)
{
    char top[64];
    const char *bar = strchr(label, '|');
    size_t n = bar != NULL ? (size_t)(bar - label) : strlen(label);
    if (n >= sizeof(top))
        n = sizeof(top) - 1;
    memcpy(top, label, n);
    top[n] = '\0';
    float cx = (float)r.x + r.w / 2.0f;
    text(ui, top, cx, (float)r.y + (bar != NULL ? 14.0f : r.h / 2.0f), 11, color, ALIGN_CENTER, true, (float)r.w - 6);
    if (bar != NULL)
        text(ui, bar + 1, cx, (float)r.y + 29.0f, 11, color, ALIGN_CENTER, true, (float)r.w - 6);
}

static void draw_bottom_confirm(fs_ui *ui, int lang, const char *title, const char *const *lines,
                                int nlines, bool danger, bool armed, const fs_ui_icon *icon, bool notes)
{
    u32 accent = danger ? C_WARN : C_OK;
    u32 on_accent = danger ? C_ON_WARN : C_ON_OK;
    draw_confirm_panel(ui, title, lines, nlines, danger, icon);
    fs_ui_rect yes = notes ? fs_ui_choice_button_rect(0) : fs_ui_confirm_button_rect(true);
    fs_ui_rect no = notes ? fs_ui_choice_button_rect(2) : fs_ui_confirm_button_rect(false);
    /* until armed (see fs_ui_confirm_step) "Yes" is dimmed: it does not react yet */
    rrect(ui, (float)yes.x, (float)yes.y, (float)yes.w, (float)yes.h, 10, armed ? accent : C_CARD_LINE);
    text(ui, fs_ui_text(lang, FS_STR_YES), (float)yes.x + yes.w / 2.0f, (float)yes.y + yes.h / 2.0f, 14,
         armed ? on_accent : C_MUTED, ALIGN_CENTER, true, (float)yes.w - 8);
    rrect_outline(ui, (float)no.x, (float)no.y, (float)no.w, (float)no.h, 10, C_DISABLED, C_CARD_LINE, 2);
    text(ui, fs_ui_text(lang, FS_STR_NO), (float)no.x + no.w / 2.0f, (float)no.y + no.h / 2.0f, 14, C_TEXT, ALIGN_CENTER,
         true, 0);
    if (notes) {
        fs_ui_rect r = fs_ui_choice_button_rect(1);
        rrect_outline(ui, (float)r.x, (float)r.y, (float)r.w, (float)r.h, 10, C_DISABLED, armed ? accent : C_CARD_LINE, 2);
        draw_two_row_label(ui, fs_ui_text(lang, FS_STR_NOTES_BTN), r, armed ? C_TEXT : C_MUTED);
    }
}

static void draw_bottom_choice(fs_ui *ui, int lang, const char *title, const char *const *lines, int nlines, bool armed)
{
    draw_confirm_panel(ui, title, lines, nlines, false, NULL);
    static const fs_ui_str labels[3] = {FS_STR_CHOICE_FIRST, FS_STR_CHOICE_SECOND, FS_STR_CHOICE_LATER};
    for (int i = 0; i < 3; i++) {
        fs_ui_rect r = fs_ui_choice_button_rect(i);
        if (i < 2) { /* until armed these two are dimmed: they do not react yet */
            rrect(ui, (float)r.x, (float)r.y, (float)r.w, (float)r.h, 10, armed ? C_OK : C_CARD_LINE);
            draw_two_row_label(ui, fs_ui_text(lang, labels[i]), r, armed ? C_ON_OK : C_MUTED);
        } else {
            rrect_outline(ui, (float)r.x, (float)r.y, (float)r.w, (float)r.h, 10, C_DISABLED, C_CARD_LINE, 2);
            draw_two_row_label(ui, fs_ui_text(lang, labels[i]), r, C_TEXT);
        }
    }
}

/* ---- log viewer ----------------------------------------------------------------------------- */

#define LOG_LINE_H 13.0f
#define LOG_TOP 32.0f
#define LOG_VISIBLE 14

/* Display rows of the log page: every log line wrapped at the normal size (never shrunk, never
 * cut), continuation rows indented. The rows point into `text`, the sanitized copy of the lines. */
typedef struct {
    const char *const *lines; /* sanitized lines */
    int nlines;
    fs_wrap_row rows[FS_WRAP_MAX_ROWS];
    int nrows;
} log_view;

#define LOG_TEXT_PX 9.0f
#define LOG_ROW_W 366.0f
#define LOG_INDENT 12.0f
#define LOG_LINE_BUF 1024 /* bytes of one sanitized log line (the reader's own limit) */

typedef struct {
    fs_ui *ui;
} log_measure_ctx;

/* Width of s[0, len) at the log text size. A row longer than one drawn string can hold (TEXT_MAX)
 * reports an impossible width, so no row is ever longer than text() can draw. */
static float log_measure(void *ctx, const char *s, size_t len)
{
    char b[TEXT_MAX];
    if (len >= sizeof(b))
        return 1.0e9f;
    memcpy(b, s, len);
    b[len] = '\0';
    /* the face text() will draw the row with: a bundled font when it has every glyph, else the system font */
    char sb[TEXT_MAX], e[TEXT_MAX + 4];
    const char *shown;
    face f;
    fs_ui_sanitize(b, sb, sizeof(sb));
    return layout(((log_measure_ctx *)ctx)->ui, sb, LOG_TEXT_PX, false, 0.0f, &f, e, &shown);
}

static void draw_top_log(fs_ui *ui, const fs_ui_model *m, const log_view *v, int first)
{
    char buf[64];
    draw_header(ui, m);
    rrect(ui, 8, 32, 384, 194, 10, C_CARD);
    for (int i = 0; i < LOG_VISIBLE && first + i < v->nrows; i++) {
        const fs_wrap_row *r = &v->rows[first + i];
        float y = LOG_TOP + 8 + LOG_LINE_H * i;
        float x = r->cont ? 18.0f + LOG_INDENT : 18.0f;
        if (r->kind == FS_WRAP_TEXT) {
            char row[TEXT_MAX];
            memcpy(row, v->lines[r->line] + r->off, (size_t)r->len);
            row[r->len] = '\0';
            text(ui, row, x, y, LOG_TEXT_PX, C_TEXT, ALIGN_LEFT, false, 0);
        } else {
            int id = r->kind == FS_WRAP_CUT_OLDER ? FS_STR_LOG_CUT_OLDER : r->kind == FS_WRAP_CUT_NEWER ? FS_STR_LOG_CUT_NEWER : FS_STR_LOG_CUT_REST;
            text(ui, fs_ui_text(m->lang, id), x, y, LOG_TEXT_PX, C_MUTED, ALIGN_LEFT, false, LOG_ROW_W - (x - 18.0f));
        }
    }
    /* "Lines a-b of n" counts log lines (not display rows): the ones with text on the page. */
    int lo = 0, hi = 0;
    if (fs_wrap_window_lines(v->rows, v->nrows, first, LOG_VISIBLE, &lo, &hi))
        snprintf(buf, sizeof(buf), fs_ui_text(m->lang, FS_STR_LOG_RANGE), lo + 1, hi + 1, v->nlines);
    else
        snprintf(buf, sizeof(buf), fs_ui_text(m->lang, FS_STR_LOG_RANGE), 0, 0, v->nlines);
    text(ui, buf, 200, 233, 9, C_MUTED, ALIGN_CENTER, false, 0);
}

static void draw_bottom_log(fs_ui *ui, int lang, const char *title, int n, int first)
{
    text(ui, title, 12, 16, 13, C_TEXT, ALIGN_LEFT, true, 296);
    rrect(ui, 12, 36, 296, 120, 10, C_CARD);
    text(ui, fs_ui_text(lang, FS_STR_LOG_HINT_SCROLL), 26, 62, 11, C_TEXT, ALIGN_LEFT, false, 270);
    text(ui, fs_ui_text(lang, FS_STR_LOG_HINT_DRAG), 26, 86, 11, C_TEXT, ALIGN_LEFT, false, 270);
    text(ui, fs_ui_text(lang, FS_STR_LOG_HINT_BACK), 26, 110, 11, C_TEXT, ALIGN_LEFT, false, 270);
    /* scroll position track */
    rrect(ui, 296, 44, 6, 104, 3, C_CARD_LINE);
    if (n > LOG_VISIBLE) {
        float th = 104.0f * LOG_VISIBLE / (float)n;
        float ty = 44.0f + (104.0f - th) * (float)first / (float)(n - LOG_VISIBLE);
        rrect(ui, 296, ty, 6, th, 3, C_OK);
    }
    draw_bottom_bar(ui, lang, false, fs_ui_text(lang, FS_STR_LOG_BAR_BACK), 10, NULL);
}

/* ---- frames --------------------------------------------------------------------------------- */

/* 3D on or off, as the slider says. Between two frames with the GPU idle: the picture on screen keeps its own mode until the next one is ready. */
static void stereo_update(fs_ui *ui)
{
    if (ui->eyes[FS_EYE_LEFT] == NULL)
        return;
    const uint64_t now = (uint64_t)osGetTime();
    const float slider = osGet3DSliderState();
    const uint64_t dt = now > ui->frame_ms ? now - ui->frame_ms : 0;
    bool on = fs_stereo_step(ui->stereo, &ui->depth, slider, dt > 1000 ? 1000u : (unsigned)dt);
    if (on == ui->stereo)
        return;
    gpu_idle();
    ui->stereo = on;
    if (on)
        gfxSet3D(true);
    else
        gfxSetWide(ui->wide);
    C3D_RenderTarget *left = on ? ui->eyes[FS_EYE_LEFT] : ui->top;
    C3D_RenderTargetSetOutput(left, GFX_TOP, GFX_LEFT, left->transferFlags); /* (the right eye's stays linked: not drawn, not shown) */
}

static void frame_begin(fs_ui *ui)
{
    stereo_update(ui);
    ui->frame_ms = (uint64_t)osGetTime();
    C2D_TextBufClear(ui->buf);
    if (ui->tc.full) { /* only here: a slot in use never changes in the middle of a frame */
        fs_tc_clear(&ui->tc);
        C2D_TextBufClear(ui->kept);
    }
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
}

static void scene(fs_ui *ui, C3D_RenderTarget *t)
{
    ui->on_top = t != ui->bottom;
    C2D_TargetClear(t, C_BG);
    C2D_SceneBegin(t);
    if (ui->lift_x != 0.0f || ui->shift_x != 0.0f || ui->shift_y != 0.0f)
        view(ui, 0, 0, 0);
}

/* The top screen is drawn once, or in 3D once for each eye: for (int k = 0; top_scene(ui, k); k++) draw. */
static bool top_scene(fs_ui *ui, int k)
{
    if (k >= (ui->stereo ? 2 : 1))
        return false;
    ui->eye = k == 0 ? FS_EYE_LEFT : FS_EYE_RIGHT;
    scene(ui, ui->stereo ? ui->eyes[ui->eye] : ui->top);
    return true;
}

void fs_ui_draw(fs_ui *ui, const fs_ui_model *m)
{
    if (aptShouldClose()) {
        return; /* closed from the HOME Menu: the GPU is not ours any more, and waiting for a frame would never end */
    }
    motion_update(ui, m);
    frame_begin(ui);
    for (int k = 0; top_scene(ui, k); k++)
        draw_top(ui, m);
    scene(ui, ui->bottom);
    draw_bottom_main(ui, m);
    C3D_FrameEnd(0);
}

fs_ui_action fs_ui_poll(const fs_ui_model *m, uint32_t keys_down, bool touched, int touch_x, int touch_y)
{
    if (m->page == 1) {
        fs_ui_action extra = fs_ui_pick_apps_extra(m->progress_permille >= 0, keys_down, touched, touch_x, touch_y);
        if (extra != FS_UI_ACT_NONE)
            return extra;
    } else {
        fs_ui_action self = fs_ui_pick_self(m->progress_permille >= 0, m->self_chip, touched, touch_x, touch_y);
        if (self != FS_UI_ACT_NONE)
            return self;
    }
    fs_ui_action sound = fs_ui_pick_sound(m->progress_permille >= 0, touched, touch_x, touch_y);
    if (sound != FS_UI_ACT_NONE)
        return sound;
    return fs_ui_pick_action(m->action_enabled, m->progress_permille >= 0, keys_down, touched, touch_x,
                             touch_y);
}

/* Analog sticks (circle pad, New 3DS C-stick) and ZL/ZR must not block the "all keys released"
 * guard: a drifting stick would keep Yes from ever arming. None of them can confirm. */
#define CONFIRM_IGNORED_KEYS                                                                 \
    (KEY_CPAD_UP | KEY_CPAD_DOWN | KEY_CPAD_LEFT | KEY_CPAD_RIGHT | KEY_CSTICK_UP |          \
     KEY_CSTICK_DOWN | KEY_CSTICK_LEFT | KEY_CSTICK_RIGHT | KEY_ZL | KEY_ZR)

static void on_apt_hook(APT_HookType hook, void *param)
{
    if (hook == APTHOOK_ONRESTORE || hook == APTHOOK_ONWAKEUP)
        *(volatile bool *)param = true;
}

bool fs_ui_confirm(fs_ui *ui, const fs_ui_model *m, const char *title, const char *const *lines,
                   int nlines, bool danger)
{
    return fs_ui_confirm_icon(ui, m, title, lines, nlines, danger, NULL);
}

static void show_text(fs_ui *ui, const fs_ui_model *m, const char *title, const char *const *lines, int nlines, bool from_start);

/* The page behind "What's new": the lines of `notes`. No more lines than rows fit, plus one, so that the viewer says it is cut. */
static void show_notes(fs_ui *ui, const fs_ui_model *m, const char *heading, const fs_notes *notes)
{
    static const char *lines[FS_WRAP_MAX_ROWS + 1];
    char *plain = fs_notes_plain(notes, m->lang == 1 ? FS_LANG_ES : FS_LANG_EN);
    int n = 0;
    if (plain == NULL)
        lines[n++] = fs_ui_text(m->lang, notes->text != NULL ? FS_STR_NOTES_NO_TEXT : FS_STR_NOTES_NONE);
    for (char *p = plain; p != NULL && n < FS_WRAP_MAX_ROWS + 1;) {
        char *end = strchr(p, '\n');
        if (end != NULL)
            *end++ = '\0';
        lines[n++] = p;
        p = end;
    }
    show_text(ui, m, heading, lines, n, true);
    free(plain);
}

/* The one confirmation loop. `heading` not NULL: with the "What's new" button. */
static bool confirm_loop(fs_ui *ui, const fs_ui_model *m, const char *title, const char *const *lines, int nlines, bool danger,
                         const fs_ui_icon *icon, const char *heading, const fs_notes *notes)
{
    fs_ui_confirm_state st;
    volatile bool resumed = false;
    aptHookCookie cookie;
    bool answer = false;

    fs_ui_confirm_init(&st);
    const uint64_t open_ms = (uint64_t)osGetTime(); /* the entrance; the guard above is not changed by it */
    aptHook(&cookie, on_apt_hook, (void *)&resumed);
    while (aptMainLoop()) {
        if (resumed) { /* back from HOME / sleep: the guard starts again */
            resumed = false;
            fs_ui_confirm_resume(&st);
        }
        hidScanInput();
        u32 held = hidKeysHeld() & ~CONFIRM_IGNORED_KEYS;
        bool touched = (held & KEY_TOUCH) != 0;
        touchPosition tp = {0, 0};
        if (touched)
            hidTouchRead(&tp);
        fs_ui_confirm_result r = heading != NULL ? fs_ui_confirm_step_notes(&st, hidKeysDown(), held, touched, tp.px, tp.py)
                                                 : fs_ui_confirm_step(&st, hidKeysDown(), held, touched, tp.px, tp.py);
        if (r == FS_UI_CONFIRM_NOTES) {
            fs_sound_play(fs_cue_confirm(r));
            show_notes(ui, m, heading, notes);
            fs_ui_confirm_resume(&st); /* a key held in there is no answer here */
            continue;
        }
        if (r != FS_UI_CONFIRM_NONE) {
            answer = (r == FS_UI_CONFIRM_YES);
            fs_sound_play(fs_cue_confirm(r));
            break;
        }
        frame_begin(ui);
        for (int k = 0; top_scene(ui, k); k++)
            draw_top(ui, m);
        scene(ui, ui->bottom);
        float e = entrance_p(open_ms);
        entrance_begin(ui, e);
        draw_bottom_confirm(ui, m->lang, title, lines, nlines, danger, fs_ui_confirm_armed(&st), icon, heading != NULL);
        entrance_end(ui, e, 0, 0, FS_UI_BOTTOM_W, 240);
        C3D_FrameEnd(0);
    }
    aptUnhook(&cookie);
    return answer;
}

bool fs_ui_confirm_icon(fs_ui *ui, const fs_ui_model *m, const char *title, const char *const *lines, int nlines,
                        bool danger, const fs_ui_icon *icon)
{
    return confirm_loop(ui, m, title, lines, nlines, danger, icon, NULL, NULL);
}

bool fs_ui_confirm_notes(fs_ui *ui, const fs_ui_model *m, const char *title, const char *const *lines, int nlines, bool danger,
                         const char *heading, const fs_notes *notes)
{
    return confirm_loop(ui, m, title, lines, nlines, danger, NULL, heading, notes);
}

fs_ui_choice_result fs_ui_ask_keep(fs_ui *ui, const fs_ui_model *m, const char *title, const char *const *lines, int nlines)
{
    fs_ui_confirm_state st;
    volatile bool resumed = false;
    aptHookCookie cookie;
    fs_ui_choice_result answer = FS_UI_CHOICE_LATER; /* closing the app is "Later": nothing chosen for the user */

    fs_ui_confirm_init(&st);
    const uint64_t open_ms = (uint64_t)osGetTime(); /* the entrance; the guard above is not changed by it */
    aptHook(&cookie, on_apt_hook, (void *)&resumed);
    while (aptMainLoop()) {
        if (resumed) {
            resumed = false;
            fs_ui_confirm_resume(&st);
        }
        hidScanInput();
        u32 held = hidKeysHeld() & ~CONFIRM_IGNORED_KEYS;
        bool touched = (held & KEY_TOUCH) != 0;
        touchPosition tp = {0, 0};
        if (touched)
            hidTouchRead(&tp);
        fs_ui_choice_result r = fs_ui_choice_step(&st, hidKeysDown(), held, touched, tp.px, tp.py);
        if (r != FS_UI_CHOICE_NONE) {
            answer = r;
            fs_sound_play(fs_cue_choice(r));
            break;
        }
        frame_begin(ui);
        for (int k = 0; top_scene(ui, k); k++)
            draw_top(ui, m);
        scene(ui, ui->bottom);
        float e = entrance_p(open_ms);
        entrance_begin(ui, e);
        draw_bottom_choice(ui, m->lang, title, lines, nlines, fs_ui_confirm_armed(&st));
        entrance_end(ui, e, 0, 0, FS_UI_BOTTOM_W, 240);
        C3D_FrameEnd(0);
    }
    aptUnhook(&cookie);
    return answer;
}

void fs_ui_show_log(fs_ui *ui, const fs_ui_model *m, const char *const *lines, int nlines)
{
    show_text(ui, m, fs_ui_text(m->lang, FS_STR_LOG_TITLE), lines, nlines, false);
}

/* The page of the log (its newest lines in view, the oldest dropped when they do not fit) and of the notes (`from_start`). */
static void show_text(fs_ui *ui, const fs_ui_model *m, const char *title, const char *const *lines, int nlines, bool from_start)
{
    static log_view v; /* ~4 KiB of rows; this page is never re-entered */
    char *store = NULL;
    const char **clean = NULL;
    log_measure_ctx mc = {ui};
    const fs_wrap_cfg cfg = {LOG_ROW_W, LOG_INDENT, log_measure, &mc, from_start};

    if (lines == NULL || nlines < 0)
        nlines = 0;
    v.nlines = nlines;
    v.nrows = 0;
    if (nlines > 0) {
        static const char *oom[1];
        const char **src;
        store = malloc((size_t)nlines * LOG_LINE_BUF);
        clean = malloc((size_t)nlines * sizeof(*clean));
        if (store == NULL || clean == NULL) { /* never a silent no-op: one row says why and where the log is */
            free(store);
            free(clean);
            store = NULL;
            clean = NULL;
            oom[0] = fs_ui_text(m->lang, from_start ? FS_STR_NOTES_NO_TEXT : FS_STR_LOG_NO_MEMORY); /* the notes are not in the log */
            src = oom;
            nlines = 1;
            v.nlines = 1;
        } else {
            for (int i = 0; i < nlines; i++) {
                fs_ui_sanitize(lines[i], store + (size_t)i * LOG_LINE_BUF, LOG_LINE_BUF);
                clean[i] = store + (size_t)i * LOG_LINE_BUF;
            }
            src = clean;
        }
        ui->on_top = true; /* the rows are measured for the screen that shows them */
        v.lines = src;
        v.nrows = fs_wrap_lines(src, nlines, &cfg, v.rows);
    }
    int max_first = v.nrows > LOG_VISIBLE ? v.nrows - LOG_VISIBLE : 0;
    float pos = from_start ? 0.0f : (float)max_first; /* the log: newest rows in view */
    int last_touch_y = -1;

    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown(), held = hidKeysHeld();
        if (down & KEY_B) {
            fs_sound_play(FS_CUE_BACK);
            break;
        }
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

        frame_begin(ui);
        int first = (int)floorf(pos + 0.5f);
        for (int k = 0; top_scene(ui, k); k++)
            draw_top_log(ui, m, &v, first);
        scene(ui, ui->bottom);
        draw_bottom_log(ui, m->lang, title, v.nrows, first);
        C3D_FrameEnd(0);
    }
    free(store);
    free(clean);
}

/* ---- Universal-DB results list and keyboard ------------------------------------------------- */

static void draw_bottom_list(fs_ui *ui, int lang, const char *title, const char *footer, int sel, int n)
{
    char buf[48];
    text(ui, title, 12, 16, 13, C_TEXT, ALIGN_LEFT, true, 296);
    rrect(ui, 12, 36, 296, 120, 10, C_CARD);
    text(ui, fs_ui_text(lang, FS_STR_LIST_HINT), 26, 62, 11, C_TEXT, ALIGN_LEFT, false, 270);
    snprintf(buf, sizeof(buf), "%d / %d", n > 0 ? sel + 1 : 0, n);
    text(ui, buf, 26, 86, 11, C_MUTED, ALIGN_LEFT, false, 270);
    if (footer != NULL && footer[0] != '\0')
        text(ui, footer, 26, 110, 10, C_MUTED, ALIGN_LEFT, false, 270);
}

int fs_ui_pick_list(fs_ui *ui, const fs_ui_model *m, const char *title, const fs_ui_app_row *rows, int n, const char *footer)
{
    int sel = 0, scroll = 0;
    fs_tween sel_y, scroll_y; /* like the Apps list: 38 px per row */
    fs_tween_jump(&sel_y, 0.0f);
    fs_tween_jump(&scroll_y, 0.0f);
    const uint64_t open_ms = (uint64_t)osGetTime();
    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown(), rep = hidKeysDownRepeat();
        if (down & KEY_B) {
            fs_sound_play(FS_CUE_BACK);
            return -1;
        }
        if (n > 0 && (down & KEY_A)) {
            fs_sound_play(FS_CUE_ACCEPT);
            return sel;
        }
        const int was = sel;
        if (rep & KEY_DUP)
            sel = fs_ui_select_move(sel, n, -1);
        if (rep & KEY_DDOWN)
            sel = fs_ui_select_move(sel, n, 1);
        if (down & KEY_DLEFT)
            sel = fs_ui_select_move(sel, n, -FS_UI_APPS_VISIBLE);
        if (down & KEY_DRIGHT)
            sel = fs_ui_select_move(sel, n, FS_UI_APPS_VISIBLE);
        fs_sound_play(sel != was ? FS_CUE_MOVE : FS_CUE_NONE);
        scroll = fs_ui_apps_scroll(sel, scroll, n);

        frame_begin(ui);
        uint64_t now = ui->frame_ms;
        float e = entrance_p(open_ms);
        fs_tween_to(&sel_y, (float)(LIST_ROW_PITCH * sel), now, FS_ANIM_SELECT_MS);
        fs_tween_to(&scroll_y, (float)(LIST_ROW_PITCH * scroll), now, FS_ANIM_SELECT_MS);
        for (int k = 0; top_scene(ui, k); k++) {
            draw_header(ui, m);
            entrance_begin(ui, e);
            draw_app_list(ui, rows, n, fs_tween_value(&sel_y, now), fs_tween_value(&scroll_y, now));
            entrance_end(ui, e, 0, 28, 400, 212);
        }
        scene(ui, ui->bottom);
        entrance_begin(ui, e);
        draw_bottom_list(ui, m->lang, title, footer, sel, n);
        entrance_end(ui, e, 0, 0, FS_UI_BOTTOM_W, 208);
        draw_bottom_bar(ui, m->lang, false, fs_ui_text(m->lang, FS_STR_LOG_BAR_BACK), 10, NULL);
        C3D_FrameEnd(0);
    }
    return -1;
}

static void draw_pick_button(fs_ui *ui, fs_ui_rect r, const char *label, bool on)
{
    rrect_outline(ui, (float)r.x, (float)r.y, (float)r.w, (float)r.h, 8, on ? C_OK : C_DISABLED, C_CARD_LINE, 1);
    text(ui, label, (float)r.x + (float)r.w / 2, (float)r.y + (float)r.h / 2, 11, on ? C_ON_OK : C_MUTED, ALIGN_CENTER, true, (float)r.w - 6);
}

bool fs_ui_pick_files(fs_ui *ui, const fs_ui_model *m, const char *app_name, const fs_pick_set *set, fs_pick_state *st)
{
    bool confirmed = false;
    char buf[160];
    const uint64_t open_ms = (uint64_t)osGetTime();
    while (aptMainLoop()) {
        hidScanInput();
        u32 held = hidKeysHeld();
        bool begun = (hidKeysDown() & KEY_TOUCH) != 0;
        touchPosition tp = {0, 0};
        if (held & KEY_TOUCH)
            hidTouchRead(&tp);
        const int was = st->cursor, marked = fs_pick_marked(st);
        fs_pick_event ev = fs_pick_step(st, hidKeysDown(), hidKeysDownRepeat(), begun, tp.px, tp.py);
        if (ev == FS_PICK_EV_CANCEL) {
            fs_sound_play(FS_CUE_BACK);
            break;
        }
        if (ev == FS_PICK_EV_CONFIRM) {
            fs_sound_play(FS_CUE_ACCEPT);
            confirmed = true;
            break;
        }
        if (fs_pick_marked(st) != marked)
            fs_sound_play(FS_CUE_ACCEPT); /* a file marked or unmarked */
        else if (st->cursor != was)
            fs_sound_play(FS_CUE_MOVE);
        frame_begin(ui);
        float e = entrance_p(open_ms);
        for (int k = 0; top_scene(ui, k); k++) {
            draw_header(ui, m);
            entrance_begin(ui, e);
            lift(ui, FS_STEREO_CARD);
            rrect_outline(ui, 8, 36, 384, 110, 10, C_CARD, C_CARD_LINE, 1);
            fs_ui_build_pick_title(m->lang, app_name, buf, sizeof(buf));
            text(ui, buf, 200, 70, 14, C_TEXT, ALIGN_CENTER, true, 360);
            text(ui, fs_ui_text(m->lang, FS_STR_PICK_HINT), 200, 100, 10, C_MUTED, ALIGN_CENTER, false, 360);
            fs_ui_build_pick_marked(m->lang, fs_pick_marked(st), buf, sizeof(buf));
            text(ui, buf, 200, 122, 11, C_TEXT, ALIGN_CENTER, false, 360);
            lift(ui, 0);
            if (set->more) {
                fs_ui_build_pick_more(m->lang, buf, sizeof(buf));
                text(ui, buf, 200, 168, 10, C_WARN, ALIGN_CENTER, false, 380);
            }
            entrance_end(ui, e, 0, 28, 400, 212);
        }
        scene(ui, ui->bottom);
        entrance_begin(ui, e);
        text(ui, app_name, 12, 16, 13, C_TEXT, ALIGN_LEFT, true, 296);
        for (int k = 0; k < FS_PICK_VISIBLE && st->scroll + k < st->n; k++) {
            int idx = st->scroll + k;
            fs_ui_rect r = fs_pick_row_rect(k);
            fs_ui_build_pick_row(m->lang, set->items[idx].name, set->items[idx].size, set->items[idx].has_size, st->mark_seq[idx] != 0, buf, sizeof(buf));
            rrect_outline(ui, (float)r.x, (float)r.y, (float)r.w, (float)r.h, 8, st->mark_seq[idx] != 0 ? C_CARD_LINE : C_CARD, C_CARD_LINE, 1);
            if (idx == st->cursor)
                ring(ui, (float)r.x, (float)r.y, (float)r.w, (float)r.h, C_OK);
            text(ui, buf, (float)r.x + 10, (float)r.y + (float)r.h / 2, 11, C_TEXT, ALIGN_LEFT, false, (float)r.w - 20);
        }
        draw_pick_button(ui, fs_pick_up_rect(), "^", st->cursor > 0);
        draw_pick_button(ui, fs_pick_down_rect(), "v", st->cursor < st->n - 1);
        draw_pick_button(ui, fs_pick_ok_rect(), fs_ui_text(m->lang, FS_STR_PICK_OK), fs_pick_marked(st) > 0);
        entrance_end(ui, e, 0, 0, FS_UI_BOTTOM_W, 208);
        draw_bottom_bar(ui, m->lang, false, fs_ui_text(m->lang, FS_STR_PICK_BAR), 10, NULL);
        C3D_FrameEnd(0);
    }
    return confirmed;
}

bool fs_ui_text_input(fs_ui *ui, const char *hint, char *out, size_t cap)
{
    (void)ui;
    if (cap == 0)
        return false;
    out[0] = '\0';
#ifdef FIRMSYNC_TEST_QUERY
    /* Emulator test build only (make cia refuses it): the keyboard applet cannot be driven under xvfb. */
    (void)hint;
    snprintf(out, cap, "%s", FIRMSYNC_TEST_QUERY);
    return out[0] != '\0';
#else
    SwkbdState kb;
    swkbdInit(&kb, SWKBD_TYPE_NORMAL, 2, 40);
    swkbdSetHintText(&kb, hint);
    swkbdSetValidation(&kb, SWKBD_NOTBLANK_NOTEMPTY, 0, 0);
    char tmp[3 * 40 + 8] = "";
    SwkbdButton b = swkbdInputText(&kb, tmp, sizeof(tmp));
    if (b != SWKBD_BUTTON_RIGHT)
        return false;
    snprintf(out, cap, "%s", tmp);
    return out[0] != '\0';
#endif
}

/* ---- init / exit ---------------------------------------------------------------------------- */

/* The bundled fonts (romfs:/fonts, made by the Makefile from lib/noto-sans), enabled once romfs is mounted (the caller's
 * romfsInit comes after fs_ui_init) and each loaded the first time a string needs it: only the sizes the screens use take
 * linear memory (64 to 512 KB each, tools/crop-fonts.py). One that cannot
 * be loaded (romfs closed by the self-update, out of memory) is marked and logged once: strings of that size and weight are
 * drawn with the console's system font, as before; a font loaded once stays loaded until exit, so a string (and the log's
 * wrapped rows) keeps the face it was measured with. The app never fails to start over a font.
 * C2D_FontLoadSystem() would fail under Azahar without dumped system files; the NULL font is fine. */
static void free_fonts(fs_ui *ui)
{
    for (int w = 0; w < 2; w++)
        for (int b = 0; b < 2; b++)
            for (int i = 0; i < FS_UI_FONT_SLOTS; i++)
                if (ui->fonts[w][b][i] != NULL) {
                    C2D_FontFree(ui->fonts[w][b][i]);
                    ui->fonts[w][b][i] = NULL;
                }
    ui->fonts_ok = false;
}

void fs_ui_load_fonts(fs_ui *ui)
{
    free_fonts(ui); /* called once at start, before any frame drew with a bundled font */
    memset(ui->font_failed, 0, sizeof(ui->font_failed));
    ui->fonts_ok = true;
}

static C2D_Font font_at(fs_ui *ui, int bold, int slot)
{
    int w = wide_now(ui);
    if (!ui->fonts_ok || ui->font_failed[w][bold][slot]) {
        return NULL;
    }
    if (ui->fonts[w][bold][slot] == NULL) {
        char path[48];
        snprintf(path, sizeof(path), "romfs:/fonts/%s-%d.bcfnt", bold ? "bold" : "regular", fs_ui_font_file_px(w, slot));
        C2D_Font font = C2D_FontLoad(path);
        if (font == NULL) {
            fs_log("Font %s could not be loaded: using the system font for text of that size", path);
            ui->font_failed[w][bold][slot] = true;
            return NULL;
        }
        /* Baked at the exact size and drawn on whole pixels at scale 1.0: no filtering, or it would blur. A wide font is halved
         * in height: the linear filter falls midway between two rows and gives their mean, nearest would drop every other one. */
        GPU_TEXTURE_FILTER_PARAM filter = w ? GPU_LINEAR : GPU_NEAREST;
        C2D_FontSetFilter(font, filter, filter);
        ui->fonts[w][bold][slot] = font;
    }
    return ui->fonts[w][bold][slot];
}

/* What this console's top screen can do: the 800 px mode, and 3D. */
static void read_model(bool *wide, bool *stereo)
{
    u8 model = 0xFF;
    Result rc = cfguInit();
    if (R_SUCCEEDED(rc)) {
        rc = CFGU_GetSystemModel(&model);
        cfguExit();
    }
    if (R_FAILED(rc))
        fs_log("The console model could not be read (0x%08lX): the top screen stays at 400 px, without 3D", (unsigned long)rc);
    *wide = fs_ui_wide_ok(R_SUCCEEDED(rc), model);
    *stereo = fs_stereo_ok(R_SUCCEEDED(rc), model);
#ifdef FIRMSYNC_NO_WIDE /* for Azahar, which shows only the left half of the 800 px mode, and to see what an Old 2DS shows */
    *wide = false;
#endif
}

static void free_eyes(fs_ui *ui)
{
    for (int k = 0; k < 2; k++)
        if (ui->eyes[k] != NULL) {
            C3D_RenderTargetDelete(ui->eyes[k]);
            ui->eyes[k] = NULL;
        }
}

fs_ui *fs_ui_init(const char **why)
{
    const char *dummy;
    if (why == NULL)
        why = &dummy;
    *why = "";

    fs_ui *ui = calloc(1, sizeof(*ui));
    if (ui == NULL) {
        *why = "out of memory";
        return NULL;
    }
    fs_tween_jump(&ui->page, 1.0f); /* dialogs may draw before the first fs_ui_draw: at rest */
    ui->pressed = FS_UI_ACT_NONE;
    fs_tween_jump(&ui->tab_x, (float)fs_ui_tab_rect(0).x);

    gfxInitDefault();
    if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) {
        *why = "C3D_Init failed (GPU command buffer)";
        gfxExit();
        free(ui);
        return NULL;
    }
    if (!C2D_Init(MAX_OBJECTS)) {
        *why = "C2D_Init failed";
        C3D_Fini();
        gfxExit();
        free(ui);
        return NULL;
    }
    C2D_Prepare();

    bool stereo;
    read_model(&ui->wide, &stereo);
    if (stereo) { /* before `top`: each new target takes the screen over from the one before, and 3D starts off */
        ui->eyes[FS_EYE_LEFT] = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
        ui->eyes[FS_EYE_RIGHT] = C2D_CreateScreenTarget(GFX_TOP, GFX_RIGHT);
        if (ui->eyes[FS_EYE_LEFT] == NULL || ui->eyes[FS_EYE_RIGHT] == NULL) {
            fs_log("No video memory for 3D: the top screen stays flat");
            free_eyes(ui);
        }
    }
    gfxSetWide(ui->wide); /* before the target: it is made 800 or 400 px long. citro2d's coordinates stay 400x240 */
    ui->top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    ui->bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    ui->kept = C2D_TextBufNew(TEXT_GLYPHS);
    ui->buf = C2D_TextBufNew(TEXT_GLYPHS);
    ui->measure = C2D_TextBufNew(TEXT_MAX + 8);
    if (ui->top == NULL || ui->bottom == NULL) {
        *why = "render target creation failed";
    } else if (ui->kept == NULL || ui->buf == NULL || ui->measure == NULL) {
        *why = "text buffer allocation failed";
    }
    if ((*why)[0] != '\0') {
        fs_ui_exit(ui);
        return NULL;
    }
    /* The sprite atlas is cosmetic: without it the shapes are drawn plain and the header has no logo (logged once). Tex3ds packs
     * the sprites without padding and every one is drawn at scale 1 on whole pixels, so the filter is nearest: the same pixels,
     * and no bleed between neighbours. */
    ui->atlas = C2D_SpriteSheetLoadFromMem(ui_t3x, ui_t3x_size);
    if (ui->atlas != NULL && C2D_SpriteSheetCount(ui->atlas) < ATLAS_SPRITES) {
        C2D_SpriteSheetFree(ui->atlas);
        ui->atlas = NULL;
    }
    if (ui->atlas != NULL)
        C3D_TexSetFilter(C2D_SpriteSheetGetImage(ui->atlas, 0).tex, GPU_NEAREST, GPU_NEAREST);
    else
        fs_log("UI sprite atlas could not be loaded: shapes are drawn plain");
    hidSetRepeatParameters(15, 3);
    return ui;
}

void fs_ui_exit(fs_ui *ui)
{
    if (ui == NULL)
        return;
    /* The last frame may still be drawing with the sprite sheets and the font sheets. */
    gpu_idle();
    fs_ui_icons_free(ui);
    if (ui->atlas != NULL)
        C2D_SpriteSheetFree(ui->atlas);
    free_fonts(ui);
    if (ui->kept != NULL)
        C2D_TextBufDelete(ui->kept);
    if (ui->buf != NULL)
        C2D_TextBufDelete(ui->buf);
    if (ui->measure != NULL)
        C2D_TextBufDelete(ui->measure);
    free_eyes(ui);
    if (ui->top != NULL)
        C3D_RenderTargetDelete(ui->top);
    if (ui->bottom != NULL)
        C3D_RenderTargetDelete(ui->bottom);
    C2D_Fini();
    C3D_Fini();
    gfxSetWide(false); /* 3D off too: a text console may be opened after this (src/main.c) */
    gfxExit();
    free(ui);
}
