/* citro2d front end (style "A · Noche"). Owns the GPU, fonts and textures; the app owns the model. */
#ifndef FIRMSYNC_UI_UI_H
#define FIRMSYNC_UI_UI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/notes.h"
#include "app.h"
#include "core/pick.h"
#include "core/ui_layout.h"
#include "ui/model.h"

typedef struct fs_ui fs_ui; /* opaque */

/* NULL on failure (the caller then falls back to the text console). `why` (may be NULL) receives a
 * static string naming the step that failed, for the log / the fallback screen. */
fs_ui *fs_ui_init(const char **why);
void fs_ui_exit(fs_ui *ui);
/* Loads the bundled UI fonts from romfs:/fonts: call it once romfsInit succeeded (not before). A failure is logged once and
 * every string then uses the console's system font; a string with a character the bundled font lacks always does. */
void fs_ui_load_fonts(fs_ui *ui);

/* Draws one frame of the main screens (top: header + cards + footer; bottom: actions + message
 * or progress bar). Call once per loop iteration. */
void fs_ui_draw(fs_ui *ui, const fs_ui_model *m);

/* Maps this frame's input to an action: A/X/Y/L or a touch on an ENABLED action button, SELECT
 * (log), START (exit), R or the language chip (toggle), D-pad left/right or a tap on a page tab
 * (pages), D-pad up/down (SELECT_UP / SELECT_DOWN; the app owns the selection). Disabled actions are never returned.
 * FS_UI_ACT_EXIT, FS_UI_ACT_LOG and FS_UI_ACT_TOGGLE_LANG are returned even while a progress bar
 * is shown: the APP must not quit mid-write (it refuses or asks first). `touched` means a touch
 * began this frame. */
fs_ui_action fs_ui_poll(const fs_ui_model *m, uint32_t keys_down, bool touched, int touch_x, int touch_y);

/* Records a press of `act` (and the time): its control is drawn pressed for FS_ANIM_PRESS_MS. True when `act` has a
 * control on screen (the four action buttons, the two tabs, the language chip, the Universal-DB chip, the FirmSync
 * update chip): the caller draws one frame before running the action. */
bool fs_ui_press(fs_ui *ui, fs_ui_action act);

/* Modal confirmation on the bottom screen over the main screens: title, up to 6 lines (file,
 * destination, hash...), "Yes (A)" / "No (B)" buttons (touchable; labels follow m->lang). Safe by
 * design: it accepts only after ~0.5 s with every key released once, a touch counts only when it
 * starts and ends inside "Yes", and the guard restarts after HOME/sleep (see core/ui_layout.h).
 * `lines` may be NULL when nlines <= 0. `danger` draws it in the warning
 * colour (NAND writes). Runs its own aptMainLoop loop; returns false on B, on "No" or if the app
 * is closing. */
bool fs_ui_confirm(fs_ui *ui, const fs_ui_model *m, const char *title, const char *const *lines,
                   int nlines, bool danger);

/* The same, with a 48 px Universal-DB icon left of the title (`icon` NULL or not shown: none). */
bool fs_ui_confirm_icon(fs_ui *ui, const fs_ui_model *m, const char *title, const char *const *lines, int n, bool danger,
                        const fs_ui_icon *icon);

/* fs_ui_confirm with a third button, "What's new" (X): `notes` as plain text (without text: that is said) on a page of its own
 * under `heading`; B comes back to the question, whose guard starts again. Reading them is never an answer. */
bool fs_ui_confirm_notes(fs_ui *ui, const fs_ui_model *m, const char *title, const char *const *lines, int n, bool danger,
                         const char *heading, const fs_notes *notes);

/* The three-answer question for kept settings that differ on the SD and in extras: "Use saved (A)" (FIRST), "Keep this console's
 * (X)" (SECOND), "Later (B)" (LATER). Same guard as fs_ui_confirm (A and X need ~0.5 s and a full release; a touch must begin and
 * end in the same button); B, the Later button and closing the app answer LATER, which chooses nothing. */
fs_ui_choice_result fs_ui_ask_keep(fs_ui *ui, const fs_ui_model *m, const char *title, const char *const *lines, int n);

/* Loads Universal-DB's `n` icon sheets (already checked by fs_t3x_check) into the GPU, in order. The caller may free its buffers
 * right after. False (nothing kept): not enough linear memory, or a sheet that citro2d refuses; icons are then placeholders. */
bool fs_ui_icons_load(fs_ui *ui, fs_lang lang, const fs_udb_sheet *s, int n);
/* Frees them after the GPU is idle; harmless when none are loaded. */
void fs_ui_icons_free(fs_ui *ui);

/* Full-screen log viewer: up/down (D-pad, circle pad) and touch drag scroll, B returns. */
void fs_ui_show_log(fs_ui *ui, const fs_ui_model *m, const char *const *lines, int nlines);

/* Results list on both screens (top: rows like the Apps page, bottom: hint and "n / total"): D-pad up/down
 * (held repeats) and left/right (a page), A picks, B goes back. Returns the picked index, or -1 on B or when
 * the app is closing. `footer` (may be NULL) is a short line under the counter ("12 more results..."). */
int fs_ui_pick_list(fs_ui *ui, const fs_ui_model *m, const char *title, const fs_ui_app_row *rows, int n,
                    const char *footer);

/* The several-files picker (core/pick.h): the candidate files as rows on the bottom screen, touchable (a tap marks) or with
 * the D-pad and A; START or OK installs the marks, B cancels. `st` must be fs_pick_init'd for set->n; it holds the marks.
 * True = confirmed with at least one mark; false = cancelled or the app is closing. */
bool fs_ui_pick_files(fs_ui *ui, const fs_ui_model *m, const char *app_name, const fs_pick_set *set, fs_pick_state *st);

/* Opens the system keyboard (swkbd) with a hint text; the answer is copied to `out` (UTF-8, cap bytes).
 * False when cancelled or empty. With -DFIRMSYNC_TEST_QUERY="text" (emulator tests only) it answers that text. */
bool fs_ui_text_input(fs_ui *ui, const char *hint, char *out, size_t cap);

#endif
