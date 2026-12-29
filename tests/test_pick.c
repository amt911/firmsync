/* core/pick.c: the several-files picker's list and the set of candidates. */
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/pick.h"

static fs_pick_state st;

static void test_set(void)
{
    static fs_pick_set set;
    memset(&set, 0, sizeof(set));
    fs_asset_choices c;
    memset(&c, 0, sizeof(c));
    snprintf(c.items[0].name, sizeof(c.items[0].name), "ftpd.cia");
    c.items[0].size = 100;
    c.items[0].has_size = true;
    snprintf(c.items[1].name, sizeof(c.items[1].name), "ftpd-classic.cia");
    c.n = 2;
    c.more = true;
    CHECK_EQ_INT(fs_pick_set_add(&set, FS_CHOICE_CIA, &c), 0);
    CHECK_EQ_INT(set.n, 2);
    CHECK_EQ_INT(set.items[0].kind, FS_CHOICE_CIA);
    CHECK_EQ_STR(set.items[1].name, "ftpd-classic.cia");
    CHECK_EQ_INT(set.items[0].size, 100);
    CHECK(set.items[0].has_size && !set.items[1].has_size);
    CHECK(set.more); /* a list that was cut says so */
    /* a second list is appended */
    c.n = 1;
    c.more = false;
    CHECK_EQ_INT(fs_pick_set_add(&set, FS_CHOICE_3DSX, &c), 0);
    CHECK_EQ_INT(set.n, 3);
    CHECK_EQ_INT(set.items[2].kind, FS_CHOICE_3DSX);
    /* not all fit: what fits is added, the rest is counted and `more` says so */
    set.n = FS_PICK_MAX_ITEMS - 1;
    set.more = false;
    c.n = 3;
    c.more = false;
    snprintf(c.items[2].name, sizeof(c.items[2].name), "third.zip");
    CHECK_EQ_INT(fs_pick_set_add(&set, FS_CHOICE_ZIP, &c), 2);
    CHECK_EQ_INT(set.n, FS_PICK_MAX_ITEMS);
    CHECK_EQ_STR(set.items[FS_PICK_MAX_ITEMS - 1].name, "ftpd.cia"); /* the first of the batch took the last place */
    CHECK_EQ_INT(set.items[FS_PICK_MAX_ITEMS - 1].kind, FS_CHOICE_ZIP);
    CHECK(set.more);
    CHECK_EQ_INT(fs_pick_set_add(&set, FS_CHOICE_CIA, &c), 3); /* a full set takes none */
    CHECK_EQ_INT(set.n, FS_PICK_MAX_ITEMS);
    fs_choice_kind k;
    CHECK(fs_pick_kind_of_pattern("*.cia", &k) && k == FS_CHOICE_CIA);
    CHECK(fs_pick_kind_of_pattern("a.3DSX", &k) && k == FS_CHOICE_3DSX);
    CHECK(fs_pick_kind_of_pattern("cia.*.zip", &k) && k == FS_CHOICE_ZIP);
    CHECK(fs_pick_kind_of_pattern("agb_*.7z", &k) && k == FS_CHOICE_ZIP);
    CHECK(!fs_pick_kind_of_pattern("*.nro", &k));
    CHECK(!fs_pick_kind_of_pattern(NULL, &k));
}

static void test_geometry(void)
{
    for (int i = 0; i < FS_PICK_VISIBLE; i++) {
        fs_ui_rect r = fs_pick_row_rect(i);
        CHECK(r.x >= 0 && r.w > 0 && r.x + r.w <= FS_UI_BOTTOM_W);
        CHECK(r.y >= 24 && r.h >= 24 && r.y + r.h <= 208); /* above the bottom bar, touchable with a stylus */
        if (i > 0) {
            fs_ui_rect p = fs_pick_row_rect(i - 1);
            CHECK(r.y >= p.y + p.h); /* rows do not overlap */
        }
        CHECK(fs_pick_row_rect(i).y == r.y);
    }
    CHECK_EQ_INT(fs_pick_row_rect(-1).w, 0);
    CHECK_EQ_INT(fs_pick_row_rect(FS_PICK_VISIBLE).w, 0);
    fs_ui_rect rows_end = fs_pick_row_rect(FS_PICK_VISIBLE - 1);
    fs_ui_rect b[3] = {fs_pick_up_rect(), fs_pick_down_rect(), fs_pick_ok_rect()};
    for (int i = 0; i < 3; i++) {
        CHECK(b[i].y >= rows_end.y + rows_end.h && b[i].y + b[i].h <= 208 && b[i].x + b[i].w <= FS_UI_BOTTOM_W);
        CHECK(b[i].w >= 24 && b[i].h >= 24);
        for (int j = i + 1; j < 3; j++) {
            CHECK(b[i].x + b[i].w <= b[j].x || b[j].x + b[j].w <= b[i].x); /* no two buttons overlap */
        }
    }
}

