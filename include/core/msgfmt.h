/* Helpers that keep a message with a path readable: a long path is shortened in the middle, so the hint after it is never cut. */
#ifndef FIRMSYNC_CORE_MSGFMT_H
#define FIRMSYNC_CORE_MSGFMT_H

#include <stdbool.h>
#include <stddef.h>

#include "core/i18n.h"

/* The longest a path may be inside a message (including the NUL). The full path is in log.txt. */
#define FS_MSG_PATH_MAX 80

/* Copies `path` into out[cap] (cap >= 16); a path that does not fit keeps its start and its end around "...". */
void fs_msg_short_path(const char *path, char *out, size_t cap);

/* "STOPPED: <path> is MISSING. Rename <tmp> to <path> (GodMode9 or a PC). Old file: <bak>." in out[n]; the paths are shortened
 * and the text always ends with the old file's name, whatever the lengths. */
void fs_msg_stopped(fs_lang lang, const char *path, const char *tmp, const char *bak, char *out, size_t n);

/* A message longer than this does not fit the one-line message area. */
#define FS_MSG_LINE_MAX 64

/* Should the full-screen, wrapped copy of the message be shown now? Only an error longer than the line, and only once per message:
 * `seq` counts every message the app says (bumped by say()), `shown_seq` is the last one already shown in full. A repeat of the
 * same text is a new message and has a new seq. */
bool fs_msg_show_long(bool is_error, size_t len, unsigned seq, unsigned shown_seq);

#endif
