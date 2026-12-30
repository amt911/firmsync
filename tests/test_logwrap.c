#include <math.h>
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/logwrap.h"

/* Fake font: 6 px per character (UTF-8 continuation bytes are free). */
static float px6(void *ctx, const char *s, size_t len)
{
    float w = 0;
    (void)ctx;
    for (size_t i = 0; i < len; i++)
        if (((unsigned char)s[i] & 0xC0) != 0x80)
            w += 6.0f;
    return w;
}

static fs_wrap_row R[FS_WRAP_MAX_ROWS];

static int wrap(const char *const *lines, int n, float maxw, float indent)
{
    fs_wrap_cfg c = {maxw, indent, px6, NULL, false};
    return fs_wrap_lines(lines, n, &c, R);
}

/* Checks that row i of line `s` is exactly `expect`. */
static void row_is(const char *s, int i, const char *expect, int cont)
{
    char b[64];
    int len = R[i].len;
    CHECK_EQ_INT(R[i].kind, FS_WRAP_TEXT);
    snprintf(b, sizeof(b), "%.*s", len, s + R[i].off);
    CHECK_EQ_STR(b, expect);
    CHECK_EQ_INT(R[i].cont, cont);
}

/* Counting fake (6 px per character): how often the UI would measure. */
static int calls;
static float px6_count(void *ctx, const char *s, size_t len)
{
    calls++;
    return px6(ctx, s, len);
}

static float px0(void *ctx, const char *s, size_t len)
{
    (void)ctx;
    (void)s;
    (void)len;
    return 0.0f;
}

static float pxnan(void *ctx, const char *s, size_t len)
{
    (void)ctx;
    (void)s;
    (void)len;
    return NAN;
}

/* Each line is wrapped (measured) once, not once to count and again to emit (review, 2026-12-10: up to 3 passes, a visible
 * stall on an old 3DS). The measure calls of the whole list equal the sum over its lines wrapped one by one. */
static void test_measured_once(void)
{
    /* a one-character line costs exactly one measure (binary search over 1 character): 4 lines, 4 measures */
    fs_wrap_cfg c = {60, 12, px6_count, NULL, false};
    const char *x[] = {"a", "b", "c", "d"};
    calls = 0;
    CHECK_EQ_INT(fs_wrap_lines(x, 4, &c, R), 4);
    CHECK_EQ_INT(calls, 4);
    /* over the total cap: the kept lines plus the one that did not fit, each once */
    static char one[300][2];
    const char *m[300];
    for (int i = 0; i < 300; i++) {
        one[i][0] = 'x';
        one[i][1] = '\0';
        m[i] = one[i];
    }
    calls = 0;
    CHECK_EQ_INT(fs_wrap_lines(m, 300, &c, R), FS_WRAP_MAX_ROWS);
    CHECK_EQ_INT(calls, FS_WRAP_MAX_ROWS); /* 256 lines wrapped once each: 255 kept, the 256th dropped so its row holds the marker */
}

/* Degenerate measures still end: zero width takes the whole line; NaN never "fits", so one character per row up to the cap. */
static void test_odd_measures(void)
{
    const char *l[] = {"aaaa bbbb cccc dddd eeee ffff gggg hhhh"}; /* 39 characters */
    fs_wrap_cfg z = {60, 12, px0, NULL, false};
    CHECK_EQ_INT(fs_wrap_lines(l, 1, &z, R), 1);
    row_is(l[0], 0, "aaaa bbbb cccc dddd eeee ffff gggg hhhh", 0);
    fs_wrap_cfg n = {60, 12, pxnan, NULL, false};
    CHECK_EQ_INT(fs_wrap_lines(l, 1, &n, R), FS_WRAP_LINE_ROWS);
    row_is(l[0], 0, "a", 0);
    row_is(l[0], 1, "a", 1);
    CHECK_EQ_INT(R[FS_WRAP_LINE_ROWS - 1].kind, FS_WRAP_CUT_REST);
}

/* The row ends exactly on a space (s[e] == ' '), and leading spaces of a first row are kept as written. */
static void test_space_at_edge(void)
{
    const char *l[] = {"aaaaaaaaaa bbb"}; /* 10 characters = 60 px, then the space */
    CHECK_EQ_INT(wrap(l, 1, 60, 12), 2);
    row_is(l[0], 0, "aaaaaaaaaa", 0);
    row_is(l[0], 1, "bbb", 1);
    const char *s[] = {"   abc"};
    CHECK_EQ_INT(wrap(s, 1, 60, 12), 1);
    row_is(s[0], 0, "   abc", 0);
}

