#include "check.h"
#include "core/ui_layout.h"

static const bool ALL[FS_UI_ACT_COUNT] = {true, true, true, true};
static const bool NONE[FS_UI_ACT_COUNT] = {false, false, false, false};

static void test_grid_inside_screen_and_disjoint(void)
{
    for (int i = 0; i < FS_UI_ACT_COUNT; i++) {
        fs_ui_rect r = fs_ui_action_rect(i);
        CHECK(r.x >= 0 && r.y >= 0);
        CHECK(r.x + r.w <= FS_UI_BOTTOM_W);
        CHECK(r.y + r.h <= FS_UI_BOTTOM_H);
        CHECK(r.w > 100 && r.h > 50); /* finger-sized */
        for (int j = i + 1; j < FS_UI_ACT_COUNT; j++) {
            fs_ui_rect o = fs_ui_action_rect(j);
            bool overlap = r.x < o.x + o.w && o.x < r.x + r.w && r.y < o.y + o.h && o.y < r.y + r.h;
            CHECK(!overlap);
        }
    }
}

static void test_grid_order(void)
{
    fs_ui_rect a = fs_ui_action_rect(FS_UI_ACT_CHECK), x = fs_ui_action_rect(FS_UI_ACT_UPDATE_LUMA);
    fs_ui_rect y = fs_ui_action_rect(FS_UI_ACT_SYNC_CTRNAND), l = fs_ui_action_rect(FS_UI_ACT_UPDATE_GM9);
    CHECK(a.x < x.x && a.y == x.y);
    CHECK(y.x == a.x && y.y > a.y);
    CHECK(l.x == x.x && l.y == y.y);
}

static void test_hit_centres_edges_gaps(void)
{
    for (int i = 0; i < FS_UI_ACT_COUNT; i++) {
        fs_ui_rect r = fs_ui_action_rect(i);
        CHECK_EQ_INT(fs_ui_hit_action(r.x + r.w / 2, r.y + r.h / 2), i);
        CHECK_EQ_INT(fs_ui_hit_action(r.x, r.y), i);                         /* top-left corner in */
        CHECK_EQ_INT(fs_ui_hit_action(r.x + r.w - 1, r.y + r.h - 1), i);     /* bottom-right in */
        /* one pixel past each edge is a gap or outside the grid: never a button */
        CHECK_EQ_INT(fs_ui_hit_action(r.x - 1, r.y + r.h / 2), -1);
        CHECK_EQ_INT(fs_ui_hit_action(r.x + r.w, r.y + r.h / 2), -1);
        CHECK_EQ_INT(fs_ui_hit_action(r.x + r.w / 2, r.y - 1), -1);
        CHECK_EQ_INT(fs_ui_hit_action(r.x + r.w / 2, r.y + r.h), -1);
    }
}

static void test_hit_outside(void)
{
    CHECK_EQ_INT(fs_ui_hit_action(-1, 100), -1);
    CHECK_EQ_INT(fs_ui_hit_action(100, -1), -1);
    CHECK_EQ_INT(fs_ui_hit_action(320, 100), -1);
    CHECK_EQ_INT(fs_ui_hit_action(100, 240), -1);
    CHECK_EQ_INT(fs_ui_hit_action(0, 0), -1);
    CHECK_EQ_INT(fs_ui_hit_action(319, 239), -1);
    CHECK_EQ_INT(fs_ui_hit_action(100000, 100000), -1);
}

static void test_gap_between_columns_and_rows(void)
{
    fs_ui_rect a = fs_ui_action_rect(0), x = fs_ui_action_rect(1), y = fs_ui_action_rect(2);
    int gx = a.x + a.w; /* first column after A */
    CHECK(gx < x.x);
    CHECK_EQ_INT(fs_ui_hit_action(gx, a.y + 10), -1);
    CHECK_EQ_INT(fs_ui_hit_action(x.x - 1, a.y + 10), -1);
    int gy = a.y + a.h;
    CHECK(gy < y.y);
    CHECK_EQ_INT(fs_ui_hit_action(a.x + 10, gy), -1);
    CHECK_EQ_INT(fs_ui_hit_action(a.x + 10, y.y - 1), -1);
}

static void test_out_of_range_index(void)
{
    fs_ui_rect r = fs_ui_action_rect(-1);
    CHECK(r.w == 0 && r.h == 0);
    r = fs_ui_action_rect(FS_UI_ACT_COUNT);
    CHECK(r.w == 0 && r.h == 0);
}

static void test_confirm_buttons(void)
{
    fs_ui_rect p = fs_ui_confirm_panel_rect();
    fs_ui_rect yes = fs_ui_confirm_button_rect(true), no = fs_ui_confirm_button_rect(false);
    CHECK(yes.x + yes.w < no.x); /* a gap */
    CHECK(yes.y == no.y);
    CHECK(yes.x >= p.x && no.x + no.w <= p.x + p.w);
    CHECK(yes.y >= p.y && yes.y + yes.h <= p.y + p.h);
    CHECK(p.x >= 0 && p.x + p.w <= FS_UI_BOTTOM_W && p.y >= 0 && p.y + p.h <= FS_UI_BOTTOM_H);
    CHECK(fs_ui_rect_contains(yes, yes.x + yes.w / 2, yes.y + yes.h / 2));
    CHECK(!fs_ui_rect_contains(yes, no.x + no.w / 2, no.y + no.h / 2));
    CHECK(!fs_ui_rect_contains(yes, yes.x + yes.w, yes.y));
    CHECK(!fs_ui_rect_contains(yes, yes.x, yes.y + yes.h));
    CHECK(!fs_ui_rect_contains(yes, yes.x - 1, yes.y));
    CHECK(fs_ui_rect_contains(no, no.x, no.y));
}

