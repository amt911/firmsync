/* Helpers that keep a message with a path readable: a long path is shortened in the middle, so the hint after it is never cut. */
#ifndef FIRMSYNC_CORE_MSGFMT_H
#define FIRMSYNC_CORE_MSGFMT_H

#include <stdbool.h>
#include <stddef.h>

#include "core/i18n.h"

/* The longest a path may be inside a message (including the NUL). The full path is in log.txt. */
#define FS_MSG_PATH_MAX 80

/* Every buffer a message passes through (safe-write error, the "stopped at" wrapper, app->message) has this size, so no step
 * cuts what the one before built. fs_msg_stopped's worst case, three 255-byte paths, is tested to fit with room to spare. */
#define FS_MSG_MAX 768

/* Copies `path` into out[cap] (cap >= 16); a path that does not fit keeps its start and its end around "...". */
void fs_msg_short_path(const char *path, char *out, size_t cap);

/* The same, for a path that is `base` plus a suffix (".tmp", ".bak"): if `path` starts with `base` it is shown as the shortened
 * base plus the suffix, so a path and its path.tmp never appear in two different forms. out[cap], cap >= FS_MSG_PATH_MAX + 8. */
void fs_msg_short_path_of(const char *base, const char *path, char *out, size_t cap);

/* "STOPPED: <path> is MISSING. Rename <tmp> to <path> (GodMode9 or a PC). Old file: <bak>. Full paths: log.txt." in out[n]
 * (n >= FS_MSG_MAX); the paths are shortened consistently and the old file's name is always in the text. */
void fs_msg_stopped(fs_lang lang, const char *path, const char *tmp, const char *bak, char *out, size_t n);

/* The log line that goes with it: the format has three %s for the FULL path, the old file and the verified new file, in that order. */
const char *fs_msg_stopped_log_fmt(fs_lang lang);

/* What the app shows for a failed safe write of `dest`: the STOPPED text as it is (it names the path itself), any other reason as
 * "<shortened dest>: <why>". out[n], n >= FS_MSG_MAX. */
void fs_msg_write_failed(const char *dest, const char *why, char *out, size_t n);

/* A message longer than this does not fit the one-line message area. */
#define FS_MSG_LINE_MAX 64

/* Should the full-screen, wrapped copy of the message be shown now? Only an error longer than the line, and only once per message:
 * `seq` counts every message the app says (bumped by say()), `shown_seq` is the last one already shown in full. A repeat of the
 * same text is a new message and has a new seq. */
bool fs_msg_show_long(bool is_error, size_t len, unsigned seq, unsigned shown_seq);

#endif
