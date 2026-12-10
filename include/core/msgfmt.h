/* Helpers that keep a message with a path readable: a long path is shortened in the middle, so the hint after it is never cut. */
#ifndef FIRMSYNC_CORE_MSGFMT_H
#define FIRMSYNC_CORE_MSGFMT_H

#include <stddef.h>

#include "core/i18n.h"

/* The longest a path may be inside a message (including the NUL). The full path is in log.txt. */
#define FS_MSG_PATH_MAX 80

/* Copies `path` into out[cap] (cap >= 16); a path that does not fit keeps its start and its end around "...". */
void fs_msg_short_path(const char *path, char *out, size_t cap);

/* "STOPPED: <path> is MISSING. Rename <tmp> to <path> (GodMode9 or a PC). Old file: <bak>." in out[n]; the paths are shortened
 * and the text always ends with the old file's name, whatever the lengths. */
void fs_msg_stopped(fs_lang lang, const char *path, const char *tmp, const char *bak, char *out, size_t n);

#endif
