#include <string.h>

#include "check.h"
#include "core/perf.h"

static void test_line_names_the_longest_gap(void)
{
    fs_perf p;
    char b[200];
    fs_perf_begin(&p, 1000, "start");
    fs_perf_step(&p, "Luma3DS");
    fs_perf_frame(&p, 1016);
    fs_perf_frame(&p, 1350);
    fs_perf_step(&p, "GodMode9");
    fs_perf_frame(&p, 1366);
    fs_perf_line(&p, 1400, "check", 14, 2, 1900, b, sizeof b);
    CHECK_EQ_STR(b, "perf check: 400 ms, 14 requests, 2 connections (1900 ms connecting), 3 frames, longest gap 334 ms at Luma3DS");
}

static void test_the_end_is_the_last_gap(void)
{
    fs_perf p;
    char b[200];
    fs_perf_begin(&p, 0, "start");
    fs_perf_line(&p, 500, "launch check", 1, 1, 300, b, sizeof b);
    CHECK_EQ_STR(b, "perf launch check: 500 ms, 1 requests, 1 connections (300 ms connecting), 0 frames, longest gap 500 ms at start");
}

static void test_a_later_smaller_gap_does_not_replace_the_longest(void)
{
    fs_perf p;
    fs_perf_begin(&p, 0, "a");
    fs_perf_frame(&p, 100);
    fs_perf_step(&p, "b");
    fs_perf_frame(&p, 200); /* equal: the first one stays */
    fs_perf_frame(&p, 250);
    CHECK_EQ_INT(p.max_gap_ms, 100);
    CHECK_EQ_STR(p.at, "a");
}

static void test_clock_going_back_is_no_gap(void)
{
    fs_perf p;
    fs_perf_begin(&p, 1000, "a");
    fs_perf_frame(&p, 900);
    CHECK_EQ_INT(p.max_gap_ms, 0);
    CHECK_EQ_INT(p.frames, 1);
    fs_perf_frame(&p, 930); /* counted from the new time */
    CHECK_EQ_INT(p.max_gap_ms, 30);
    char b[200];
    fs_perf_line(&p, 940, "x", 0, 0, 0, b, sizeof b); /* ends before it began: 0 ms, not a huge number */
    CHECK_EQ_STR(b, "perf x: 0 ms, 0 requests, 0 connections (0 ms connecting), 2 frames, longest gap 30 ms at a");
}

static void test_long_names_and_small_buffers(void)
{
    fs_perf p;
    char name[101], b[10];
    memset(name, 'n', 100);
    name[100] = '\0';
    fs_perf_begin(&p, 0, name);
    CHECK_EQ_INT(strlen(p.step), sizeof(p.step) - 1);
    fs_perf_step(&p, NULL);
    CHECK_EQ_STR(p.step, "");
    memset(b, 'x', sizeof b);
    fs_perf_line(&p, 5, "check", 0, 0, 0, b, sizeof b);
    CHECK_EQ_STR(b, "perf chec");
}

static void test_transfer_line(void)
{
    char b[200];
    fs_perf_transfer_line(3 * 1024 * 1024, 2000, 400, 21, 32768, b, sizeof b);
    CHECK_EQ_STR(b, "perf download: 3072 KiB in 2000 ms (1536 KiB/s), 400 ms storing it, 21 screen ticks, socket buffer 32768");
    fs_perf_transfer_line(1024, 0, 0, 0, -1, b, sizeof b); /* no time measured: no division by zero */
    CHECK_EQ_STR(b, "perf download: 1 KiB in 0 ms (0 KiB/s), 0 ms storing it, 0 screen ticks, socket buffer -1");
    fs_perf_transfer_line(5000000000ULL, 1000000, 1, 2, 3, b, sizeof b); /* over 4 GiB */
    CHECK_EQ_STR(b, "perf download: 4882812 KiB in 1000000 ms (4882 KiB/s), 1 ms storing it, 2 screen ticks, socket buffer 3");
}

static void test_redraw_due(void)
{
    /* a quick frame (5 ms): 30 a second */
    CHECK(!fs_perf_redraw_due(1032, 0, 1000, 1005, 5));
    CHECK(fs_perf_redraw_due(1033, 0, 1000, 1005, 5));
    /* a slow one (45 ms): as long again for the work */
    CHECK(!fs_perf_redraw_due(1045, 0, 1000, 1045, 45));
    CHECK(!fs_perf_redraw_due(1089, 0, 1000, 1045, 45));
    CHECK(fs_perf_redraw_due(1090, 0, 1000, 1045, 45));
    /* just after a move: always, for 300 ms */
    CHECK(fs_perf_redraw_due(1045, 746, 1000, 1045, 45));
    CHECK(!fs_perf_redraw_due(1045, 745, 1000, 1045, 45));
}

int main(void)
{
    test_redraw_due();
    test_transfer_line();
    test_line_names_the_longest_gap();
    test_the_end_is_the_last_gap();
    test_a_later_smaller_gap_does_not_replace_the_longest();
    test_clock_going_back_is_no_gap();
    test_long_names_and_small_buffers();
    return CHECK_DONE();
}
