/* Pure geometry and input mapping of the bottom screen (320x240). No libctru: host-tested.
 * src/ui.c draws with these rectangles and fs_ui_poll uses fs_ui_pick_action(), so what is drawn
 * is what is touchable. */
#ifndef FIRMSYNC_CORE_UI_LAYOUT_H
#define FIRMSYNC_CORE_UI_LAYOUT_H

#include <stdbool.h>
#include <stdint.h>

#include "ui/model.h"

#define FS_UI_BOTTOM_W 320
#define FS_UI_BOTTOM_H 240

typedef struct {
    int x, y, w, h;
} fs_ui_rect;

/* Key bits: same values as libctru's KEY_* (src/ui.c checks that at compile time). */
#define FS_UI_KEY_A      (1u << 0)
#define FS_UI_KEY_B      (1u << 1)
#define FS_UI_KEY_SELECT (1u << 2)
#define FS_UI_KEY_START  (1u << 3)
#define FS_UI_KEY_L      (1u << 9)
#define FS_UI_KEY_X      (1u << 10)
#define FS_UI_KEY_Y      (1u << 11)

/* Action buttons, 2x2 grid in the order of fs_ui_action: A (top left), X (top right),
 * Y (bottom left), L (bottom right). Out-of-range index: empty rectangle. */
fs_ui_rect fs_ui_action_rect(int index);

/* Confirm dialog: panel and its two buttons (yes = true: "Sí (A)", false: "No (B)"). */
fs_ui_rect fs_ui_confirm_panel_rect(void);
fs_ui_rect fs_ui_confirm_button_rect(bool yes);

bool fs_ui_rect_contains(fs_ui_rect r, int x, int y);

/* Index (0..FS_UI_ACT_COUNT-1) of the action button under (x, y), or -1. */
int fs_ui_hit_action(int x, int y);

/* Maps one frame of input to an action. START -> EXIT, SELECT -> LOG, then A/X/Y/L, then a touch;
 * a disabled action (or any of the four while `busy`) is never returned. */
fs_ui_action fs_ui_pick_action(const bool enabled[FS_UI_ACT_COUNT], bool busy, uint32_t keys_down,
                               bool touched, int touch_x, int touch_y);

#endif
