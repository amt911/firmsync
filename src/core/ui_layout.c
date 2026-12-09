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
    fs_ui_rect r = {yes ? 18 : 166, 172, 136, 50};
    return r;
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
    if (busy)
        return FS_UI_ACT_NONE;
    for (size_t i = 0; i < sizeof(keymap) / sizeof(keymap[0]); i++) {
        if ((keys_down & keymap[i].key) && enabled[keymap[i].action])
            return keymap[i].action;
    }
    if (touched) {
        int hit = fs_ui_hit_action(touch_x, touch_y);
        if (hit >= 0 && enabled[hit])
            return (fs_ui_action)hit;
    }
    return FS_UI_ACT_NONE;
}
