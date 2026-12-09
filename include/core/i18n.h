/* Interface language: English by default, Spanish on request (AGENTS.md § User decisions). */
#ifndef FIRMSYNC_CORE_I18N_H
#define FIRMSYNC_CORE_I18N_H

typedef enum { FS_LANG_EN = 0, FS_LANG_ES = 1 } fs_lang;

/* Picks the string of the current language; anything but Spanish is English. A macro, not a
 * function, so that gcc still checks both literals when the result is a printf format. */
#define FS_TR(lang, en, es) ((lang) == FS_LANG_ES ? (es) : (en))

#endif
