#include "core/pick.h"

#include <string.h>

_Static_assert(FS_PICK_VISIBLE == FS_UI_APPS_VISIBLE, "the picker scrolls like the Apps list");

size_t fs_pick_set_add(fs_pick_set *set, fs_choice_kind kind, const fs_asset_choices *c)
{
    size_t dropped = 0;
    if (c->more) {
        set->more = true;
    }
    for (size_t i = 0; i < c->n; i++) {
        if (set->n >= FS_PICK_MAX_ITEMS) {
            dropped++;
            continue;
        }
        fs_pick_item *it = &set->items[set->n++];
        it->kind = kind;
        memcpy(it->name, c->items[i].name, sizeof(it->name));
        it->size = c->items[i].size;
        it->has_size = c->items[i].has_size;
    }
    if (dropped > 0) {
        set->more = true;
    }
    return dropped;
}

bool fs_pick_kind_of_pattern(const char *name, fs_choice_kind *kind)
{
    if (name == NULL) {
        return false;
    }
    if (fs_path_has_suffix(name, ".3dsx")) {
        *kind = FS_CHOICE_3DSX;
    } else if (fs_path_has_suffix(name, ".cia")) {
        *kind = FS_CHOICE_CIA;
    } else if (fs_path_has_suffix(name, ".zip") || fs_path_has_suffix(name, ".7z")) {
        *kind = FS_CHOICE_ZIP;
    } else {
        return false;
    }
    return true;
}

/* Rows 29 px apart from y = 32 (27 px high: a stylus tip fits); below them the arrows and OK, above the bottom bar (y = 208). */
fs_ui_rect fs_pick_row_rect(int visible_row)
{
    fs_ui_rect r = {0, 0, 0, 0};
    if (visible_row >= 0 && visible_row < FS_PICK_VISIBLE) {
        r.x = 10;
        r.y = 32 + 29 * visible_row;
        r.w = 300;
        r.h = 27;
    }
    return r;
}

fs_ui_rect fs_pick_up_rect(void)
{
    fs_ui_rect r = {104, 178, 40, 26};
    return r;
}

fs_ui_rect fs_pick_down_rect(void)
{
    fs_ui_rect r = {148, 178, 40, 26};
    return r;
}

fs_ui_rect fs_pick_ok_rect(void)
{
    fs_ui_rect r = {196, 178, 114, 26};
    return r;
}

void fs_pick_init(fs_pick_state *s, int n)
{
    memset(s, 0, sizeof(*s));
    s->n = n < 0 ? 0 : n > FS_PICK_MAX_ITEMS ? FS_PICK_MAX_ITEMS : n;
}

int fs_pick_marked(const fs_pick_state *s)
{
    int k = 0;
    for (int i = 0; i < s->n; i++) {
        k += s->mark_seq[i] != 0 ? 1 : 0;
    }
    return k;
}

static void toggle(fs_pick_state *s, int i)
{
    if (i < 0 || i >= s->n) {
        return;
    }
    s->mark_seq[i] = s->mark_seq[i] != 0 ? 0 : ++s->seq;
}

fs_pick_event fs_pick_step(fs_pick_state *s, uint32_t down, uint32_t repeat, bool touched, int tx, int ty)
{
    if (down & FS_UI_KEY_B) {
        return FS_PICK_EV_CANCEL; /* wins over everything else of the frame */
    }
    if (((down & FS_UI_KEY_START) || (touched && fs_ui_rect_contains(fs_pick_ok_rect(), tx, ty))) && fs_pick_marked(s) > 0) {
        return FS_PICK_EV_CONFIRM;
    }
    if (down & FS_UI_KEY_A) {
        toggle(s, s->cursor);
    }
    if (repeat & FS_UI_KEY_DUP) {
        s->cursor = fs_ui_select_move(s->cursor, s->n, -1);
    }
    if (repeat & FS_UI_KEY_DDOWN) {
        s->cursor = fs_ui_select_move(s->cursor, s->n, 1);
    }
    if (down & FS_UI_KEY_DLEFT) {
        s->cursor = fs_ui_select_move(s->cursor, s->n, -FS_PICK_VISIBLE);
    }
    if (down & FS_UI_KEY_DRIGHT) {
        s->cursor = fs_ui_select_move(s->cursor, s->n, FS_PICK_VISIBLE);
    }
    if (touched) {
        if (fs_ui_rect_contains(fs_pick_up_rect(), tx, ty)) {
            s->cursor = fs_ui_select_move(s->cursor, s->n, -1);
        } else if (fs_ui_rect_contains(fs_pick_down_rect(), tx, ty)) {
            s->cursor = fs_ui_select_move(s->cursor, s->n, 1);
        }
        for (int k = 0; k < FS_PICK_VISIBLE; k++) {
            if (fs_ui_rect_contains(fs_pick_row_rect(k), tx, ty) && s->scroll + k < s->n) {
                s->cursor = s->scroll + k;
                toggle(s, s->cursor);
            }
        }
    }
    s->scroll = fs_ui_apps_scroll(s->cursor, s->scroll, s->n);
    return FS_PICK_EV_NONE;
}

size_t fs_pick_marks(const fs_pick_state *s, const fs_pick_set *set, fs_pick_mark *out, size_t cap)
{
    size_t n = 0;
    /* by the order of marking: the smallest sequence number not taken yet */
    unsigned last = 0;
    while (n < cap) {
        int best = -1;
        for (int i = 0; i < s->n && (size_t)i < set->n; i++) {
            if (s->mark_seq[i] > last && (best < 0 || s->mark_seq[i] < s->mark_seq[best])) {
                best = i;
            }
        }
        if (best < 0) {
            break;
        }
        out[n].kind = set->items[best].kind;
        memcpy(out[n].name, set->items[best].name, sizeof(out[n].name));
        n++;
        last = s->mark_seq[best];
    }
    return n;
}
