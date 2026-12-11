#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/ui_font.h"

/* ---- slots ---- */
static void test_slots(void)
{
    CHECK_EQ_INT(fs_ui_font_slot_px(-1), 0);
    CHECK_EQ_INT(fs_ui_font_slot_px(FS_UI_FONT_SLOTS), 0);
    for (int i = 1; i < FS_UI_FONT_SLOTS; i++)
        CHECK(fs_ui_font_slot_px(i) > fs_ui_font_slot_px(i - 1)); /* strictly growing */
    CHECK(fs_ui_font_slot_px(0) > 0);
}

static void test_slot_for_px(void)
{
    /* Every size src/ui.c draws with (8..15) lands on the baked size listed in the design (docs/superpowers/specs/2026-12-10-crisp-text-design.md). */
    static const int want_px[8] = { 8, 9, 10, 11, 12, 12, 14, 14 }; /* for 8, 9, 10, 11, 12, 13, 14, 15 */
    for (int px = 8; px <= 15; px++)
        CHECK_EQ_INT(fs_ui_font_slot_px(fs_ui_font_slot(px)), want_px[px - 8]);
    CHECK_EQ_INT(fs_ui_font_slot(1), 0);   /* clamps low */
    CHECK_EQ_INT(fs_ui_font_slot(99), FS_UI_FONT_SLOTS - 1); /* and high */
    for (int i = 0; i < FS_UI_FONT_SLOTS; i++)
        CHECK_EQ_INT(fs_ui_font_slot(fs_ui_font_slot_px(i)), i); /* a baked size maps to itself */
}

/* ---- fit ---- */
static void test_fit(void)
{
    const float w[3] = { 120.0f, 100.0f, 80.0f };
    CHECK_EQ_INT(fs_ui_font_fit(w, 3, 130.0f), 0);
    CHECK_EQ_INT(fs_ui_font_fit(w, 3, 120.0f), 0); /* equal fits */
    CHECK_EQ_INT(fs_ui_font_fit(w, 3, 119.9f), 1);
    CHECK_EQ_INT(fs_ui_font_fit(w, 3, 100.0f), 1);
    CHECK_EQ_INT(fs_ui_font_fit(w, 3, 80.0f), 2);
    CHECK_EQ_INT(fs_ui_font_fit(w, 3, 79.0f), -1);
    CHECK_EQ_INT(fs_ui_font_fit(w, 3, 0.0f), 0);   /* no limit */
    CHECK_EQ_INT(fs_ui_font_fit(w, 3, -5.0f), 0);
    CHECK_EQ_INT(fs_ui_font_fit(w, 0, 50.0f), -1); /* no candidates */
    CHECK_EQ_INT(fs_ui_font_fit(w, 0, 0.0f), -1);
    CHECK_EQ_INT(fs_ui_font_fit(w, 1, 119.0f), -1);
}

/* ---- utf8 ---- */
static void test_next(void)
{
    uint32_t cp = 7;
    CHECK_EQ_INT(fs_ui_utf8_next("", &cp), 0);
    CHECK_EQ_INT(cp, 0);
    CHECK_EQ_INT(fs_ui_utf8_next("A", &cp), 1);
    CHECK_EQ_INT(cp, 'A');
    CHECK_EQ_INT(fs_ui_utf8_next("\xC3\xB3", &cp), 2); /* ó */
    CHECK_EQ_INT(cp, 0xF3);
    CHECK_EQ_INT(fs_ui_utf8_next("\xC2\x80", &cp), 2); /* smallest 2-byte */
    CHECK_EQ_INT(cp, 0x80);
    CHECK_EQ_INT(fs_ui_utf8_next("\xE2\x80\xA6", &cp), 3); /* … */
    CHECK_EQ_INT(cp, 0x2026);
    CHECK_EQ_INT(fs_ui_utf8_next("\xE2\x86\x92", &cp), 3); /* → */
    CHECK_EQ_INT(cp, 0x2192);
    CHECK_EQ_INT(fs_ui_utf8_next("\xF0\x9F\x98\x80", &cp), 4);
    CHECK_EQ_INT(cp, 0x1F600);
    CHECK_EQ_INT(fs_ui_utf8_next("\xE3\x81\x82", &cp), 3); /* あ */
    CHECK_EQ_INT(cp, 0x3042);
    /* invalid: one byte, U+FFFD */
    CHECK_EQ_INT(fs_ui_utf8_next("\x80x", &cp), 1);
    CHECK_EQ_INT(cp, 0xFFFD);
    CHECK_EQ_INT(fs_ui_utf8_next("\xC1\xBF", &cp), 1); /* overlong lead */
    CHECK_EQ_INT(cp, 0xFFFD);
    CHECK_EQ_INT(fs_ui_utf8_next("\xF5\x80\x80\x80", &cp), 1);
    CHECK_EQ_INT(cp, 0xFFFD);
    CHECK_EQ_INT(fs_ui_utf8_next("\xC3", &cp), 1); /* truncated by the NUL */
    CHECK_EQ_INT(cp, 0xFFFD);
    CHECK_EQ_INT(fs_ui_utf8_next("\xE2\x80", &cp), 1);
    CHECK_EQ_INT(cp, 0xFFFD);
    CHECK_EQ_INT(fs_ui_utf8_next("\xC3\x28", &cp), 1); /* continuation expected */
    CHECK_EQ_INT(cp, 0xFFFD);
    CHECK_EQ_INT(fs_ui_utf8_next("\xE2\x80\x28", &cp), 1);
    CHECK_EQ_INT(cp, 0xFFFD);
    CHECK_EQ_INT(fs_ui_utf8_next("\xF0\x9F\x98\x28", &cp), 1);
    CHECK_EQ_INT(cp, 0xFFFD);
    CHECK_EQ_INT(fs_ui_utf8_next("\xC3\xC3", &cp), 1); /* a lead byte is not a continuation */
    CHECK_EQ_INT(cp, 0xFFFD);
    CHECK_EQ_INT(fs_ui_utf8_next("\xFF", &cp), 1);
    CHECK_EQ_INT(cp, 0xFFFD);
}