static void test_short_and_exact(void)
{
    const char *l[] = {"hello"};
    CHECK_EQ_INT(wrap(l, 1, 60, 12), 1);
    row_is(l[0], 0, "hello", 0);
    const char *x[] = {"0123456789"}; /* 10 chars * 6 = 60 = maxw: fits */
    CHECK_EQ_INT(wrap(x, 1, 60, 12), 1);
    row_is(x[0], 0, "0123456789", 0);
    const char *y[] = {"0123456789a"}; /* one more: breaks, no space */
    CHECK_EQ_INT(wrap(y, 1, 60, 12), 2);
    row_is(y[0], 0, "0123456789", 0);
    row_is(y[0], 1, "a", 1);
}

static void test_wrap_at_space(void)
{
    const char *l[] = {"aaaa bbbb cccc"}; /* maxw 10 chars; cont rows 8 chars */
    CHECK_EQ_INT(wrap(l, 1, 60, 12), 2);
    row_is(l[0], 0, "aaaa bbbb", 0);
    row_is(l[0], 1, "cccc", 1);
    const char *g[] = {"aaaa    bbbbbbbbbb"}; /* a run of spaces at the break is dropped */
    CHECK_EQ_INT(wrap(g, 1, 60, 12), 3);
    row_is(g[0], 0, "aaaa", 0);
    row_is(g[0], 1, "bbbbbbbb", 1);
    row_is(g[0], 2, "bb", 1);
}

static void test_continuation_indent(void)
{
    const char *l[] = {"aaaaaaaaaabbbbbbbbbbcccccccccc"}; /* 30 chars: 10, then 8 per row */
    CHECK_EQ_INT(wrap(l, 1, 60, 12), 4);
    row_is(l[0], 0, "aaaaaaaaaa", 0);
    row_is(l[0], 1, "bbbbbbbb", 1);
    row_is(l[0], 2, "bbcccccc", 1);
    row_is(l[0], 3, "cccc", 1);
    CHECK_EQ_INT(R[1].off, 10);
    CHECK_EQ_INT(R[2].off, 18);
}

static void test_utf8_boundary(void)
{
    /* "ñ" is 2 bytes, "…" is 3: a hard break must never fall inside them. */
    const char *a[] = {"\xC3\xB1\xC3\xB1\xC3\xB1\xC3\xB1\xC3\xB1\xC3\xB1\xC3\xB1\xC3\xB1\xC3\xB1\xC3\xB1\xC3\xB1"};
    CHECK_EQ_INT(wrap(a, 1, 60, 12), 2); /* 11 chars: 10 + 1 */
    CHECK_EQ_INT(R[0].len, 20);
    CHECK_EQ_INT(R[1].off, 20);
    CHECK_EQ_INT(R[1].len, 2);
    const char *b[] = {"\xE2\x80\xA6\xE2\x80\xA6\xE2\x80\xA6\xE2\x80\xA6\xE2\x80\xA6\xE2\x80\xA6\xE2\x80\xA6\xE2\x80\xA6\xE2\x80\xA6\xE2\x80\xA6\xE2\x80\xA6\xE2\x80\xA6"};
    CHECK_EQ_INT(wrap(b, 1, 60, 12), 2); /* 12 chars: 10 + 2 */
    CHECK_EQ_INT(R[0].len, 30);
    CHECK_EQ_INT(R[1].off, 30);
    CHECK_EQ_INT(R[1].len, 6);
    /* A narrower row than one character still makes progress: one character per row. */
    const char *c[] = {"\xC3\xB1\xC3\xB1"};
    CHECK_EQ_INT(wrap(c, 1, 3, 0), 2);
    CHECK_EQ_INT(R[0].len, 2);
    CHECK_EQ_INT(R[1].off, 2);
}

