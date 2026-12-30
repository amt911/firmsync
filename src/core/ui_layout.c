#include <stddef.h>

#include "core/ui_layout.h"

/* Grid: two columns of 147 px (x = 10, 163), two rows of 72 px (y = 32, 110); 6 px gaps. */
#define GRID_X0 10
#define GRID_Y0 32
#define BTN_W 147
#define BTN_H 72
#define COL_STEP 153
#define ROW_STEP 78

fs_ui_rect fs_ui_action_rect(int index)
{
    fs_ui_rect r = {0, 0, 0, 0};
    if (index < 0 || index >= FS_UI_ACT_COUNT)
        return r;
    r.x = GRID_X0 + (index % 2) * COL_STEP;
    r.y = GRID_Y0 + (index / 2) * ROW_STEP;
    r.w = BTN_W;
    r.h = BTN_H;
    return r;
}

fs_ui_rect fs_ui_confirm_panel_rect(void)
{
    fs_ui_rect r = {8, 8, 304, 224};
    return r;
}

fs_ui_rect fs_ui_confirm_button_rect(bool yes)
{
    /* Below the action grid (ends at y = 182). These overlap the EN/ES chip rectangle, which the
     * confirm screen neither draws nor hit-tests (pinned by test_confirm_ignores_chip_and_r). */
    fs_ui_rect r = {yes ? 18 : 166, 186, 136, 40};
    return r;
}

fs_ui_rect fs_ui_tab_rect(int index)
{
    fs_ui_rect r = {0, 0, 0, 0};
    if (index == 0 || index == 1) {
        r.x = 12 + index * 104;
        r.y = 4;
        r.w = 100;
        r.h = 24;
    }
    return r;
}

fs_ui_rect fs_ui_browser_chip_rect(void)
{
    fs_ui_rect r = {222, 4, 96, 24};
    return r;
}

fs_ui_rect fs_ui_self_chip_rect(void)
{
    return fs_ui_browser_chip_rect();
}

fs_ui_action fs_ui_pick_self(bool busy, bool chip_shown, bool touched, int touch_x, int touch_y)
{
    if (busy || !chip_shown)
        return FS_UI_ACT_NONE;
    if (touched && fs_ui_rect_contains(fs_ui_self_chip_rect(), touch_x, touch_y))
        return FS_UI_ACT_SELF_UPDATE;
    return FS_UI_ACT_NONE;
}

fs_ui_action fs_ui_pick_apps_extra(bool busy, uint32_t keys_down, bool touched, int touch_x, int touch_y)
{
    if (busy)
        return FS_UI_ACT_NONE;
    if (keys_down & FS_UI_KEY_B)
        return FS_UI_ACT_REMOVE;
    if (touched && fs_ui_rect_contains(fs_ui_browser_chip_rect(), touch_x, touch_y))
        return FS_UI_ACT_TOGGLE_BROWSER;
    return FS_UI_ACT_NONE;
}

int fs_ui_select_move(int selected, int napps, int delta)
{
    if (napps <= 0)
        return 0;
    int v = selected + delta;
    if (v < 0)
        v = 0;
    if (v > napps - 1)
        v = napps - 1;
    return v;
}

int fs_ui_apps_scroll(int selected, int scroll, int napps)
{
    int max_scroll = napps > FS_UI_APPS_VISIBLE ? napps - FS_UI_APPS_VISIBLE : 0;
    if (scroll > max_scroll)
        scroll = max_scroll;
    if (scroll < 0)
        scroll = 0;
    if (selected < scroll)
        scroll = selected;
    if (selected >= scroll + FS_UI_APPS_VISIBLE)
        scroll = selected - FS_UI_APPS_VISIBLE + 1;
    if (scroll > max_scroll)
        scroll = max_scroll;
    return scroll < 0 ? 0 : scroll;
}

fs_ui_rect fs_ui_lang_chip_rect(void)
{
    fs_ui_rect r = {120, 211, 80, 26};
    return r;
}

fs_ui_rect fs_ui_sound_chip_rect(void)
{
    fs_ui_rect r = {206, 211, 26, 26};
    return r;
}

fs_ui_action fs_ui_pick_sound(bool busy, bool touched, int touch_x, int touch_y)
{
    if (!busy && touched && fs_ui_rect_contains(fs_ui_sound_chip_rect(), touch_x, touch_y))
        return FS_UI_ACT_TOGGLE_SOUND;
    return FS_UI_ACT_NONE;
}