static void test_moving(void)
{
    fs_pick_init(&st, 12);
    CHECK_EQ_INT(st.cursor, 0);
    CHECK_EQ_INT(fs_pick_step(&st, 0, FS_UI_KEY_DUP, false, 0, 0), FS_PICK_EV_NONE); /* clamped, no wrap */
    CHECK_EQ_INT(st.cursor, 0);
    fs_pick_step(&st, 0, FS_UI_KEY_DDOWN, false, 0, 0);
    CHECK_EQ_INT(st.cursor, 1);
    fs_pick_step(&st, FS_UI_KEY_DRIGHT, 0, false, 0, 0);
    CHECK_EQ_INT(st.cursor, 6);
    CHECK_EQ_INT(st.scroll, 2); /* the window follows: rows 2..6 */
    fs_pick_step(&st, FS_UI_KEY_DRIGHT, 0, false, 0, 0);
    fs_pick_step(&st, FS_UI_KEY_DRIGHT, 0, false, 0, 0);
    CHECK_EQ_INT(st.cursor, 11);
    CHECK_EQ_INT(st.scroll, 7);
    fs_pick_step(&st, FS_UI_KEY_DLEFT, 0, false, 0, 0);
    CHECK_EQ_INT(st.cursor, 6);
    CHECK_EQ_INT(st.scroll, 6); /* moves as little as possible */
    /* an empty list: nothing moves, nothing is marked, a confirm does nothing */
    fs_pick_init(&st, 0);
    fs_pick_step(&st, FS_UI_KEY_A, FS_UI_KEY_DDOWN, false, 0, 0);
    CHECK_EQ_INT(st.cursor, 0);
    CHECK_EQ_INT(fs_pick_marked(&st), 0);
    CHECK_EQ_INT(fs_pick_step(&st, FS_UI_KEY_START, 0, false, 0, 0), FS_PICK_EV_NONE);
}

static void test_marking_and_confirming(void)
{
    fs_pick_init(&st, 4);
    CHECK_EQ_INT(fs_pick_step(&st, FS_UI_KEY_START, 0, false, 0, 0), FS_PICK_EV_NONE); /* nothing marked: no confirm */
    CHECK_EQ_INT(fs_pick_step(&st, FS_UI_KEY_A, 0, false, 0, 0), FS_PICK_EV_NONE);
    CHECK_EQ_INT(fs_pick_marked(&st), 1);
    CHECK(st.mark_seq[0] == 1);
    fs_pick_step(&st, FS_UI_KEY_A, 0, false, 0, 0); /* again: unmarked */
    CHECK_EQ_INT(fs_pick_marked(&st), 0);
    fs_pick_step(&st, 0, FS_UI_KEY_DDOWN, false, 0, 0);
    fs_pick_step(&st, 0, FS_UI_KEY_DDOWN, false, 0, 0);
    fs_pick_step(&st, FS_UI_KEY_A, 0, false, 0, 0); /* item 2 first */
    fs_pick_step(&st, 0, FS_UI_KEY_DUP, false, 0, 0);
    fs_pick_step(&st, 0, FS_UI_KEY_DUP, false, 0, 0);
    fs_pick_step(&st, FS_UI_KEY_A, 0, false, 0, 0); /* item 0 second */
    CHECK_EQ_INT(fs_pick_marked(&st), 2);
    CHECK_EQ_INT(fs_pick_step(&st, FS_UI_KEY_START, 0, false, 0, 0), FS_PICK_EV_CONFIRM);
    /* B cancels, and wins over a confirm in the same frame */
    CHECK_EQ_INT(fs_pick_step(&st, FS_UI_KEY_B, 0, false, 0, 0), FS_PICK_EV_CANCEL);
    CHECK_EQ_INT(fs_pick_step(&st, FS_UI_KEY_B | FS_UI_KEY_START, 0, false, 0, 0), FS_PICK_EV_CANCEL);
    CHECK_EQ_INT(fs_pick_step(&st, FS_UI_KEY_B, 0, false, 0, 0), FS_PICK_EV_CANCEL);

    static fs_pick_set set;
    memset(&set, 0, sizeof(set));
    set.n = 4;
    const char *names[4] = {"a.cia", "b.cia", "c.cia", "d.cia"};
    for (int i = 0; i < 4; i++) {
        set.items[i].kind = FS_CHOICE_CIA;
        snprintf(set.items[i].name, sizeof(set.items[i].name), "%s", names[i]);
    }
    fs_pick_mark m[4];
    CHECK_EQ_INT(fs_pick_marks(&st, &set, m, 4), 2);
    CHECK_EQ_STR(m[0].name, "c.cia"); /* the order they were marked in, not the list's */
    CHECK_EQ_STR(m[1].name, "a.cia");
    CHECK_EQ_INT(m[0].kind, FS_CHOICE_CIA);
    CHECK_EQ_INT(fs_pick_marks(&st, &set, m, 1), 1); /* the cap */
    CHECK_EQ_STR(m[0].name, "c.cia");
}

