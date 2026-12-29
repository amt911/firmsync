#include "core/ui_font.h"

#include "core/shape.h"

#include <string.h>

/* Em sizes the text is drawn at, from the smallest: one texel per pixel, and the 800 px mode's (baked at twice the size). */
static const int NORMAL_PX[FS_UI_FONT_SLOTS] = { 8, 9, 10, 11, 12, 13, 14, 16 };
static const int WIDE_PX[] = { 8, 9, 10, 11, 12, 14 };

int fs_ui_font_nslots(bool wide)
{
    return wide ? (int)(sizeof(WIDE_PX) / sizeof(WIDE_PX[0])) : FS_UI_FONT_SLOTS;
}

int fs_ui_font_slot_px(bool wide, int slot)
{
    if (slot < 0 || slot >= fs_ui_font_nslots(wide))
        return 0;
    return wide ? WIDE_PX[slot] : NORMAL_PX[slot];
}

int fs_ui_font_file_px(bool wide, int slot)
{
    return fs_ui_font_slot_px(wide, slot) * (wide ? 2 : 1);
}

int fs_ui_font_slot(bool wide, int px)
{
    int best = 0, bestd = 1 << 30;
    for (int i = 0; i < fs_ui_font_nslots(wide); i++) {
        int have = fs_ui_font_slot_px(wide, i), d = px > have ? px - have : have - px;
        if (d < bestd) { /* strict: a tie keeps the smaller slot */
            bestd = d;
            best = i;
        }
    }
    return best;
}

bool fs_ui_wide_ok(bool known, int model)
{
    return known && model >= 0 && model <= 5 && model != 3;
}

float fs_ui_font_top(float y, float h, float lift, float base)
{
    return fs_shape_snap(y - h / 2.0f - lift + base) - base;
}

int fs_ui_font_fit(const float *widths, int n, float maxw)
{
    if (n <= 0)
        return -1;
    if (maxw <= 0.0f)
        return 0;
    for (int i = 0; i < n; i++)
        if (widths[i] <= maxw)
            return i;
    return -1;
}

size_t fs_ui_utf8_next(const char *s, uint32_t *cp)
{
    unsigned char c = (unsigned char)s[0];
    size_t len;
    uint32_t v;
    if (c == 0) {
        *cp = 0;
        return 0;
    }
    if (c < 0x80) {
        *cp = c;
        return 1;
    }
    if (c >= 0xC2 && c < 0xE0) {
        len = 2;
        v = c & 0x1Fu;
    } else if (c >= 0xE0 && c < 0xF0) {
        len = 3;
        v = c & 0x0Fu;
    } else if (c >= 0xF0 && c < 0xF5) {
        len = 4;
        v = c & 0x07u;
    } else {
        *cp = 0xFFFD;
        return 1;
    }
    for (size_t k = 1; k < len; k++) {
        unsigned char b = (unsigned char)s[k];
        if ((b & 0xC0) != 0x80) { /* a NUL ends it too: truncated */
            *cp = 0xFFFD;
            return 1;
        }
        v = (v << 6) | (b & 0x3Fu);
    }
    *cp = v;
    return len;
}

bool fs_ui_font_has_all(const char *s, bool (*has)(void *ctx, uint32_t cp), void *ctx)
{
    uint32_t cp;
    for (size_t n; (n = fs_ui_utf8_next(s, &cp)) != 0; s += n)
        if (!has(ctx, cp))
            return false;
    return true;
}

bool fs_ui_glyph_present(uint32_t cp, uint32_t index, uint32_t alter)
{
    return cp == ' ' || cp == '?' || index != alter;
}

/* Byte offset of the k-th character of s (the length when s has fewer). */
static size_t char_offset(const char *s, size_t k)
{
    size_t off = 0;
    uint32_t cp;
    while (k > 0) {
        size_t n = fs_ui_utf8_next(s + off, &cp);
        if (n == 0)
            break;
        off += n;
        k--;
    }
    return off;
}

size_t fs_ui_font_ellipsize(const char *s, char *out, size_t cap, float maxw, fs_ui_width_fn width, void *ctx)
{
    static const char DOTS[] = "\xE2\x80\xA6";
    size_t nchars = 0, lo, hi;
    uint32_t cp;
    for (size_t off = 0, n; (n = fs_ui_utf8_next(s + off, &cp)) != 0; off += n)
        nchars++;
    lo = 0; /* characters kept; 0 is accepted without measuring */
    hi = nchars;
    while (lo < hi) {
        size_t mid = (lo + hi + 1) / 2, keep = char_offset(s, mid);
        if (keep + sizeof(DOTS) > cap) { /* would not fit the buffer */
            hi = mid - 1;
            continue;
        }
        memcpy(out, s, keep);
        memcpy(out + keep, DOTS, sizeof(DOTS));
        if (width(ctx, out) <= maxw)
            lo = mid;
        else
            hi = mid - 1;
    }
    size_t keep = char_offset(s, lo);
    memcpy(out, s, keep);
    memcpy(out + keep, DOTS, sizeof(DOTS));
    return keep + sizeof(DOTS) - 1;
}
