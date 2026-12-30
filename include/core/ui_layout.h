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
#define FS_UI_KEY_DRIGHT (1u << 4)
#define FS_UI_KEY_DLEFT  (1u << 5)
#define FS_UI_KEY_DUP    (1u << 6)
#define FS_UI_KEY_DDOWN  (1u << 7)
#define FS_UI_KEY_SELECT (1u << 2)
#define FS_UI_KEY_START  (1u << 3)
#define FS_UI_KEY_R      (1u << 8)
#define FS_UI_KEY_TOUCH  (1u << 20)
#define FS_UI_KEY_L      (1u << 9)
#define FS_UI_KEY_X      (1u << 10)
#define FS_UI_KEY_Y      (1u << 11)

/* Action buttons, 2x2 grid in the order of fs_ui_action: A (top left), X (top right),
 * Y (bottom left), L (bottom right). Out-of-range index: empty rectangle. */
fs_ui_rect fs_ui_action_rect(int index);

/* Confirm dialog: panel and its two buttons (yes = true: "Sí (A)", false: "No (B)"). */
fs_ui_rect fs_ui_confirm_panel_rect(void);
fs_ui_rect fs_ui_confirm_button_rect(bool yes);

/* Page tabs on the bottom screen (0 = Firmware, 1 = Apps); empty rectangle for other indexes. */
fs_ui_rect fs_ui_tab_rect(int index);

/* Apps page: the Universal-DB on/off chip (right of the tabs; replaces the page hint). */
fs_ui_rect fs_ui_browser_chip_rect(void);
/* Apps page only, not while `busy`: B -> REMOVE, a touch on the chip -> TOGGLE_BROWSER, else NONE.
 * fs_ui_poll tries this before fs_ui_pick_action when the Apps page is shown. */
fs_ui_action fs_ui_pick_apps_extra(bool busy, uint32_t keys_down, bool touched, int touch_x, int touch_y);

/* Firmware page: the "Update FirmSync" chip (same place as the Apps page's Universal-DB chip). Touchable only while shown
 * (`chip_shown`) and not `busy`: a touch on it -> SELF_UPDATE, else NONE. fs_ui_poll tries this on the Firmware page. */
fs_ui_rect fs_ui_self_chip_rect(void);
fs_ui_action fs_ui_pick_self(bool busy, bool chip_shown, bool touched, int touch_x, int touch_y);

/* While an operation runs (the progress callbacks read the input): D-pad left/right or a touch on a tab -> PAGE_*,
 * D-pad up/down -> SELECT_*, anything else -> NONE. Never EXIT, LOG, TOGGLE_LANG or an action: nothing starts mid-operation,
 * the log viewer is modal and the language switch writes config.ini. B is the caller's (cancel). */
fs_ui_action fs_ui_pick_busy(uint32_t keys_down, bool touched, int touch_x, int touch_y);

/* The keys of this scan (`down`, HID's keys pressed now) plus D-pad up and down from `repeat` (HID's keys down again while held):
 * holding up or down goes on through the Apps list, and nothing else repeats. */
uint32_t fs_ui_nav_keys(uint32_t down, uint32_t repeat);

/* Apps page: rows visible at once on the top screen, selection and scrolling. */
#define FS_UI_APPS_VISIBLE 5
/* selected + delta, clamped to 0..napps-1 (no wrap); 0 when there are no apps. */
int fs_ui_select_move(int selected, int napps, int delta);
/* First visible row so that `selected` is inside the window, moving `scroll` as little as possible. */
int fs_ui_apps_scroll(int selected, int scroll, int napps);

/* Language chip ("EN | ES") in the bottom bar: touch it (or press R) to switch language. */
fs_ui_rect fs_ui_lang_chip_rect(void);

/* Menu sounds chip (a note) right of the language chip. Not while `busy`: the switch writes config.ini. */
fs_ui_rect fs_ui_sound_chip_rect(void);
fs_ui_action fs_ui_pick_sound(bool busy, bool touched, int touch_x, int touch_y); /* TOGGLE_SOUND or NONE */

