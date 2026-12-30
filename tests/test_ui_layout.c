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

static void expect_rect(fs_ui_rect r, int x, int y, int w, int h)
{
    CHECK_EQ_INT(r.x, x);
    CHECK_EQ_INT(r.y, y);
    CHECK_EQ_INT(r.w, w);
    CHECK_EQ_INT(r.h, h);
}

/* Hand-written values, deliberately not derived from the constants in the code. */
static void test_literal_rects(void)
{
    expect_rect(fs_ui_action_rect(0), 10, 32, 147, 72);
    expect_rect(fs_ui_action_rect(1), 163, 32, 147, 72);
    expect_rect(fs_ui_action_rect(2), 10, 110, 147, 72);
    expect_rect(fs_ui_action_rect(3), 163, 110, 147, 72);
    expect_rect(fs_ui_confirm_panel_rect(), 8, 8, 304, 224);
    expect_rect(fs_ui_confirm_button_rect(true), 18, 186, 136, 40);
    expect_rect(fs_ui_confirm_button_rect(false), 166, 186, 136, 40);
    expect_rect(fs_ui_lang_chip_rect(), 120, 211, 80, 26);
}

static bool overlap(fs_ui_rect a, fs_ui_rect b)
{
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

static void test_sound_chip(void)
{
    fs_ui_rect c = fs_ui_sound_chip_rect();
    expect_rect(c, 206, 211, 26, 26);
    CHECK(!overlap(c, fs_ui_lang_chip_rect()));
    for (int i = 0; i < FS_UI_ACT_COUNT; i++) {
        CHECK(!overlap(c, fs_ui_action_rect(i)));
    }
    static const int in[4][2] = {{206, 211}, {231, 211}, {206, 236}, {231, 236}};
    static const int out[4][2] = {{205, 211}, {232, 211}, {206, 237}, {206, 210}};
    for (int i = 0; i < 4; i++) {
        CHECK_EQ_INT(fs_ui_pick_sound(false, true, in[i][0], in[i][1]), FS_UI_ACT_TOGGLE_SOUND);
        CHECK_EQ_INT(fs_ui_pick_sound(false, true, out[i][0], out[i][1]), FS_UI_ACT_NONE);
        CHECK_EQ_INT(fs_ui_pick_sound(true, true, in[i][0], in[i][1]), FS_UI_ACT_NONE); /* it writes config.ini: not while busy */
        CHECK_EQ_INT(fs_ui_pick_sound(false, false, in[i][0], in[i][1]), FS_UI_ACT_NONE);
        CHECK_EQ_INT(fs_ui_pick_busy(0, true, in[i][0], in[i][1]), FS_UI_ACT_NONE);
        CHECK_EQ_INT(fs_ui_pick_action(ALL, false, 0, true, in[i][0], in[i][1]), FS_UI_ACT_NONE); /* and it is no other control */
    }
}

static void test_confirm_buttons_clear_of_actions(void)
{
    for (int i = 0; i < FS_UI_ACT_COUNT; i++) {
        CHECK(!overlap(fs_ui_confirm_button_rect(true), fs_ui_action_rect(i)));
        CHECK(!overlap(fs_ui_confirm_button_rect(false), fs_ui_action_rect(i)));
    }
    /* so a stray touch on a button position can never be an action either */
    fs_ui_rect yes = fs_ui_confirm_button_rect(true), no = fs_ui_confirm_button_rect(false);
    CHECK_EQ_INT(fs_ui_hit_action(yes.x + yes.w / 2, yes.y + yes.h / 2), -1);
    CHECK_EQ_INT(fs_ui_hit_action(no.x + no.w / 2, no.y + no.h / 2), -1);
}

/* While an operation runs only the page and the Apps selection move: nothing else starts, nothing exits. */
static void test_pick_while_busy(void)
{
    CHECK_EQ_INT(fs_ui_pick_busy(FS_UI_KEY_DLEFT, false, 0, 0), FS_UI_ACT_PAGE_FIRMWARE);
    CHECK_EQ_INT(fs_ui_pick_busy(FS_UI_KEY_DRIGHT, false, 0, 0), FS_UI_ACT_PAGE_APPS);
    CHECK_EQ_INT(fs_ui_pick_busy(FS_UI_KEY_DUP, false, 0, 0), FS_UI_ACT_SELECT_UP);
    CHECK_EQ_INT(fs_ui_pick_busy(FS_UI_KEY_DDOWN, false, 0, 0), FS_UI_ACT_SELECT_DOWN);
    fs_ui_rect t0 = fs_ui_tab_rect(0), t1 = fs_ui_tab_rect(1);
    CHECK_EQ_INT(fs_ui_pick_busy(0, true, t0.x + t0.w / 2, t0.y + t0.h / 2), FS_UI_ACT_PAGE_FIRMWARE);
    CHECK_EQ_INT(fs_ui_pick_busy(0, true, t1.x + t1.w / 2, t1.y + t1.h / 2), FS_UI_ACT_PAGE_APPS);
    CHECK_EQ_INT(fs_ui_pick_busy(0, false, t1.x + t1.w / 2, t1.y + t1.h / 2), FS_UI_ACT_NONE); /* no touch: the point is stale */
    /* Never while busy: exit, the log, the language, A/X/Y/L, B (the caller's cancel), and any touch outside the tabs. */
    const uint32_t never[] = {FS_UI_KEY_START, FS_UI_KEY_SELECT, FS_UI_KEY_R, FS_UI_KEY_A, FS_UI_KEY_X,
                              FS_UI_KEY_Y,     FS_UI_KEY_L,      FS_UI_KEY_B, 0};
    for (size_t i = 0; i < sizeof(never) / sizeof(never[0]); i++)
        CHECK_EQ_INT(fs_ui_pick_busy(never[i], false, 0, 0), FS_UI_ACT_NONE);
    fs_ui_rect c = fs_ui_lang_chip_rect();
    CHECK_EQ_INT(fs_ui_pick_busy(0, true, c.x + c.w / 2, c.y + c.h / 2), FS_UI_ACT_NONE);
    for (int i = 0; i < FS_UI_ACT_COUNT; i++) {
        fs_ui_rect r = fs_ui_action_rect(i);
        CHECK_EQ_INT(fs_ui_pick_busy(0, true, r.x + r.w / 2, r.y + r.h / 2), FS_UI_ACT_NONE);
    }
    /* START with a page key: the page moves, the exit is never returned. */
    CHECK_EQ_INT(fs_ui_pick_busy(FS_UI_KEY_START | FS_UI_KEY_DRIGHT, false, 0, 0), FS_UI_ACT_PAGE_APPS);
}

/* Held keys: only D-pad up and down come back from HID's repeat. */
static void test_nav_keys(void)
{
    CHECK_EQ_INT(fs_ui_nav_keys(0, 0), 0);
    CHECK_EQ_INT(fs_ui_nav_keys(0, 1u << 6), 1u << 6);
    CHECK_EQ_INT(fs_ui_nav_keys(0, 1u << 7), 1u << 7);
    CHECK_EQ_INT(fs_ui_nav_keys(1u << 0, 1u << 7), (1u << 0) | (1u << 7));
    CHECK_EQ_INT(fs_ui_nav_keys(1u << 6, 1u << 6), 1u << 6);
    /* A B SELECT START right left R L X Y touch: a press passes, a repeat never does */
    const int bits[] = {0, 1, 2, 3, 4, 5, 8, 9, 10, 11, 20};
    for (size_t i = 0; i < sizeof(bits) / sizeof(bits[0]); i++) {
        CHECK_EQ_INT(fs_ui_nav_keys(1u << bits[i], 0), 1u << bits[i]);
        CHECK_EQ_INT(fs_ui_nav_keys(0, 1u << bits[i]), 0);
    }
}

static void test_chip(void)
{
    fs_ui_rect c = fs_ui_lang_chip_rect();
    for (int i = 0; i < FS_UI_ACT_COUNT; i++)
        CHECK(!overlap(c, fs_ui_action_rect(i)));
    CHECK(c.x >= 0 && c.x + c.w <= FS_UI_BOTTOM_W && c.y + c.h <= FS_UI_BOTTOM_H);
    CHECK(c.w >= 60 && c.h >= 22); /* tappable with a stylus or a thumb */
    int cx = c.x + c.w / 2, cy = c.y + c.h / 2;
    CHECK_EQ_INT(fs_ui_pick_action(NONE, false, 0, true, cx, cy), FS_UI_ACT_TOGGLE_LANG);
    CHECK_EQ_INT(fs_ui_pick_action(ALL, true, 0, true, cx, cy), FS_UI_ACT_TOGGLE_LANG); /* busy too */
    CHECK_EQ_INT(fs_ui_pick_action(NONE, false, 0, true, c.x, c.y), FS_UI_ACT_TOGGLE_LANG);
    CHECK_EQ_INT(fs_ui_pick_action(NONE, false, 0, true, c.x - 1, cy), FS_UI_ACT_NONE);
    CHECK_EQ_INT(fs_ui_pick_action(NONE, false, 0, true, c.x + c.w, cy), FS_UI_ACT_NONE);
    CHECK_EQ_INT(fs_ui_pick_action(NONE, false, 0, true, cx, c.y - 1), FS_UI_ACT_NONE);
    CHECK_EQ_INT(fs_ui_pick_action(NONE, false, 0, false, cx, cy), FS_UI_ACT_NONE);
    CHECK_EQ_INT(fs_ui_pick_action(NONE, false, FS_UI_KEY_R, false, 0, 0), FS_UI_ACT_TOGGLE_LANG);
    CHECK_EQ_INT(fs_ui_pick_action(ALL, true, FS_UI_KEY_R, false, 0, 0), FS_UI_ACT_TOGGLE_LANG);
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
    uint32_t keys[4] = {FS_UI_KEY_A, FS_UI_KEY_X, FS_UI_KEY_Y, FS_UI_KEY_L};
    for (int i = 0; i < 4; i++) {
        fs_ui_rect r = fs_ui_action_rect(i);
        CHECK_EQ_INT(fs_ui_pick_action(ALL, true, keys[i], false, 0, 0), FS_UI_ACT_NONE);
        CHECK_EQ_INT(fs_ui_pick_action(ALL, true, 0, true, r.x + 3, r.y + 3), FS_UI_ACT_NONE);
        /* key and touch in the same frame */
        CHECK_EQ_INT(fs_ui_pick_action(ALL, true, keys[i], true, r.x + 3, r.y + 3), FS_UI_ACT_NONE);
    }
    CHECK_EQ_INT(fs_ui_pick_action(ALL, true, FS_UI_KEY_START, false, 0, 0), FS_UI_ACT_EXIT);
    CHECK_EQ_INT(fs_ui_pick_action(ALL, true, FS_UI_KEY_SELECT, false, 0, 0), FS_UI_ACT_LOG);
}

/* ---- confirm state machine: each guard is seen failing in the sabotage run ---- */

static fs_ui_confirm_result idle(fs_ui_confirm_state *s, int n)
{
    fs_ui_confirm_result r = FS_UI_CONFIRM_NONE;
    for (int i = 0; i < n && r == FS_UI_CONFIRM_NONE; i++)
        r = fs_ui_confirm_step(s, 0, 0, false, 0, 0);
    return r;
}

static void test_confirm_default_is_no(void)
{
    fs_ui_confirm_state s;
    fs_ui_confirm_init(&s);
    CHECK_EQ_INT(idle(&s, 500), FS_UI_CONFIRM_NONE); /* nothing pressed: no decision, ever */
    CHECK_EQ_INT(fs_ui_confirm_step(&s, FS_UI_KEY_B, FS_UI_KEY_B, false, 0, 0), FS_UI_CONFIRM_NO);
}

static void test_confirm_b_works_immediately(void)
{
    fs_ui_confirm_state s;
    fs_ui_confirm_init(&s);
    CHECK_EQ_INT(fs_ui_confirm_step(&s, FS_UI_KEY_B, FS_UI_KEY_B, false, 0, 0), FS_UI_CONFIRM_NO);
}

static void test_confirm_a_after_guard(void)
{
    fs_ui_confirm_state s;
    fs_ui_confirm_init(&s);
    CHECK(!fs_ui_confirm_armed(&s));
    CHECK_EQ_INT(idle(&s, FS_UI_CONFIRM_ARM_FRAMES + 2), FS_UI_CONFIRM_NONE);
    CHECK(fs_ui_confirm_armed(&s));
    CHECK_EQ_INT(fs_ui_confirm_step(&s, FS_UI_KEY_A, FS_UI_KEY_A, false, 0, 0), FS_UI_CONFIRM_YES);
}

static void test_confirm_a_on_first_frame_ignored(void)
{
    fs_ui_confirm_state s;
    fs_ui_confirm_init(&s);
    CHECK_EQ_INT(fs_ui_confirm_step(&s, FS_UI_KEY_A, FS_UI_KEY_A, false, 0, 0), FS_UI_CONFIRM_NONE);
    /* released, but too early: still not armed */
    for (int i = 0; i < FS_UI_CONFIRM_ARM_FRAMES - 3; i++)
        CHECK_EQ_INT(fs_ui_confirm_step(&s, 0, 0, false, 0, 0), FS_UI_CONFIRM_NONE);
    CHECK_EQ_INT(fs_ui_confirm_step(&s, FS_UI_KEY_A, FS_UI_KEY_A, false, 0, 0), FS_UI_CONFIRM_NONE);
}

static void test_confirm_held_a_at_open(void)
{
    fs_ui_confirm_state s;
    fs_ui_confirm_init(&s);
    /* A held since before the dialog opened, never released: even if `down` kept repeating */
    for (int i = 0; i < 3 * FS_UI_CONFIRM_ARM_FRAMES; i++)
        CHECK_EQ_INT(fs_ui_confirm_step(&s, FS_UI_KEY_A, FS_UI_KEY_A, false, 0, 0), FS_UI_CONFIRM_NONE);
    CHECK(!fs_ui_confirm_armed(&s));
    /* once released and the time has passed, a fresh press works */
    CHECK_EQ_INT(fs_ui_confirm_step(&s, 0, 0, false, 0, 0), FS_UI_CONFIRM_NONE);
    CHECK_EQ_INT(fs_ui_confirm_step(&s, FS_UI_KEY_A, FS_UI_KEY_A, false, 0, 0), FS_UI_CONFIRM_YES);
}

static void test_confirm_resume_with_a_held(void)
{
    fs_ui_confirm_state s;
    fs_ui_confirm_init(&s);
    idle(&s, FS_UI_CONFIRM_ARM_FRAMES + 2);
    CHECK(fs_ui_confirm_armed(&s));
    fs_ui_confirm_resume(&s); /* back from HOME */
    CHECK(!fs_ui_confirm_armed(&s));
    for (int i = 0; i < 2 * FS_UI_CONFIRM_ARM_FRAMES; i++)
        CHECK_EQ_INT(fs_ui_confirm_step(&s, FS_UI_KEY_A, FS_UI_KEY_A, false, 0, 0), FS_UI_CONFIRM_NONE);
    /* resume, release at once, but before the time is up */
    fs_ui_confirm_resume(&s);
    CHECK_EQ_INT(idle(&s, 3), FS_UI_CONFIRM_NONE);
    CHECK_EQ_INT(fs_ui_confirm_step(&s, FS_UI_KEY_A, FS_UI_KEY_A, false, 0, 0), FS_UI_CONFIRM_NONE);
}

static void touch_seq(fs_ui_confirm_state *s, int bx, int by, int rx, int ry, fs_ui_confirm_result *out)
{
    /* press at (bx,by), slide to (rx,ry), release (one step without touch) */
    fs_ui_confirm_result r = fs_ui_confirm_step(s, FS_UI_KEY_TOUCH, FS_UI_KEY_TOUCH, true, bx, by);
    r = r != FS_UI_CONFIRM_NONE ? r : fs_ui_confirm_step(s, 0, FS_UI_KEY_TOUCH, true, rx, ry);
    r = r != FS_UI_CONFIRM_NONE ? r : fs_ui_confirm_step(s, 0, 0, false, 0, 0);
    *out = r;
}

static void test_confirm_touch(void)
{
    fs_ui_rect yes = fs_ui_confirm_button_rect(true), no = fs_ui_confirm_button_rect(false);
    int yx = yes.x + yes.w / 2, yy = yes.y + yes.h / 2, nx = no.x + no.w / 2, ny = no.y + no.h / 2;
    fs_ui_confirm_result r;
    fs_ui_confirm_state s;

    /* begin and release inside Yes, armed: accepted, but only on release */
    fs_ui_confirm_init(&s);
    idle(&s, FS_UI_CONFIRM_ARM_FRAMES + 2);
    CHECK_EQ_INT(fs_ui_confirm_step(&s, FS_UI_KEY_TOUCH, FS_UI_KEY_TOUCH, true, yx, yy), FS_UI_CONFIRM_NONE);
    CHECK_EQ_INT(fs_ui_confirm_step(&s, 0, FS_UI_KEY_TOUCH, true, yx, yy), FS_UI_CONFIRM_NONE);
    CHECK_EQ_INT(fs_ui_confirm_step(&s, 0, 0, false, 0, 0), FS_UI_CONFIRM_YES);

    /* starts outside, slides into Yes, released inside: refused */
    fs_ui_confirm_init(&s);
    idle(&s, FS_UI_CONFIRM_ARM_FRAMES + 2);
    touch_seq(&s, 5, 100, yx, yy, &r);
    CHECK_EQ_INT(r, FS_UI_CONFIRM_NONE);

    /* starts in Yes, released outside: refused */
    fs_ui_confirm_init(&s);
    idle(&s, FS_UI_CONFIRM_ARM_FRAMES + 2);
    touch_seq(&s, yx, yy, 5, 100, &r);
    CHECK_EQ_INT(r, FS_UI_CONFIRM_NONE);

    /* starts in Yes, released in No: it is not a Yes; No requires begin+release in No */
    fs_ui_confirm_init(&s);
    idle(&s, FS_UI_CONFIRM_ARM_FRAMES + 2);
    touch_seq(&s, yx, yy, nx, ny, &r);
    CHECK_EQ_INT(r, FS_UI_CONFIRM_NONE);

    /* too early (not armed): refused even when perfect */
    fs_ui_confirm_init(&s);
    idle(&s, 3);
    touch_seq(&s, yx, yy, yx, yy, &r);
    CHECK_EQ_INT(r, FS_UI_CONFIRM_NONE);

    /* touch already down when the dialog opened, held on Yes for a long time, released there:
     * not a new press, so refused (the release alone would otherwise arm and accept it) */
    fs_ui_confirm_init(&s);
    for (int i = 0; i < 3 * FS_UI_CONFIRM_ARM_FRAMES; i++)
        CHECK_EQ_INT(fs_ui_confirm_step(&s, 0, FS_UI_KEY_TOUCH, true, yx, yy), FS_UI_CONFIRM_NONE);
    CHECK_EQ_INT(fs_ui_confirm_step(&s, 0, 0, false, 0, 0), FS_UI_CONFIRM_NONE);
    CHECK_EQ_INT(idle(&s, 5), FS_UI_CONFIRM_NONE);

    /* No by touch works at once, no arming needed */
    fs_ui_confirm_init(&s);
    idle(&s, 1);
    touch_seq(&s, nx, ny, nx, ny, &r);
    CHECK_EQ_INT(r, FS_UI_CONFIRM_NO);

    /* a second tap works after a refused one */
    fs_ui_confirm_init(&s);
    idle(&s, FS_UI_CONFIRM_ARM_FRAMES + 2);
    touch_seq(&s, 5, 100, yx, yy, &r);
    touch_seq(&s, yx, yy, yx, yy, &r);
    CHECK_EQ_INT(r, FS_UI_CONFIRM_YES);
}

/* A touch that began in Yes before the dialog was armed, held past arming and released in Yes. */
static void test_confirm_touch_begun_before_armed(void)
{
    fs_ui_rect yes = fs_ui_confirm_button_rect(true);
    int yx = yes.x + yes.w / 2, yy = yes.y + yes.h / 2;
    fs_ui_confirm_state s;
    fs_ui_confirm_init(&s);
    idle(&s, 5);
    CHECK_EQ_INT(fs_ui_confirm_step(&s, FS_UI_KEY_TOUCH, FS_UI_KEY_TOUCH, true, yx, yy), FS_UI_CONFIRM_NONE);
    for (int i = 0; i < 60; i++)
        CHECK_EQ_INT(fs_ui_confirm_step(&s, 0, FS_UI_KEY_TOUCH, true, yx, yy), FS_UI_CONFIRM_NONE);
    CHECK_EQ_INT(fs_ui_confirm_step(&s, 0, 0, false, 0, 0), FS_UI_CONFIRM_NONE); /* release in Yes */
    /* the next, deliberate tap works */
    idle(&s, 1);
    CHECK_EQ_INT(fs_ui_confirm_step(&s, FS_UI_KEY_TOUCH, FS_UI_KEY_TOUCH, true, yx, yy), FS_UI_CONFIRM_NONE);
    CHECK_EQ_INT(fs_ui_confirm_step(&s, 0, 0, false, 0, 0), FS_UI_CONFIRM_YES);
}

/* Only a touch is held from the moment the dialog opens (nothing else): Yes must not arm. */
static void test_confirm_touch_held_from_open_blocks_arming(void)
{
    fs_ui_confirm_state s;
    fs_ui_confirm_init(&s);
    for (int i = 0; i < 40; i++)
        CHECK_EQ_INT(fs_ui_confirm_step(&s, 0, FS_UI_KEY_TOUCH, true, 5, 5), FS_UI_CONFIRM_NONE);
    CHECK(!fs_ui_confirm_armed(&s));
    CHECK_EQ_INT(fs_ui_confirm_step(&s, FS_UI_KEY_A, FS_UI_KEY_A | FS_UI_KEY_TOUCH, true, 5, 5), FS_UI_CONFIRM_NONE);
    CHECK_EQ_INT(fs_ui_confirm_step(&s, 0, 0, false, 0, 0), FS_UI_CONFIRM_NONE); /* lifted */
    CHECK_EQ_INT(fs_ui_confirm_step(&s, FS_UI_KEY_A, FS_UI_KEY_A, false, 0, 0), FS_UI_CONFIRM_YES);
}

/* Exact arm frame, hand-written: 29 steps are not enough, 30 are. */
static void test_confirm_arm_boundary(void)
{
    fs_ui_confirm_state s;
    fs_ui_confirm_init(&s);
    for (int i = 0; i < 29; i++)
        fs_ui_confirm_step(&s, 0, 0, false, 0, 0);
    CHECK(!fs_ui_confirm_armed(&s));
    CHECK_EQ_INT(fs_ui_confirm_step(&s, FS_UI_KEY_A, FS_UI_KEY_A, false, 0, 0), FS_UI_CONFIRM_NONE);
    fs_ui_confirm_init(&s);
    for (int i = 0; i < 30; i++)
        fs_ui_confirm_step(&s, 0, 0, false, 0, 0);
    CHECK(fs_ui_confirm_armed(&s));
    CHECK_EQ_INT(fs_ui_confirm_step(&s, FS_UI_KEY_A, FS_UI_KEY_A, false, 0, 0), FS_UI_CONFIRM_YES);
    CHECK_EQ_INT(FS_UI_CONFIRM_ARM_FRAMES, 30);
}

/* The Yes/No buttons overlap the EN/ES chip rectangle, which the confirm screen neither draws nor
 * hit-tests: the state machine must ignore the chip area and R. */
static void test_confirm_ignores_chip_and_r(void)
{
    fs_ui_rect chip = fs_ui_lang_chip_rect();
    fs_ui_rect yes = fs_ui_confirm_button_rect(true), no = fs_ui_confirm_button_rect(false);
    int cx = (yes.x + yes.w + no.x) / 2, cy = chip.y + chip.h - 2; /* chip area outside both buttons */
    CHECK(fs_ui_rect_contains(chip, cx, cy));
    CHECK(!fs_ui_rect_contains(yes, cx, cy) && !fs_ui_rect_contains(no, cx, cy));
    fs_ui_confirm_state s;
    fs_ui_confirm_init(&s);
    idle(&s, FS_UI_CONFIRM_ARM_FRAMES + 2);
    CHECK_EQ_INT(fs_ui_confirm_step(&s, FS_UI_KEY_TOUCH, FS_UI_KEY_TOUCH, true, cx, cy), FS_UI_CONFIRM_NONE);
    CHECK_EQ_INT(fs_ui_confirm_step(&s, 0, 0, false, 0, 0), FS_UI_CONFIRM_NONE);
    CHECK_EQ_INT(fs_ui_confirm_step(&s, FS_UI_KEY_R, FS_UI_KEY_R, false, 0, 0), FS_UI_CONFIRM_NONE);
    CHECK_EQ_INT(fs_ui_confirm_step(&s, 0, 0, false, 0, 0), FS_UI_CONFIRM_NONE);
}

/* ---- Apps page: tabs, paging keys, selection, scrolling ---- */

static void test_tabs_literal_and_clear(void)
{
    expect_rect(fs_ui_tab_rect(0), 12, 4, 100, 24);
    expect_rect(fs_ui_tab_rect(1), 116, 4, 100, 24);
    expect_rect(fs_ui_tab_rect(2), 0, 0, 0, 0);
    expect_rect(fs_ui_tab_rect(-1), 0, 0, 0, 0);
    for (int t = 0; t < 2; t++)
        for (int i = 0; i < FS_UI_ACT_COUNT; i++)
            CHECK(!overlap(fs_ui_tab_rect(t), fs_ui_action_rect(i)));
    CHECK(!overlap(fs_ui_tab_rect(0), fs_ui_tab_rect(1)));
}

static void test_page_keys_and_tabs(void)
{
    CHECK_EQ_INT(fs_ui_pick_action(NONE, false, FS_UI_KEY_DLEFT, false, 0, 0), FS_UI_ACT_PAGE_FIRMWARE);
    CHECK_EQ_INT(fs_ui_pick_action(NONE, false, FS_UI_KEY_DRIGHT, false, 0, 0), FS_UI_ACT_PAGE_APPS);
    CHECK_EQ_INT(fs_ui_pick_action(NONE, false, FS_UI_KEY_DUP, false, 0, 0), FS_UI_ACT_SELECT_UP);
    CHECK_EQ_INT(fs_ui_pick_action(NONE, false, FS_UI_KEY_DDOWN, false, 0, 0), FS_UI_ACT_SELECT_DOWN);
    fs_ui_rect t0 = fs_ui_tab_rect(0), t1 = fs_ui_tab_rect(1);
    CHECK_EQ_INT(fs_ui_pick_action(NONE, false, 0, true, t0.x + 5, t0.y + 5), FS_UI_ACT_PAGE_FIRMWARE);
    CHECK_EQ_INT(fs_ui_pick_action(NONE, false, 0, true, t1.x + 5, t1.y + 5), FS_UI_ACT_PAGE_APPS);
    CHECK_EQ_INT(fs_ui_pick_action(NONE, false, 0, true, t1.x + t1.w, t1.y + 5), FS_UI_ACT_NONE);
    CHECK_EQ_INT(fs_ui_pick_action(NONE, false, 0, true, t0.x - 1, t0.y + 5), FS_UI_ACT_NONE);
    CHECK_EQ_INT(fs_ui_pick_action(NONE, false, 0, false, t1.x + 5, t1.y + 5), FS_UI_ACT_NONE);
    /* busy: no navigation (the tabs are not even drawn) */
    CHECK_EQ_INT(fs_ui_pick_action(ALL, true, FS_UI_KEY_DRIGHT, false, 0, 0), FS_UI_ACT_NONE);
    CHECK_EQ_INT(fs_ui_pick_action(ALL, true, FS_UI_KEY_DDOWN, false, 0, 0), FS_UI_ACT_NONE);
    CHECK_EQ_INT(fs_ui_pick_action(ALL, true, 0, true, t1.x + 5, t1.y + 5), FS_UI_ACT_NONE);
    /* an enabled action key wins over a D-pad direction pressed in the same frame */
    CHECK_EQ_INT(fs_ui_pick_action(ALL, false, FS_UI_KEY_X | FS_UI_KEY_DDOWN, false, 0, 0), FS_UI_ACT_UPDATE_LUMA);
}

static void test_select_move(void)
{
    CHECK_EQ_INT(fs_ui_select_move(0, 3, 1), 1);
    CHECK_EQ_INT(fs_ui_select_move(2, 3, 1), 2);  /* no wrap past the end */
    CHECK_EQ_INT(fs_ui_select_move(0, 3, -1), 0); /* nor before the start */
    CHECK_EQ_INT(fs_ui_select_move(1, 3, -1), 0);
    CHECK_EQ_INT(fs_ui_select_move(5, 3, 0), 2);  /* stale selection is pulled in */
    CHECK_EQ_INT(fs_ui_select_move(-4, 3, 0), 0);
    CHECK_EQ_INT(fs_ui_select_move(0, 0, 1), 0);  /* no apps */
    CHECK_EQ_INT(fs_ui_select_move(7, 0, 0), 0);
    CHECK_EQ_INT(fs_ui_select_move(3, 16, 1), 4);
}

static void test_apps_scroll(void)
{
    CHECK_EQ_INT(FS_UI_APPS_VISIBLE, 5);
    CHECK_EQ_INT(fs_ui_apps_scroll(0, 0, 3), 0);
    CHECK_EQ_INT(fs_ui_apps_scroll(2, 0, 5), 0);  /* fits: no scroll */
    CHECK_EQ_INT(fs_ui_apps_scroll(4, 0, 8), 0);  /* last visible row */
    CHECK_EQ_INT(fs_ui_apps_scroll(5, 0, 8), 1);  /* one past: scroll by one */
    CHECK_EQ_INT(fs_ui_apps_scroll(7, 1, 8), 3);
    CHECK_EQ_INT(fs_ui_apps_scroll(7, 0, 8), 3);  /* never past the end */
    CHECK_EQ_INT(fs_ui_apps_scroll(1, 3, 8), 1);  /* selection above the window */
    CHECK_EQ_INT(fs_ui_apps_scroll(0, 3, 8), 0);
    CHECK_EQ_INT(fs_ui_apps_scroll(2, 9, 8), 2);  /* stale scroll is clamped, then selection fits */
    CHECK_EQ_INT(fs_ui_apps_scroll(15, 0, 16), 11);
    CHECK_EQ_INT(fs_ui_apps_scroll(0, 4, 0), 0);
    CHECK_EQ_INT(fs_ui_apps_scroll(0, -2, 3), 0);
}

static void test_self_chip(void)
{
    fs_ui_rect c = fs_ui_self_chip_rect();
    CHECK(c.w > 0 && c.h > 0 && c.x + c.w <= FS_UI_BOTTOM_W && c.y + c.h <= FS_UI_BOTTOM_H);
    CHECK(!overlap(c, fs_ui_tab_rect(0)) && !overlap(c, fs_ui_tab_rect(1)));
    CHECK(!overlap(c, fs_ui_action_rect(0)) && !overlap(c, fs_ui_action_rect(1)));
    int cx = c.x + c.w / 2, cy = c.y + c.h / 2;
    CHECK_EQ_INT(fs_ui_pick_self(false, true, true, cx, cy), FS_UI_ACT_SELF_UPDATE);
    CHECK_EQ_INT(fs_ui_pick_self(false, true, true, c.x, c.y), FS_UI_ACT_SELF_UPDATE);
    CHECK_EQ_INT(fs_ui_pick_self(false, true, true, c.x - 1, cy), FS_UI_ACT_NONE);
    CHECK_EQ_INT(fs_ui_pick_self(false, true, true, c.x + c.w, cy), FS_UI_ACT_NONE);
    CHECK_EQ_INT(fs_ui_pick_self(false, false, true, cx, cy), FS_UI_ACT_NONE); /* chip not shown */
    CHECK_EQ_INT(fs_ui_pick_self(true, true, true, cx, cy), FS_UI_ACT_NONE);   /* busy */
    CHECK_EQ_INT(fs_ui_pick_self(false, true, false, cx, cy), FS_UI_ACT_NONE); /* no touch */
    CHECK_EQ_INT(fs_ui_pick_self(false, true, false, 0, 0), FS_UI_ACT_NONE);
}

static void test_apps_extra(void)
{
    fs_ui_rect c = fs_ui_browser_chip_rect();
    CHECK(c.w > 0 && c.h > 0 && c.x + c.w <= FS_UI_BOTTOM_W && c.y + c.h <= FS_UI_BOTTOM_H);
    CHECK(!overlap(c, fs_ui_tab_rect(0)) && !overlap(c, fs_ui_tab_rect(1)));
    CHECK(!overlap(c, fs_ui_action_rect(0)) && !overlap(c, fs_ui_action_rect(1)));
    int cx = c.x + c.w / 2, cy = c.y + c.h / 2;
    CHECK_EQ_INT(fs_ui_pick_apps_extra(false, FS_UI_KEY_B, false, 0, 0), FS_UI_ACT_REMOVE);
    CHECK_EQ_INT(fs_ui_pick_apps_extra(true, FS_UI_KEY_B, false, 0, 0), FS_UI_ACT_NONE);
    CHECK_EQ_INT(fs_ui_pick_apps_extra(false, 0, true, cx, cy), FS_UI_ACT_TOGGLE_BROWSER);
    CHECK_EQ_INT(fs_ui_pick_apps_extra(true, 0, true, cx, cy), FS_UI_ACT_NONE);
    CHECK_EQ_INT(fs_ui_pick_apps_extra(false, 0, true, c.x, c.y), FS_UI_ACT_TOGGLE_BROWSER);
    CHECK_EQ_INT(fs_ui_pick_apps_extra(false, 0, true, c.x - 1, cy), FS_UI_ACT_NONE);
    CHECK_EQ_INT(fs_ui_pick_apps_extra(false, 0, true, c.x + c.w, cy), FS_UI_ACT_NONE);
    CHECK_EQ_INT(fs_ui_pick_apps_extra(false, 0, false, cx, cy), FS_UI_ACT_NONE);
    CHECK_EQ_INT(fs_ui_pick_apps_extra(false, FS_UI_KEY_A, false, 0, 0), FS_UI_ACT_NONE);
}

/* ---- three-answer dialog (settings conflict) ---- */

static fs_ui_choice_result cidle(fs_ui_confirm_state *s, int n)
{
    fs_ui_choice_result r = FS_UI_CHOICE_NONE;
    for (int i = 0; i < n; i++)
        r = fs_ui_choice_step(s, 0, 0, false, 0, 0);
    return r;
}

static void test_choice_guard(void)
{
    fs_ui_confirm_state s;
    fs_ui_confirm_init(&s);
    /* before the guard: A and X do nothing, B (Later) works at once */
    CHECK_EQ_INT(fs_ui_choice_step(&s, FS_UI_KEY_A, FS_UI_KEY_A, false, 0, 0), FS_UI_CHOICE_NONE);
    CHECK_EQ_INT(fs_ui_choice_step(&s, FS_UI_KEY_X, FS_UI_KEY_X, false, 0, 0), FS_UI_CHOICE_NONE);
    fs_ui_confirm_init(&s);
    CHECK_EQ_INT(fs_ui_choice_step(&s, FS_UI_KEY_B, FS_UI_KEY_B, false, 0, 0), FS_UI_CHOICE_LATER);
    /* armed: 30 frames and a full release */
    fs_ui_confirm_init(&s);
    cidle(&s, FS_UI_CONFIRM_ARM_FRAMES + 2);
    CHECK(fs_ui_confirm_armed(&s));
    CHECK_EQ_INT(fs_ui_choice_step(&s, FS_UI_KEY_A, FS_UI_KEY_A, false, 0, 0), FS_UI_CHOICE_FIRST);
    fs_ui_confirm_init(&s);
    cidle(&s, FS_UI_CONFIRM_ARM_FRAMES + 2);
    CHECK_EQ_INT(fs_ui_choice_step(&s, FS_UI_KEY_X, FS_UI_KEY_X, false, 0, 0), FS_UI_CHOICE_SECOND);
    /* a key held from the start never arms */
    fs_ui_confirm_init(&s);
    for (int i = 0; i < 2 * FS_UI_CONFIRM_ARM_FRAMES; i++)
        CHECK_EQ_INT(fs_ui_choice_step(&s, FS_UI_KEY_X, FS_UI_KEY_X, false, 0, 0), FS_UI_CHOICE_NONE);
}

static void test_choice_rects(void)
{
    fs_ui_rect p = fs_ui_confirm_panel_rect();
    for (int i = 0; i < 3; i++) {
        fs_ui_rect r = fs_ui_choice_button_rect(i);
        CHECK(r.w > 0 && r.h > 0);
        CHECK(r.x >= p.x && r.y >= p.y && r.x + r.w <= p.x + p.w && r.y + r.h <= p.y + p.h);
        for (int j = i + 1; j < 3; j++) {
            fs_ui_rect o = fs_ui_choice_button_rect(j);
            CHECK(!(r.x < o.x + o.w && o.x < r.x + r.w && r.y < o.y + o.h && o.y < r.y + r.h));
        }
    }
    CHECK_EQ_INT(fs_ui_choice_button_rect(3).w, 0);
    CHECK_EQ_INT(fs_ui_choice_button_rect(-1).w, 0);
}

static void test_choice_touch(void)
{
    fs_ui_rect a = fs_ui_choice_button_rect(0), x = fs_ui_choice_button_rect(1), l = fs_ui_choice_button_rect(2);
    int ax = a.x + a.w / 2, ay = a.y + a.h / 2, xx = x.x + x.w / 2, lx = l.x + l.w / 2;
    fs_ui_confirm_state s;

    /* begin and end in "first", armed: FIRST on release */
    fs_ui_confirm_init(&s);
    cidle(&s, FS_UI_CONFIRM_ARM_FRAMES + 2);
    CHECK_EQ_INT(fs_ui_choice_step(&s, FS_UI_KEY_TOUCH, FS_UI_KEY_TOUCH, true, ax, ay), FS_UI_CHOICE_NONE);
    CHECK_EQ_INT(fs_ui_choice_step(&s, 0, 0, false, 0, 0), FS_UI_CHOICE_FIRST);
    /* second */
    fs_ui_confirm_init(&s);
    cidle(&s, FS_UI_CONFIRM_ARM_FRAMES + 2);
    CHECK_EQ_INT(fs_ui_choice_step(&s, FS_UI_KEY_TOUCH, FS_UI_KEY_TOUCH, true, xx, ay), FS_UI_CHOICE_NONE);
    CHECK_EQ_INT(fs_ui_choice_step(&s, 0, 0, false, 0, 0), FS_UI_CHOICE_SECOND);
    /* later works unarmed */
    fs_ui_confirm_init(&s);
    cidle(&s, 3);
    CHECK_EQ_INT(fs_ui_choice_step(&s, FS_UI_KEY_TOUCH, FS_UI_KEY_TOUCH, true, lx, ay), FS_UI_CHOICE_NONE);
    CHECK_EQ_INT(fs_ui_choice_step(&s, 0, 0, false, 0, 0), FS_UI_CHOICE_LATER);
    /* starts in first, slides to later: nothing */
    fs_ui_confirm_init(&s);
    cidle(&s, FS_UI_CONFIRM_ARM_FRAMES + 2);
    CHECK_EQ_INT(fs_ui_choice_step(&s, FS_UI_KEY_TOUCH, FS_UI_KEY_TOUCH, true, ax, ay), FS_UI_CHOICE_NONE);
    CHECK_EQ_INT(fs_ui_choice_step(&s, 0, FS_UI_KEY_TOUCH, true, lx, ay), FS_UI_CHOICE_NONE);
    CHECK_EQ_INT(fs_ui_choice_step(&s, 0, 0, false, 0, 0), FS_UI_CHOICE_NONE);
    /* begun before armed, released after: refused */
    fs_ui_confirm_init(&s);
    cidle(&s, 3);
    CHECK_EQ_INT(fs_ui_choice_step(&s, FS_UI_KEY_TOUCH, FS_UI_KEY_TOUCH, true, ax, ay), FS_UI_CHOICE_NONE);
    for (int i = 0; i < FS_UI_CONFIRM_ARM_FRAMES + 2; i++)
        fs_ui_choice_step(&s, 0, FS_UI_KEY_TOUCH, true, ax, ay);
    CHECK_EQ_INT(fs_ui_choice_step(&s, 0, 0, false, 0, 0), FS_UI_CHOICE_NONE);
}

/* The question with "What's new" (X): the notes are never an answer, and the guard is the same. */
static fs_ui_confirm_result nstep(fs_ui_confirm_state *s, uint32_t down, uint32_t held)
{
    return fs_ui_confirm_step_notes(s, down, held, false, 0, 0);
}

static void test_confirm_notes(void)
{
    fs_ui_confirm_state s;
    fs_ui_confirm_init(&s);
    CHECK_EQ_INT(nstep(&s, FS_UI_KEY_X, FS_UI_KEY_X), FS_UI_CONFIRM_NONE); /* the X that opened the question */
    for (int i = 0; i < FS_UI_CONFIRM_ARM_FRAMES; i++)
        CHECK_EQ_INT(nstep(&s, 0, 0), FS_UI_CONFIRM_NONE);
    CHECK_EQ_INT(nstep(&s, FS_UI_KEY_X, FS_UI_KEY_X), FS_UI_CONFIRM_NOTES);
    /* back from the notes: A held through it is not a yes until it is released and pressed again */
    fs_ui_confirm_resume(&s);
    for (int i = 0; i < 2 * FS_UI_CONFIRM_ARM_FRAMES; i++)
        CHECK_EQ_INT(nstep(&s, FS_UI_KEY_A, FS_UI_KEY_A), FS_UI_CONFIRM_NONE);
    nstep(&s, 0, 0);
    CHECK_EQ_INT(nstep(&s, FS_UI_KEY_A, FS_UI_KEY_A), FS_UI_CONFIRM_YES);
    fs_ui_confirm_init(&s);
    CHECK_EQ_INT(nstep(&s, FS_UI_KEY_B, FS_UI_KEY_B), FS_UI_CONFIRM_NO);
    /* touch: each button, and a touch that slides from the notes to Yes is nothing */
    const fs_ui_confirm_result want[3] = {FS_UI_CONFIRM_YES, FS_UI_CONFIRM_NOTES, FS_UI_CONFIRM_NO};
    for (int from = 0; from < 3; from++)
        for (int to = 0; to < 3; to++) {
            fs_ui_rect a = fs_ui_choice_button_rect(from), b = fs_ui_choice_button_rect(to);
            fs_ui_confirm_init(&s);
            for (int i = 0; i < FS_UI_CONFIRM_ARM_FRAMES + 2; i++)
                nstep(&s, 0, 0);
            CHECK_EQ_INT(fs_ui_confirm_step_notes(&s, 0, 0, true, a.x + 5, a.y + 5), FS_UI_CONFIRM_NONE);
            CHECK_EQ_INT(fs_ui_confirm_step_notes(&s, 0, 0, true, b.x + 5, b.y + 5), FS_UI_CONFIRM_NONE);
            CHECK_EQ_INT(nstep(&s, 0, 0), from == to ? want[from] : FS_UI_CONFIRM_NONE);
        }
    /* the plain question has no X */
    fs_ui_confirm_init(&s);
    idle(&s, FS_UI_CONFIRM_ARM_FRAMES + 2);
    CHECK_EQ_INT(fs_ui_confirm_step(&s, FS_UI_KEY_X, FS_UI_KEY_X, false, 0, 0), FS_UI_CONFIRM_NONE);
}

int main(void)
{
    test_grid_inside_screen_and_disjoint();
    test_literal_rects();
    test_sound_chip();
    test_confirm_buttons_clear_of_actions();
    test_chip();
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
    test_pick_while_busy();
    test_confirm_default_is_no();
    test_confirm_b_works_immediately();
    test_confirm_a_after_guard();
    test_confirm_a_on_first_frame_ignored();
    test_confirm_held_a_at_open();
    test_confirm_resume_with_a_held();
    test_confirm_touch();
    test_confirm_touch_begun_before_armed();
    test_confirm_touch_held_from_open_blocks_arming();
    test_confirm_arm_boundary();
    test_confirm_ignores_chip_and_r();
    test_tabs_literal_and_clear();
    test_page_keys_and_tabs();
    test_nav_keys();
    test_select_move();
    test_apps_scroll();
    test_apps_extra();
    test_self_chip();
    test_choice_guard();
    test_choice_rects();
    test_choice_touch();
    test_confirm_notes();
    return CHECK_DONE();
}