static void test_empty_and_args(void)
{
    const char *l[] = {"", "x"};
    CHECK_EQ_INT(wrap(l, 2, 60, 12), 2);
    CHECK_EQ_INT(R[0].kind, FS_WRAP_TEXT);
    CHECK_EQ_INT(R[0].line, 0);
    CHECK_EQ_INT(R[0].len, 0);
    CHECK_EQ_INT(R[1].line, 1);
    CHECK_EQ_INT(wrap(l, 0, 60, 12), 0);
    CHECK_EQ_INT(fs_wrap_lines(NULL, 1, &(fs_wrap_cfg){60, 12, px6, NULL, false}, R), 0);
    CHECK_EQ_INT(fs_wrap_lines(l, 1, NULL, R), 0);
    CHECK_EQ_INT(fs_wrap_lines(l, 1, &(fs_wrap_cfg){60, 12, NULL, NULL, false}, R), 0);
    CHECK_EQ_INT(fs_wrap_lines(l, 1, &(fs_wrap_cfg){60, 12, px6, NULL, false}, NULL), 0);
    const char *sp[] = {"          "}; /* only spaces: one empty row, no loop */
    CHECK_EQ_INT(wrap(sp, 1, 60, 12), 1);
    CHECK_EQ_INT(R[0].len, 0);
    const char *tr[] = {"aaaaaaaaaa  "}; /* trailing spaces after a full row */
    CHECK_EQ_INT(wrap(tr, 1, 60, 12), 1);
    CHECK_EQ_INT(R[0].len, 10);
}

static void test_line_cap(void)
{
    char big[200];
    memset(big, 'z', sizeof(big) - 1);
    big[sizeof(big) - 1] = '\0'; /* 199 chars, 10 per row: far more than 15 rows */
    const char *l[] = {big};
    CHECK_EQ_INT(wrap(l, 1, 60, 0), FS_WRAP_LINE_ROWS);
    CHECK_EQ_INT(R[FS_WRAP_LINE_ROWS - 2].kind, FS_WRAP_TEXT);
    CHECK_EQ_INT(R[FS_WRAP_LINE_ROWS - 1].kind, FS_WRAP_CUT_REST);
    CHECK_EQ_INT(R[FS_WRAP_LINE_ROWS - 1].line, 0);
    /* Exactly FS_WRAP_LINE_ROWS - 1 rows of text: nothing cut, no marker. */
    memset(big, 'z', 150);
    big[150] = '\0';
    CHECK_EQ_INT(wrap(l, 1, 60, 0), FS_WRAP_LINE_ROWS - 1);
    CHECK_EQ_INT(R[FS_WRAP_LINE_ROWS - 2].kind, FS_WRAP_TEXT);
}

static void test_total_cap(void)
{
    /* 40 lines of 150 chars: 15 rows each = 600 rows > 256: the oldest are dropped whole. */
    static char store[40][151];
    const char *l[40];
    for (int i = 0; i < 40; i++) {
        memset(store[i], 'a', 150);
        store[i][150] = '\0';
        l[i] = store[i];
    }
    int n = wrap(l, 40, 60, 0);
    /* 255 rows of room = 17 lines of 15 rows, plus the marker. */
    CHECK_EQ_INT(n, 1 + 17 * 15);
    CHECK_EQ_INT(R[0].kind, FS_WRAP_CUT_OLDER);
    CHECK_EQ_INT(R[1].line, 23);
    CHECK_EQ_INT(R[n - 1].line, 39);
    /* All fit: no marker. */
    CHECK_EQ_INT(wrap(l + 30, 10, 60, 0), 150);
    CHECK_EQ_INT(R[0].kind, FS_WRAP_TEXT);
    /* Many short lines: 300 one-row lines keep the newest 255 and the marker. */
    static char one[300][2];
    const char *m[300];
    for (int i = 0; i < 300; i++) {
        one[i][0] = 'x';
        one[i][1] = '\0';
        m[i] = one[i];
    }
    n = wrap(m, 300, 60, 0);
    CHECK_EQ_INT(n, FS_WRAP_MAX_ROWS);
    CHECK_EQ_INT(R[0].kind, FS_WRAP_CUT_OLDER);
    CHECK_EQ_INT(R[1].line, 300 - 255);
    CHECK_EQ_INT(R[n - 1].line, 299);
    /* Exactly 256 one-row lines fit with no marker. */
    n = wrap(m, 256, 60, 0);
    CHECK_EQ_INT(n, 256);
    CHECK_EQ_INT(R[0].kind, FS_WRAP_TEXT);
}

