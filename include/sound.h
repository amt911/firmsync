/* Plays the menu sounds (core/ui_sound.h) through NDSP. Main thread only. */
#ifndef FIRMSYNC_SOUND_H
#define FIRMSYNC_SOUND_H

#include <stdbool.h>

#include "core/i18n.h"
#include "core/ui_sound.h"

/* Turns the sounds on or off. NDSP starts the first time they are on; it needs sdmc:/3ds/dspfirm.cdc. When it cannot start, one
 * log line says why, everything stays silent, and turning them on again tries again. */
void fs_sound_set(bool on, fs_lang lang);
/* Starts `c` and returns at once. FS_CUE_NONE, sounds off or no NDSP: nothing. */
void fs_sound_play(fs_cue c);
void fs_sound_exit(void);

#endif
