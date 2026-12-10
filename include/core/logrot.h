/* Log rotation: when log.txt reaches the cap it becomes log.old.txt (one generation) and a new log starts. */
#ifndef FIRMSYNC_CORE_LOGROT_H
#define FIRMSYNC_CORE_LOGROT_H

#include <stdbool.h>
#include <stdint.h>

#define FS_LOG_CAP_BYTES (256u * 1024u)

/* size < 0 means the log does not exist or could not be measured: nothing to rotate. */
bool fs_logrot_needed(int64_t size, int64_t cap);

/* The log page shows the last `max` lines of log.old.txt followed by log.txt, so a log that has just rotated (a few lines
 * in log.txt) still shows the history. How many lines to read from log.old.txt once log.txt gave `n_cur`: */
int fs_logtail_old_wanted(int n_cur, int max);

/* old[0..n_old) and cur[0..n_cur) are malloc'd lines, each file in order. out[] gets the last `max` of the two joined, oldest
 * first, and returns how many (<= max). The caller owns the lines in out[]; this function frees every other line, and the
 * old[] and cur[] arrays themselves stay the caller's. */
int fs_logtail_merge(char **old, int n_old, char **cur, int n_cur, int max, char **out);

/* A log line longer than the read buffer arrives cut at buf[len]: end it with "..." (ASCII: the font may lack the ellipsis
 * character) without splitting a UTF-8 character. `buf` is NUL-terminated and at least 4 bytes long. */
void fs_logline_mark_cut(char *buf);

#endif
