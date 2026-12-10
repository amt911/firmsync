/* Log rotation: when log.txt reaches the cap it becomes log.old.txt (one generation) and a new log starts. */
#ifndef FIRMSYNC_CORE_LOGROT_H
#define FIRMSYNC_CORE_LOGROT_H

#include <stdbool.h>
#include <stdint.h>

#define FS_LOG_CAP_BYTES (256u * 1024u)

/* size < 0 means the log does not exist or could not be measured: nothing to rotate. */
bool fs_logrot_needed(int64_t size, int64_t cap);

/* The log page shows the last `max` lines of log.old.txt followed by log.txt, so a log that has just rotated (a few lines
 * in log.txt) still shows the history. old[0..n_old) and cur[0..n_cur) are each in file order (at most `max` kept by the
 * caller); out[] gets the last `max` of the two joined, oldest first. Returns how many (<= max). Pointers are copied, not the
 * text. */
int fs_logtail_merge(char *const *old, int n_old, char *const *cur, int n_cur, int max, char **out);

#endif