static void test_pick_keys(void)
{
    CHECK_EQ_INT(fs_ui_pick_action(ALL, false, FS_UI_KEY_A, false, 0, 0), FS_UI_ACT_CHECK);
    CHECK_EQ_INT(fs_ui_pick_action(ALL, false, FS_UI_KEY_X, false, 0, 0), FS_UI_ACT_UPDATE_LUMA);
    CHECK_EQ_INT(fs_ui_pick_action(ALL, false, FS_UI_KEY_Y, false, 0, 0), FS_UI_ACT_SYNC_CTRNAND);
    CHECK_EQ_INT(fs_ui_pick_action(ALL, false, FS_UI_KEY_L, false, 0, 0), FS_UI_ACT_UPDATE_GM9);
    CHECK_EQ_INT(fs_ui_pick_action(ALL, false, FS_UI_KEY_SELECT, false, 0, 0), FS_UI_ACT_LOG);
    CHECK_EQ_INT(fs_ui_pick_action(ALL, false, FS_UI_KEY_START, false, 0, 0), FS_UI_ACT_EXIT);
    CHECK_EQ_INT(fs_ui_pick_action(ALL, false, 0, false, 0, 0), FS_UI_ACT_NONE);
    CHECK_EQ_INT(fs_ui_pick_action(ALL, false, FS_UI_KEY_B, false, 0, 0), FS_UI_ACT_NONE);
    /* START wins over everything else pressed in the same frame */
    CHECK_EQ_INT(fs_ui_pick_action(ALL, false, FS_UI_KEY_START | FS_UI_KEY_A, false, 0, 0), FS_UI_ACT_EXIT);
}

static void test_pick_disabled_never_returned(void)
{
    uint32_t keys[4] = {FS_UI_KEY_A, FS_UI_KEY_X, FS_UI_KEY_Y, FS_UI_KEY_L};
    for (int i = 0; i < 4; i++) {
        bool en[FS_UI_ACT_COUNT] = {true, true, true, true};
        en[i] = false;
        CHECK_EQ_INT(fs_ui_pick_action(en, false, keys[i], false, 0, 0), FS_UI_ACT_NONE);
        fs_ui_rect r = fs_ui_action_rect(i);
        CHECK_EQ_INT(fs_ui_pick_action(en, false, 0, true, r.x + r.w / 2, r.y + r.h / 2), FS_UI_ACT_NONE);
        /* the others still work */
        CHECK_EQ_INT(fs_ui_pick_action(en, false, keys[(i + 1) % 4], false, 0, 0), (i + 1) % 4);
    }
    for (int i = 0; i < 4; i++)
        CHECK_EQ_INT(fs_ui_pick_action(NONE, false, keys[i], false, 0, 0), FS_UI_ACT_NONE);
    /* disabled A falls through to an enabled key pressed together */
    bool en[FS_UI_ACT_COUNT] = {false, true, true, true};
    CHECK_EQ_INT(fs_ui_pick_action(en, false, FS_UI_KEY_A | FS_UI_KEY_Y, false, 0, 0), FS_UI_ACT_SYNC_CTRNAND);
    /* START and SELECT are not actions of the grid: always available */
    CHECK_EQ_INT(fs_ui_pick_action(NONE, false, FS_UI_KEY_START, false, 0, 0), FS_UI_ACT_EXIT);
    CHECK_EQ_INT(fs_ui_pick_action(NONE, false, FS_UI_KEY_SELECT, false, 0, 0), FS_UI_ACT_LOG);
}

static void test_pick_touch(void)
{
    for (int i = 0; i < 4; i++) {
        fs_ui_rect r = fs_ui_action_rect(i);
        CHECK_EQ_INT(fs_ui_pick_action(ALL, false, 0, true, r.x + 3, r.y + 3), i);
        /* a touch position without `touched` is ignored (stale coordinates) */
        CHECK_EQ_INT(fs_ui_pick_action(ALL, false, 0, false, r.x + 3, r.y + 3), FS_UI_ACT_NONE);
    }
    CHECK_EQ_INT(fs_ui_pick_action(ALL, false, 0, true, 0, 0), FS_UI_ACT_NONE);
}

static void test_pick_busy(void)
{
    fs_ui_rect r = fs_ui_action_rect(0);
    CHECK_EQ_INT(fs_ui_pick_action(ALL, true, FS_UI_KEY_A, false, 0, 0), FS_UI_ACT_NONE);
    CHECK_EQ_INT(fs_ui_pick_action(ALL, true, 0, true, r.x + 3, r.y + 3), FS_UI_ACT_NONE);
    CHECK_EQ_INT(fs_ui_pick_action(ALL, true, FS_UI_KEY_START, false, 0, 0), FS_UI_ACT_EXIT);
}

int main(void)
{
    test_grid_inside_screen_and_disjoint();
    test_grid_order();
    test_hit_centres_edges_gaps();
    test_hit_outside();
    test_gap_between_columns_and_rows();
    test_out_of_range_index();
    test_confirm_buttons();
    test_pick_keys();
    test_pick_disabled_never_returned();
    test_pick_touch();
    test_pick_busy();
    return CHECK_DONE();
}