/* has() for the glyph tests: the font "has" ASCII letters, space and ó (U+F3). */
static int has_calls;
static bool has_latin(void *ctx, uint32_t cp)
{
    has_calls++;
    (void)ctx;
    return cp == ' ' || (cp >= 'a' && cp <= 'z') || cp == 0xF3;
}

static void test_has_all(void)
{
    has_calls = 0;
    CHECK(fs_ui_font_has_all("", has_latin, NULL));
    CHECK_EQ_INT(has_calls, 0);
    CHECK(fs_ui_font_has_all("hola cami\xC3\xB3n", has_latin, NULL));
    CHECK(!fs_ui_font_has_all("hola \xE3\x81\x82", has_latin, NULL)); /* あ */
    has_calls = 0;
    CHECK(!fs_ui_font_has_all("a\xE3\x81\x82zzzz", has_latin, NULL)); /* stops at the first missing one */
    CHECK_EQ_INT(has_calls, 2);
    CHECK(!fs_ui_font_has_all("abc\xFF", has_latin, NULL)); /* an invalid byte is U+FFFD: missing */
}

/* The glyph lookup answers the alternate index for a code point it lacks; mkbcfnt makes that the glyph of '?' (index 31 in
 * the baked fonts), so '?' itself must still count as present (it is always in the glyph list). */
static void test_glyph_present(void)
{
    CHECK(fs_ui_glyph_present('a', 40, 31));
    CHECK(!fs_ui_glyph_present(0x3042, 31, 31)); /* あ: the lookup gave the alternate glyph */
    CHECK(fs_ui_glyph_present('?', 31, 31));     /* the real '?' sits at the alternate index */
    CHECK(fs_ui_glyph_present(' ', 31, 31));
    CHECK(!fs_ui_glyph_present(0xFFFD, 31, 31));
    CHECK(!fs_ui_glyph_present(0x3F3F, 31, 31)); /* not just any code point whose low byte is '?' */
}

/* ---- ellipsize: every ASCII character is 1 wide, any other 2, "…" 3 ---- */
static float fake_width(void *ctx, const char *s)
{
    float w = 0;
    uint32_t cp;
    (void)ctx;
    for (size_t n; (n = fs_ui_utf8_next(s, &cp)) != 0; s += n)
        w += cp == 0x2026 ? 3.0f : cp < 0x80 ? 1.0f : 2.0f;
    return w;
}