bool fs_ui_rect_contains(fs_ui_rect r, int x, int y);

/* Index (0..FS_UI_ACT_COUNT-1) of the action button under (x, y), or -1. */
int fs_ui_hit_action(int x, int y);

/* Maps one frame of input to an action. START -> EXIT, SELECT -> LOG, R or the language chip ->
 * TOGGLE_LANG (these stay available while `busy`), then (not while `busy`) D-pad left/right (pages), up/down (selection), A/X/Y/L, then a touch on a tab or a button; a
 * disabled action (or any of the four while `busy`) is never returned. */
fs_ui_action fs_ui_pick_action(const bool enabled[FS_UI_ACT_COUNT], bool busy, uint32_t keys_down,
                               bool touched, int touch_x, int touch_y);

/* ---- confirm dialog decision logic -------------------------------------------------------------
 * Pure state machine behind fs_ui_confirm. The default is "No". "Yes" needs the dialog to have been
 * shown for FS_UI_CONFIRM_ARM_FRAMES steps AND every key (touch included) to have been released
 * once since it opened (or since the app resumed from HOME/sleep); a touch counts only when it
 * began AND ended inside the Yes button (acts on release). B and "No" always work. */
#define FS_UI_CONFIRM_ARM_FRAMES 30

typedef enum { FS_UI_CONFIRM_NONE = 0, FS_UI_CONFIRM_YES, FS_UI_CONFIRM_NO, FS_UI_CONFIRM_NOTES } fs_ui_confirm_result;

typedef struct {
    int frames;       /* steps since open / resume */
    bool released;    /* all keys were up at some step since open / resume */
    bool was_touched; /* touch state of the previous step */
    int begin_region; /* where the current touch began: 0 none/ignored, 1 yes, 2 no */
    bool begin_armed; /* the dialog was already armed when that touch began (Yes needs it) */
    int last_x, last_y;
} fs_ui_confirm_state;

void fs_ui_confirm_init(fs_ui_confirm_state *s);
/* Call when the app comes back from HOME or sleep: restarts the guard. */
void fs_ui_confirm_resume(fs_ui_confirm_state *s);
bool fs_ui_confirm_armed(const fs_ui_confirm_state *s);
/* One frame. keys_*: FS_UI_KEY_* bits (`keys_held` must include the touch bit as `touched`). */
fs_ui_confirm_result fs_ui_confirm_step(fs_ui_confirm_state *s, uint32_t keys_down,
                                        uint32_t keys_held, bool touched, int touch_x, int touch_y);

/* ---- three-answer dialog (kept settings that differ) -------------------------------------------
 * Same guard as the confirm dialog (it shares fs_ui_confirm_state): "first" (A) and "second" (X)
 * need FS_UI_CONFIRM_ARM_FRAMES steps and one full release, and a touch on them must begin and end
 * inside the same button, armed at its start. "Later" (B, or its button) works at once and never
 * chooses for the user. */
typedef enum { FS_UI_CHOICE_NONE = 0, FS_UI_CHOICE_FIRST, FS_UI_CHOICE_SECOND, FS_UI_CHOICE_LATER } fs_ui_choice_result;

/* which: 0 first, 1 second, 2 later; other: empty rectangle. Inside fs_ui_confirm_panel_rect(). */
fs_ui_rect fs_ui_choice_button_rect(int which);
fs_ui_choice_result fs_ui_choice_step(fs_ui_confirm_state *s, uint32_t keys_down, uint32_t keys_held,
                                      bool touching, int tx, int ty);

/* The confirm dialog with a third button in the middle, "What's new" (X, FS_UI_CONFIRM_NOTES): fs_ui_choice_step's guard and buttons,
 * A or the first = Yes, B or the third = No. The notes are not an answer: the caller shows them, calls fs_ui_confirm_resume and goes on. */
fs_ui_confirm_result fs_ui_confirm_step_notes(fs_ui_confirm_state *s, uint32_t keys_down, uint32_t keys_held,
                                              bool touching, int tx, int ty);

#endif