bool fs_ui_rect_contains(fs_ui_rect r, int x, int y)
{
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

int fs_ui_hit_action(int x, int y)
{
    for (int i = 0; i < FS_UI_ACT_COUNT; i++) {
        if (fs_ui_rect_contains(fs_ui_action_rect(i), x, y))
            return i;
    }
    return -1;
}

fs_ui_action fs_ui_pick_busy(uint32_t keys_down, bool touched, int touch_x, int touch_y)
{
    if (keys_down & FS_UI_KEY_DLEFT)
        return FS_UI_ACT_PAGE_FIRMWARE;
    if (keys_down & FS_UI_KEY_DRIGHT)
        return FS_UI_ACT_PAGE_APPS;
    if (keys_down & FS_UI_KEY_DUP)
        return FS_UI_ACT_SELECT_UP;
    if (keys_down & FS_UI_KEY_DDOWN)
        return FS_UI_ACT_SELECT_DOWN;
    if (touched && fs_ui_rect_contains(fs_ui_tab_rect(0), touch_x, touch_y))
        return FS_UI_ACT_PAGE_FIRMWARE;
    if (touched && fs_ui_rect_contains(fs_ui_tab_rect(1), touch_x, touch_y))
        return FS_UI_ACT_PAGE_APPS;
    return FS_UI_ACT_NONE;
}

uint32_t fs_ui_nav_keys(uint32_t down, uint32_t repeat)
{
    return down | (repeat & (FS_UI_KEY_DUP | FS_UI_KEY_DDOWN));
}

fs_ui_action fs_ui_pick_action(const bool enabled[FS_UI_ACT_COUNT], bool busy, uint32_t keys_down,
                               bool touched, int touch_x, int touch_y)
{
    static const struct {
        uint32_t key;
        fs_ui_action action;
    } keymap[] = {
        {FS_UI_KEY_A, FS_UI_ACT_CHECK},
        {FS_UI_KEY_X, FS_UI_ACT_UPDATE_LUMA},
        {FS_UI_KEY_Y, FS_UI_ACT_SYNC_CTRNAND},
        {FS_UI_KEY_L, FS_UI_ACT_UPDATE_GM9},
    };

    if (keys_down & FS_UI_KEY_START)
        return FS_UI_ACT_EXIT;
    if (keys_down & FS_UI_KEY_SELECT)
        return FS_UI_ACT_LOG;
    if (keys_down & FS_UI_KEY_R)
        return FS_UI_ACT_TOGGLE_LANG;
    if (touched && fs_ui_rect_contains(fs_ui_lang_chip_rect(), touch_x, touch_y))
        return FS_UI_ACT_TOGGLE_LANG;
    if (busy)
        return FS_UI_ACT_NONE;
    for (size_t i = 0; i < sizeof(keymap) / sizeof(keymap[0]); i++) {
        if ((keys_down & keymap[i].key) && enabled[keymap[i].action])
            return keymap[i].action;
    }
    if (keys_down & FS_UI_KEY_DLEFT)
        return FS_UI_ACT_PAGE_FIRMWARE;
    if (keys_down & FS_UI_KEY_DRIGHT)
        return FS_UI_ACT_PAGE_APPS;
    if (keys_down & FS_UI_KEY_DUP)
        return FS_UI_ACT_SELECT_UP;
    if (keys_down & FS_UI_KEY_DDOWN)
        return FS_UI_ACT_SELECT_DOWN;
    if (touched) {
        int hit = fs_ui_hit_action(touch_x, touch_y);
        if (hit >= 0 && enabled[hit])
            return (fs_ui_action)hit;
        if (fs_ui_rect_contains(fs_ui_tab_rect(0), touch_x, touch_y))
            return FS_UI_ACT_PAGE_FIRMWARE;
        if (fs_ui_rect_contains(fs_ui_tab_rect(1), touch_x, touch_y))
            return FS_UI_ACT_PAGE_APPS;
    }
    return FS_UI_ACT_NONE;
}

/* ---- confirm dialog ------------------------------------------------------------------------- */

void fs_ui_confirm_init(fs_ui_confirm_state *s)
{
    s->frames = 0;
    s->released = false;
    s->was_touched = false;
    s->begin_region = 0;
    s->begin_armed = false;
    s->last_x = 0;
    s->last_y = 0;
}

void fs_ui_confirm_resume(fs_ui_confirm_state *s)
{
    fs_ui_confirm_init(s);
}

bool fs_ui_confirm_armed(const fs_ui_confirm_state *s)
{
    return s->frames >= FS_UI_CONFIRM_ARM_FRAMES && s->released;
}

static int region_at(int x, int y)
{
    if (fs_ui_rect_contains(fs_ui_confirm_button_rect(true), x, y))
        return 1;
    if (fs_ui_rect_contains(fs_ui_confirm_button_rect(false), x, y))
        return 2;
    return 0;
}

fs_ui_confirm_result fs_ui_confirm_step(fs_ui_confirm_state *s, uint32_t keys_down,
                                        uint32_t keys_held, bool touched, int touch_x, int touch_y)
{
    fs_ui_confirm_result result = FS_UI_CONFIRM_NONE;
    bool first = s->frames == 0;

    if (keys_held == 0 && !touched)
        s->released = true;

    if (keys_down & FS_UI_KEY_B) {
        result = FS_UI_CONFIRM_NO;
    } else if (touched) {
        if (!s->was_touched) {
            /* A touch already down when the dialog opened is not a press on a button. */
            s->begin_region = first ? 0 : region_at(touch_x, touch_y);
            s->begin_armed = fs_ui_confirm_armed(s);
        }
        s->last_x = touch_x;
        s->last_y = touch_y;
    } else if (s->was_touched) {
        int end_region = region_at(s->last_x, s->last_y);
        if (s->begin_region == 2 && end_region == 2)
            result = FS_UI_CONFIRM_NO;
        else if (s->begin_region == 1 && end_region == 1 && s->begin_armed &&
                 fs_ui_confirm_armed(s))
            result = FS_UI_CONFIRM_YES;
        s->begin_region = 0;
    }
    if (result == FS_UI_CONFIRM_NONE && (keys_down & FS_UI_KEY_A) && fs_ui_confirm_armed(s))
        result = FS_UI_CONFIRM_YES;

    s->was_touched = touched;
    if (s->frames < 1000000)
        s->frames++;
    return result;
}

/* ---- three-answer dialog -------------------------------------------------------------------- */

fs_ui_rect fs_ui_choice_button_rect(int which)
{
    fs_ui_rect r = {0, 0, 0, 0};
    if (which >= 0 && which < 3) {
        r.x = 18 + which * 98;
        r.y = 186;
        r.w = 90;
        r.h = 40;
    }
    return r;
}

static int choice_region_at(int x, int y)
{
    for (int i = 0; i < 3; i++)
        if (fs_ui_rect_contains(fs_ui_choice_button_rect(i), x, y))
            return i + 1;
    return 0;
}

fs_ui_choice_result fs_ui_choice_step(fs_ui_confirm_state *s, uint32_t keys_down, uint32_t keys_held,
                                      bool touching, int tx, int ty)
{
    fs_ui_choice_result result = FS_UI_CHOICE_NONE;
    bool first = s->frames == 0;

    if (keys_held == 0 && !touching)
        s->released = true;

    if (keys_down & FS_UI_KEY_B) {
        result = FS_UI_CHOICE_LATER;
    } else if (touching) {
        if (!s->was_touched) {
            s->begin_region = first ? 0 : choice_region_at(tx, ty);
            s->begin_armed = fs_ui_confirm_armed(s);
        }
        s->last_x = tx;
        s->last_y = ty;
    } else if (s->was_touched) {
        int end = choice_region_at(s->last_x, s->last_y);
        if (s->begin_region == 3 && end == 3)
            result = FS_UI_CHOICE_LATER;
        else if ((s->begin_region == 1 || s->begin_region == 2) && end == s->begin_region &&
                 s->begin_armed && fs_ui_confirm_armed(s))
            result = s->begin_region == 1 ? FS_UI_CHOICE_FIRST : FS_UI_CHOICE_SECOND;
        s->begin_region = 0;
    }
    if (result == FS_UI_CHOICE_NONE && fs_ui_confirm_armed(s)) {
        if (keys_down & FS_UI_KEY_A)
            result = FS_UI_CHOICE_FIRST;
        else if (keys_down & FS_UI_KEY_X)
            result = FS_UI_CHOICE_SECOND;
    }

    s->was_touched = touching;
    if (s->frames < 1000000)
        s->frames++;
    return result;
}

fs_ui_confirm_result fs_ui_confirm_step_notes(fs_ui_confirm_state *s, uint32_t keys_down, uint32_t keys_held,
                                              bool touching, int tx, int ty)
{
    switch (fs_ui_choice_step(s, keys_down, keys_held, touching, tx, ty)) {
    case FS_UI_CHOICE_FIRST: return FS_UI_CONFIRM_YES;
    case FS_UI_CHOICE_SECOND: return FS_UI_CONFIRM_NOTES;
    case FS_UI_CHOICE_LATER: return FS_UI_CONFIRM_NO;
    case FS_UI_CHOICE_NONE:
    default: return FS_UI_CONFIRM_NONE;
    }
}