static void test_touch(void)
{
    fs_pick_init(&st, 8);
    fs_ui_rect r = fs_pick_row_rect(2);
    CHECK_EQ_INT(fs_pick_step(&st, 0, 0, true, r.x + 3, r.y + 3), FS_PICK_EV_NONE);
    CHECK_EQ_INT(st.cursor, 2);
    CHECK_EQ_INT(fs_pick_marked(&st), 1); /* a tap marks */
    fs_pick_step(&st, 0, 0, true, r.x + r.w - 1, r.y + r.h - 1);
    CHECK_EQ_INT(fs_pick_marked(&st), 0); /* and a second tap unmarks */
    /* with the window scrolled the row maps to the item under it */
    fs_pick_init(&st, 12);
    st.scroll = 7;
    st.cursor = 7;
    r = fs_pick_row_rect(1);
    fs_pick_step(&st, 0, 0, true, r.x + 1, r.y + 1);
    CHECK_EQ_INT(st.cursor, 8);
    CHECK(st.mark_seq[8] != 0);
    /* a row past the end of a short list does nothing */
    fs_pick_init(&st, 2);
    r = fs_pick_row_rect(3);
    fs_pick_step(&st, 0, 0, true, r.x + 1, r.y + 1);
    CHECK_EQ_INT(st.cursor, 0);
    CHECK_EQ_INT(fs_pick_marked(&st), 0);
    /* nothing happens when the touch did not begin this frame, or lands elsewhere */
    fs_pick_init(&st, 8);
    r = fs_pick_row_rect(1);
    fs_pick_step(&st, 0, 0, false, r.x + 1, r.y + 1);
    CHECK_EQ_INT(st.cursor, 0);
    fs_pick_step(&st, 0, 0, true, 2, 2);
    CHECK_EQ_INT(fs_pick_marked(&st), 0);
    /* the arrows */
    fs_ui_rect dn = fs_pick_down_rect(), up = fs_pick_up_rect();
    fs_pick_step(&st, 0, 0, true, dn.x + 2, dn.y + 2);
    fs_pick_step(&st, 0, 0, true, dn.x + 2, dn.y + 2);
    CHECK_EQ_INT(st.cursor, 2);
    CHECK_EQ_INT(fs_pick_marked(&st), 0); /* moving never marks */
    fs_pick_step(&st, 0, 0, true, up.x + 2, up.y + 2);
    CHECK_EQ_INT(st.cursor, 1);
    /* OK: only with a mark */
    fs_ui_rect ok = fs_pick_ok_rect();
    CHECK_EQ_INT(fs_pick_step(&st, 0, 0, true, ok.x + 2, ok.y + 2), FS_PICK_EV_NONE);
    fs_pick_step(&st, FS_UI_KEY_A, 0, false, 0, 0);
    CHECK_EQ_INT(fs_pick_step(&st, 0, 0, true, ok.x + 2, ok.y + 2), FS_PICK_EV_CONFIRM);
}

int main(void)
{
    test_set();
    test_geometry();
    test_moving();
    test_marking_and_confirming();
    test_touch();
    return CHECK_DONE();
}
