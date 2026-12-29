#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/ui_font.h"

/* ---- slots ---- */
static void test_slots(void)
{
    CHECK_EQ_INT(fs_ui_font_nslots(false), 8);
    CHECK_EQ_INT(fs_ui_font_nslots(true), 6);
    for (int w = 0; w < 2; w++) {
        int n = fs_ui_font_nslots(w == 1);
        CHECK(n <= FS_UI_FONT_SLOTS);
        CHECK_EQ_INT(fs_ui_font_slot_px(w == 1, -1), 0);
        CHECK_EQ_INT(fs_ui_font_slot_px(w == 1, n), 0);
        CHECK_EQ_INT(fs_ui_font_file_px(w == 1, -1), 0);
        CHECK_EQ_INT(fs_ui_font_file_px(w == 1, n), 0);
        for (int i = 1; i < n; i++)
            CHECK(fs_ui_font_slot_px(w == 1, i) > fs_ui_font_slot_px(w == 1, i - 1)); /* strictly growing */
    }
    /* a wide font is baked at twice the size it is drawn at, a normal one at that size */
    CHECK_EQ_INT(fs_ui_font_slot_px(false, 1), 9);
    CHECK_EQ_INT(fs_ui_font_file_px(false, 1), 9);
    CHECK_EQ_INT(fs_ui_font_slot_px(true, 1), 9);
    CHECK_EQ_INT(fs_ui_font_file_px(true, 1), 18);
}

static void test_slot_for_px(void)
{
    /* docs/superpowers/specs/2026-12-29-wide-text-design.md: the sizes src/ui.c asks for, 8..15, and up to 17 on the bottom screen */
    static const int normal[10] = { 8, 9, 10, 11, 12, 13, 14, 14, 16, 16 }; /* for 8 .. 17 */
    static const int wide[10] = { 8, 9, 10, 11, 12, 12, 14, 14, 14, 14 };
    for (int px = 8; px <= 17; px++) {
        CHECK_EQ_INT(fs_ui_font_slot_px(false, fs_ui_font_slot(false, px)), normal[px - 8]);
        CHECK_EQ_INT(fs_ui_font_slot_px(true, fs_ui_font_slot(true, px)), wide[px - 8]);
    }
    CHECK_EQ_INT(fs_ui_font_slot(false, 1), 0);   /* clamps low */
    CHECK_EQ_INT(fs_ui_font_slot(false, 99), 7);  /* and high */
    CHECK_EQ_INT(fs_ui_font_slot(true, 1), 0);
    CHECK_EQ_INT(fs_ui_font_slot(true, 99), 5);
}

/* ---- the 800 px mode ---- */
static void test_wide_ok(void)
{
    /* CFG_SystemModel: 0 O3DS, 1 O3DSXL, 2 N3DS, 3 Old 2DS, 4 N3DSXL, 5 N2DSXL */
    static const bool want[6] = { true, true, true, false, true, true };
    for (int m = 0; m < 6; m++)
        CHECK(fs_ui_wide_ok(true, m) == want[m]);
    CHECK(!fs_ui_wide_ok(true, 6)); /* an unknown model: the mode every console has */
    CHECK(!fs_ui_wide_ok(true, -1));
    CHECK(!fs_ui_wide_ok(false, 0)); /* the model could not be read */
}

static void test_top(void)
{
    /* a whole-pixel baseline: the line's top is rounded to a whole pixel */
    CHECK(fs_ui_font_top(20.0f, 12.0f, 0.9f, 10.0f) == 13.0f); /* 13.1 */
    CHECK(fs_ui_font_top(20.0f, 13.0f, 0.9f, 10.0f) == 13.0f); /* 12.6 */
    /* a baseline 10.5 px down (21 rows of a doubled font): the baseline, not the top, lands on a whole pixel */
    CHECK(fs_ui_font_top(20.0f, 12.0f, 0.9f, 10.5f) == 13.5f); /* 13.1 + 10.5 = 23.6 -> 24 */
    CHECK(fs_ui_font_top(20.0f, 13.0f, 0.9f, 10.5f) == 12.5f); /* 12.6 + 10.5 = 23.1 -> 23 */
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

/* The sizes baked by the Makefile (FONT_PX) are exactly the files the two tables ask for. */
static void test_makefile_agrees(void)
{
    bool want[64] = { false }, got[64] = { false };
    char line[512];
    FILE *f = fopen("Makefile", "r");
    CHECK(f != NULL);
    if (f == NULL)
        return;
    for (int w = 0; w < 2; w++)
        for (int i = 0; i < fs_ui_font_nslots(w == 1); i++)
            want[fs_ui_font_file_px(w == 1, i)] = true;
    int found = 0;
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "FONT_PX", 7) != 0)
            continue;
        found++;
        for (char *t = strtok(line + 7, " \t:=\n"); t != NULL; t = strtok(NULL, " \t:=\n")) {
            int px = atoi(t);
            CHECK(px > 0 && px < 64);
            if (px > 0 && px < 64)
                got[px] = true;
        }
    }
    CHECK_EQ_INT(found, 1);
    for (int px = 0; px < 64; px++)
        CHECK_EQ_INT(got[px], want[px]);
    fclose(f);
}

int main(void)
{
    test_slots();
    test_slot_for_px();
    test_wide_ok();
    test_top();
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
