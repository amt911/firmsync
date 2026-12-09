/* sdmc:/3ds/firmsync/log.txt: append-only. The one file not written through fs_safe_write
 * (AGENTS.md: it is FirmSync's own log, and the safe-write function itself logs into it). */
#ifndef FIRMSYNC_LOG_H
#define FIRMSYNC_LOG_H

#define FS_LOG_PATH "sdmc:/3ds/firmsync/log.txt"

/* Appends one timestamped line ("2026-12-09 16:42:01 ..."). Never fails loudly: a broken SD
 * shows up in the operation that needed it. */
void fs_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* Reads the last `max_lines` lines into lines[] (each malloc'd, NUL-terminated). Returns how many;
 * free them with fs_log_free_lines. */
int fs_log_tail(char **lines, int max_lines);
void fs_log_free_lines(char **lines, int n);

#endif
