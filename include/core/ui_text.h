/* Pure text helpers of the UI: the two-language table of fixed labels and string sanitising.
 * Host-tested; src/ui.c only measures and draws. */
#ifndef FIRMSYNC_CORE_UI_TEXT_H
#define FIRMSYNC_CORE_UI_TEXT_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    FS_STR_ACTIONS_TITLE = 0,
    FS_STR_ACTIONS_HINT,
    FS_STR_BTN_CHECK_1,
    FS_STR_BTN_CHECK_2,
    FS_STR_BTN_LUMA_1,
    FS_STR_BTN_LUMA_2,
    FS_STR_BTN_SYNC_1,
    FS_STR_BTN_SYNC_2,
    FS_STR_BTN_GM9_1,
    FS_STR_BTN_GM9_2,
    FS_STR_BAR_LOG,
    FS_STR_BAR_EXIT,
    FS_STR_YES,
    FS_STR_NO,
    FS_STR_LOG_TITLE,
    FS_STR_LOG_HINT_SCROLL,
    FS_STR_LOG_HINT_DRAG,
    FS_STR_LOG_HINT_BACK,
    FS_STR_LOG_BAR_BACK,
    FS_STR_LOG_RANGE,   /* printf: "%d %d %d" = first, last, total log lines */
    FS_STR_LOG_CUT_OLDER, /* row shown when older log lines do not fit the display list */
    FS_STR_LOG_CUT_NEWER, /* row shown when the end of a text does not fit (the notes page) */
    FS_STR_NOTES_BTN,     /* two rows, "|" between them */
    FS_STR_NOTES_NONE,
    FS_STR_NOTES_NO_TEXT, /* there are notes, but only pictures (or no memory to read them) */
    FS_STR_LOG_CUT_REST,  /* row shown when the rest of a very long log line does not fit */
    FS_STR_LOG_NO_MEMORY, /* the log page's one row when its buffers cannot be allocated */
    FS_STR_CHARGING,    /* printf: "%d" = percent */
    /* Milestone 4: X and L only download into tmp/ (the "Update" labels above return with install). */
    FS_STR_BTN_DL_LUMA_1,
    FS_STR_BTN_DL_LUMA_2,
    FS_STR_BTN_DL_GM9_1,
    FS_STR_BTN_DL_GM9_2,
    FS_STR_TAB_FIRMWARE,
    FS_STR_TAB_APPS,
    FS_STR_APPS_HINT,
    FS_STR_BTN_SEARCH_1,
    FS_STR_BTN_SEARCH_2,
    FS_STR_BTN_ALL_1,
    FS_STR_BTN_ALL_2,
    FS_STR_BTN_UPD_ALL_1,
    FS_STR_BTN_UPD_ALL_2,
    FS_STR_CHIP_UDB_ON,
    FS_STR_CHIP_UDB_OFF,
    FS_STR_APPS_HINT_REMOVE,
    FS_STR_LIST_HINT,
    FS_STR_CHIP_SELF,
    FS_STR_PICK_OK,
    FS_STR_PICK_HINT,
    FS_STR_PICK_BAR,
    FS_STR_CHOICE_FIRST, /* "label|(key)": the label on the first row, the key under it */
    FS_STR_CHOICE_SECOND,
    FS_STR_CHOICE_LATER,
    FS_STR_COUNT
} fs_ui_str;

/* lang 0 = English, 1 = Spanish; any other value gives English. Never NULL for a valid id; an
 * invalid id gives "". */
const char *fs_ui_text(int lang, int id);

/* Copies `in` to `out` (capacity `cap`, always NUL-terminated if cap > 0): control characters
 * (< 0x20, 0x7F, including '\n' and '\t') become spaces, and the copy is cut on a UTF-8
 * boundary. NULL `in` gives "". Returns the length written. */
size_t fs_ui_sanitize(const char *in, char *out, size_t cap);

/* Removes the last UTF-8 character of `s`; false if it was already empty. */
bool fs_ui_utf8_pop(char *s);

#endif
