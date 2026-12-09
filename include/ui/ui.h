/* citro2d front end (style "A · Noche"). Owns the GPU, fonts and textures; the app owns the model. */
#ifndef FIRMSYNC_UI_UI_H
#define FIRMSYNC_UI_UI_H

#include <stdbool.h>
#include <stdint.h>

#include "ui/model.h"

typedef struct fs_ui fs_ui; /* opaque */

fs_ui *fs_ui_init(void);  /* NULL on failure (the caller then falls back to the text console) */
void fs_ui_exit(fs_ui *ui);

/* Draws one frame of the main screens (top: header + cards + footer; bottom: actions + message
 * or progress bar). Call once per loop iteration. */
void fs_ui_draw(fs_ui *ui, const fs_ui_model *m);

/* Maps this frame's input to an action: A/X/Y/L or a touch on an ENABLED action button, SELECT
 * (log), START (exit). Disabled actions are never returned. */
fs_ui_action fs_ui_poll(const fs_ui_model *m, uint32_t keys_down, bool touched, int touch_x, int touch_y);

/* Modal confirmation on the bottom screen over the main screens: title, up to 6 lines (file,
 * destination, hash...), "Sí (A)" / "No (B)" buttons (touchable). `danger` draws it in the warning
 * colour (NAND writes). Runs its own aptMainLoop loop; returns false on B, on "No" or if the app
 * is closing. */
bool fs_ui_confirm(fs_ui *ui, const fs_ui_model *m, const char *title, const char *const *lines,
                   int nlines, bool danger);

/* Full-screen log viewer: up/down (D-pad, circle pad) and touch drag scroll, B returns. */
void fs_ui_show_log(fs_ui *ui, const fs_ui_model *m, const char *const *lines, int nlines);

#endif
