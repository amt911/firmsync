/* The "several matching files: ask" picker (docs/superpowers/specs/2026-12-10-zip-apps-design.md): what is listed, and the
 * state machine behind the list on the bottom screen. Pure logic: src/ui.c only draws with these rectangles and feeds in
 * the keys, like the confirmation dialog. */
#ifndef FIRMSYNC_CORE_PICK_H
#define FIRMSYNC_CORE_PICK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/appslist.h"
#include "core/github.h"
#include "core/ui_layout.h"

#define FS_PICK_MAX_ITEMS (3 * FS_CHOICES_MAX) /* a .3dsx list, a .cia list and a .zip list */
#define FS_PICK_VISIBLE 5                      /* rows on the bottom screen */

/* What a check found for an app: every file of every format that matched more than one. */
typedef struct {
    fs_choice_kind kind;
    char name[FS_ASSET_NAME_MAX];
    uint32_t size;
    bool has_size;
} fs_pick_item;

typedef struct {
    size_t n;
    bool more; /* some list did not fit FS_CHOICES_MAX: the user has to write the name in apps.ini */
    fs_pick_item items[FS_PICK_MAX_ITEMS];
} fs_pick_set;

/* Appends the files of `c` as `kind`, as many as fit. Returns how many did not (0 = all); then set->more is true too, as
 * it is when `c` itself was cut. */
size_t fs_pick_set_add(fs_pick_set *set, fs_choice_kind kind, const fs_asset_choices *c);

/* Which format a pattern names: by its suffix. */
bool fs_pick_kind_of_pattern(const char *name, fs_choice_kind *kind);

/* ---- the list screen ---- */

/* Rows (0 .. FS_PICK_VISIBLE-1), the up and down buttons and the OK button, in bottom-screen pixels. */
fs_ui_rect fs_pick_row_rect(int visible_row);
fs_ui_rect fs_pick_up_rect(void);
fs_ui_rect fs_pick_down_rect(void);
fs_ui_rect fs_pick_ok_rect(void);

typedef struct {
    int n;                            /* items listed, 0..FS_PICK_MAX_ITEMS */
    int cursor, scroll;
    unsigned seq;                     /* marks made so far */
    unsigned mark_seq[FS_PICK_MAX_ITEMS]; /* 0 = not marked, else the order it was marked in */
} fs_pick_state;

typedef enum { FS_PICK_EV_NONE = 0, FS_PICK_EV_CONFIRM, FS_PICK_EV_CANCEL } fs_pick_event;

void fs_pick_init(fs_pick_state *s, int n);
int fs_pick_marked(const fs_pick_state *s);
/* One frame. A toggles the mark under the cursor, D-pad up/down move (left/right a page), a tap on a row moves the
 * cursor there and toggles it, the arrow buttons move the cursor; START or a tap on OK confirms but only with something
 * marked; B cancels, and wins over everything else in the same frame. `down` and `repeat` are FS_UI_KEY_* bits; `touched`
 * means a touch began this frame. */
fs_pick_event fs_pick_step(fs_pick_state *s, uint32_t down, uint32_t repeat, bool touched, int tx, int ty);

/* The marks in the order they were made, as fs_appslist_apply_picks takes them. Returns how many (at most `cap`). */
size_t fs_pick_marks(const fs_pick_state *s, const fs_pick_set *set, fs_pick_mark *out, size_t cap);

#endif