static void test_ellipsize(void)
{
    char out[64];
    size_t n;
    /* "abcdefgh" at max 7: 4 letters + "…" = 7 */
    n = fs_ui_font_ellipsize("abcdefgh", out, sizeof(out), 7.0f, fake_width, NULL);
    CHECK_EQ_STR(out, "abcd\xE2\x80\xA6");
    CHECK_EQ_INT(n, 7);
    n = fs_ui_font_ellipsize("abcdefgh", out, sizeof(out), 6.9f, fake_width, NULL);
    CHECK_EQ_STR(out, "abc\xE2\x80\xA6");
    CHECK_EQ_INT(n, 6);
    n = fs_ui_font_ellipsize("abcdefgh", out, sizeof(out), 3.0f, fake_width, NULL); /* only the dots fit */
    CHECK_EQ_STR(out, "\xE2\x80\xA6");
    CHECK_EQ_INT(n, 3);
    n = fs_ui_font_ellipsize("abcdefgh", out, sizeof(out), 1.0f, fake_width, NULL); /* nothing fits: the dots anyway */
    CHECK_EQ_STR(out, "\xE2\x80\xA6");
    CHECK_EQ_INT(n, 3);
    n = fs_ui_font_ellipsize("abcdefgh", out, sizeof(out), 100.0f, fake_width, NULL); /* a string that already fits keeps all and gets the dots too */
    CHECK_EQ_STR(out, "abcdefgh\xE2\x80\xA6");
    CHECK_EQ_INT(n, 11);
    n = fs_ui_font_ellipsize("", out, sizeof(out), 10.0f, fake_width, NULL);
    CHECK_EQ_STR(out, "\xE2\x80\xA6");
    CHECK_EQ_INT(n, 3);
    /* multi-byte characters are never split: "ñañañ" (2+1+2+1+2 wide), max 8: "ña" (3) + "…" (3) = 6, "ñañ" = 5+3 = 8 */
    n = fs_ui_font_ellipsize("\xC3\xB1" "a\xC3\xB1" "a\xC3\xB1", out, sizeof(out), 8.0f, fake_width, NULL);
    CHECK_EQ_STR(out, "\xC3\xB1" "a\xC3\xB1\xE2\x80\xA6");
    CHECK_EQ_INT(n, 8); /* 2 + 1 + 2 + 3 bytes */
    n = fs_ui_font_ellipsize("\xC3\xB1" "a\xC3\xB1" "a\xC3\xB1", out, sizeof(out), 7.0f, fake_width, NULL);
    CHECK_EQ_STR(out, "\xC3\xB1" "a\xE2\x80\xA6");
    CHECK_EQ_INT(n, 6);
    /* a three-byte character at the end */
    n = fs_ui_font_ellipsize("ab\xE3\x81\x82\xE3\x81\x82", out, sizeof(out), 8.0f, fake_width, NULL); /* a b あ あ: 1+1+2+2 */
    CHECK_EQ_STR(out, "ab\xE3\x81\x82\xE2\x80\xA6");
    CHECK_EQ_INT(n, 8); /* 2 + 3 + 3 bytes */
}

static void test_ellipsize_small_buffer(void)
{
    char out[8];
    size_t n = fs_ui_font_ellipsize("abcdefghij", out, sizeof(out), 100.0f, fake_width, NULL);
    /* cap 8: at most 4 bytes of text + the 3-byte dots + NUL */
    CHECK_EQ_STR(out, "abcd\xE2\x80\xA6");
    CHECK_EQ_INT(n, 7);
    char out4[4];
    n = fs_ui_font_ellipsize("abcdefghij", out4, sizeof(out4), 100.0f, fake_width, NULL);
    CHECK_EQ_STR(out4, "\xE2\x80\xA6");
    CHECK_EQ_INT(n, 3);
}

static int width_calls;
static float counting_width(void *ctx, const char *s)
{
    width_calls++;
    return fake_width(ctx, s);
}

static void test_ellipsize_is_logarithmic(void)
{
    char out[256], text[201];
    memset(text, 'a', 200);
    text[200] = '\0';
    width_calls = 0;
    fs_ui_font_ellipsize(text, out, sizeof(out), 100.0f, counting_width, NULL);
    CHECK_EQ_INT(strlen(out), 97 + 3);
    CHECK(width_calls <= 9);
}

/* The sizes baked by the Makefile (FONT_PX) are the ones the table lists. */
static void test_makefile_agrees(void)
{
    char line[512], want[128] = "FONT_PX\t\t:=\t";
    FILE *f = fopen("Makefile", "r");
    size_t used = strlen(want);
    CHECK(f != NULL);
    if (f == NULL)
        return;
    for (int i = 0; i < FS_UI_FONT_SLOTS; i++)
        used += (size_t)snprintf(want + used, sizeof(want) - used, i ? " %d" : "%d", fs_ui_font_slot_px(i));
    int found = 0;
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "FONT_PX", 7) == 0) {
            found++;
            line[strcspn(line, "\n")] = '\0';
            CHECK_EQ_STR(line, want);
        }
    }
    CHECK_EQ_INT(found, 1);
    fclose(f);
}

int main(void)
{
    test_slots();
    test_slot_for_px();
    test_fit();
    test_next();
    test_has_all();
    test_glyph_present();
    test_ellipsize();
    test_ellipsize_small_buffer();
    test_ellipsize_is_logarithmic();
    test_makefile_agrees();
    return CHECK_DONE();
}