static void test_window(void)
{
    const char *l[] = {"aaaaaaaaaabbbb", "c", "d"}; /* rows: 0:a 0:b 1:c 2:d */
    int lo = -1, hi = -1;
    CHECK_EQ_INT(wrap(l, 3, 60, 0), 4);
    CHECK(fs_wrap_window_lines(R, 4, 0, 2, &lo, &hi));
    CHECK_EQ_INT(lo, 0);
    CHECK_EQ_INT(hi, 0);
    CHECK(fs_wrap_window_lines(R, 4, 1, 14, &lo, &hi));
    CHECK_EQ_INT(lo, 0);
    CHECK_EQ_INT(hi, 2);
    CHECK(fs_wrap_window_lines(R, 4, 3, 1, &lo, &hi));
    CHECK_EQ_INT(lo, 2);
    CHECK_EQ_INT(hi, 2);
    CHECK(!fs_wrap_window_lines(R, 4, 4, 3, &lo, &hi));
    CHECK(!fs_wrap_window_lines(R, 4, 0, 0, &lo, &hi));
    CHECK(!fs_wrap_window_lines(NULL, 4, 0, 3, &lo, &hi));
    /* The "older cut" marker belongs to no line. */
    R[0] = (fs_wrap_row){FS_WRAP_CUT_OLDER, -1, 0, 0, false};
    R[1] = (fs_wrap_row){FS_WRAP_TEXT, 7, 0, 1, false};
    CHECK(fs_wrap_window_lines(R, 2, 0, 2, &lo, &hi));
    CHECK_EQ_INT(lo, 7);
    CHECK(!fs_wrap_window_lines(R, 2, 0, 1, &lo, &hi));
}

/* The notes page keeps the beginning: what does not fit is dropped from the end, and said. */
static void test_keep_first(void)
{
    const char *many[300];
    for (int i = 0; i < 300; i++)
        many[i] = "x";
    fs_wrap_cfg c = {60, 12, px6, NULL, true};
    CHECK_EQ_INT(fs_wrap_lines(many, 300, &c, R), FS_WRAP_MAX_ROWS);
    CHECK_EQ_INT(R[0].line, 0);
    CHECK_EQ_INT(R[FS_WRAP_MAX_ROWS - 2].line, FS_WRAP_MAX_ROWS - 2);
    CHECK_EQ_INT(R[FS_WRAP_MAX_ROWS - 1].kind, FS_WRAP_CUT_NEWER);
    CHECK_EQ_INT(R[FS_WRAP_MAX_ROWS - 1].line, -1);
    /* exactly full: all of it, no marker */
    CHECK_EQ_INT(fs_wrap_lines(many, FS_WRAP_MAX_ROWS, &c, R), FS_WRAP_MAX_ROWS);
    CHECK_EQ_INT(R[FS_WRAP_MAX_ROWS - 1].kind, FS_WRAP_TEXT);
    /* a last line of two rows with one row left: dropped whole */
    many[FS_WRAP_MAX_ROWS - 1] = "aaaaaaaa bbbbbbbb";
    CHECK_EQ_INT(fs_wrap_lines(many, FS_WRAP_MAX_ROWS, &c, R), FS_WRAP_MAX_ROWS);
    CHECK_EQ_INT(R[FS_WRAP_MAX_ROWS - 2].line, FS_WRAP_MAX_ROWS - 2);
    CHECK_EQ_INT(R[FS_WRAP_MAX_ROWS - 1].kind, FS_WRAP_CUT_NEWER);
    /* the line before the one that does not fit takes the last two rows: it goes too, to leave room for the marker */
    many[FS_WRAP_MAX_ROWS - 2] = "aaaaaaaa bbbbbbbb";
    CHECK_EQ_INT(fs_wrap_lines(many, FS_WRAP_MAX_ROWS, &c, R), FS_WRAP_MAX_ROWS - 1);
    CHECK_EQ_INT(R[FS_WRAP_MAX_ROWS - 3].line, FS_WRAP_MAX_ROWS - 3);
    CHECK_EQ_INT(R[FS_WRAP_MAX_ROWS - 2].kind, FS_WRAP_CUT_NEWER);
    const char *two[2] = {"a", "b"};
    CHECK_EQ_INT(fs_wrap_lines(two, 2, &c, R), 2);
    CHECK_EQ_INT(R[1].line, 1);
}

int main(void)
{
    test_short_and_exact();
    test_wrap_at_space();
    test_continuation_indent();
    test_utf8_boundary();
    test_empty_and_args();
    test_line_cap();
    test_total_cap();
    test_window();
    test_measured_once();
    test_odd_measures();
    test_space_at_edge();
    test_keep_first();
    return CHECK_DONE();
}
