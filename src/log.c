#include "log.h"

#include <3ds.h>
#include <stdbool.h>

#include "core/logrot.h"
#include "fsutil.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static LightLock log_lock = 1; /* 1 = free (LightLock_Init's value): the worker (src/work.c) writes lines too */

void fs_log(const char *fmt, ...)
{
    LightLock_Lock(&log_lock);
    FILE *f = fopen(FS_LOG_PATH, "a");
    if (f == NULL) {
        LightLock_Unlock(&log_lock);
        return;
    }
    time_t now = time(NULL);
    char stamp[32] = "0000-00-00 00:00:00";
    const struct tm *tmv = gmtime(&now); /* the 3DS RTC holds local time; gmtime keeps it as is */
    if (tmv != NULL) {
        strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", tmv);
    }
    fprintf(f, "%s ", stamp);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
    LightLock_Unlock(&log_lock);
}

#define LOG_LINE_MAX 1024

/* The last `max_lines` lines of one file (each malloc'd). */
static int read_tail(FILE *f, char **lines, int max_lines)
{
    if (f == NULL || max_lines <= 0) {
        if (f) {
            fclose(f);
        }
        return 0;
    }
    int n = 0;
    char buf[LOG_LINE_MAX]; /* the longest line FirmSync writes is about 700 bytes: a message of 384 plus a path of 255 */
    while (fgets(buf, sizeof(buf), f) != NULL) {
        if (strchr(buf, '\n') == NULL && !feof(f)) { /* longer than the buffer: keep its start, drop the rest, never a second entry */
            int ch;
            while ((ch = fgetc(f)) != EOF && ch != '\n') {
            }
            fs_logline_mark_cut(buf); /* "..." at a character boundary */
        }
        buf[strcspn(buf, "\r\n")] = '\0';
        size_t blen = strlen(buf) + 1;
        char *copy = malloc(blen);
        if (copy == NULL) {
            break;
        }
        memcpy(copy, buf, blen);
        if (n == max_lines) { /* ring: drop the oldest */
            free(lines[0]);
            memmove(lines, lines + 1, sizeof(*lines) * (size_t)(max_lines - 1));
            n--;
        }
        lines[n++] = copy;
    }
    fclose(f);
    return n;
}

int fs_log_tail(char **lines, int max_lines)
{
    if (max_lines <= 0) {
        return 0;
    }
    char **cur = malloc(sizeof(*cur) * (size_t)max_lines);
    char **old = malloc(sizeof(*old) * (size_t)max_lines);
    if (cur == NULL || old == NULL) {
        free(cur);
        free(old);
        return 0;
    }
    FILE *fc = fopen(FS_LOG_PATH, "r");
    int n_cur = read_tail(fc, cur, max_lines);
    /* a log that has just rotated is short: the history is in log.old.txt */
    FILE *fo = NULL;
    if (fs_logtail_old_wanted(n_cur, max_lines) > 0) {
        fo = fopen(FS_LOG_OLD_PATH, "r");
    }
    int n_old = read_tail(fo, old, fs_logtail_old_wanted(n_cur, max_lines));
    int n = fs_logtail_merge(old, n_old, cur, n_cur, max_lines, lines);
    free(cur);
    free(old);
    return n;
}

void fs_log_free_lines(char **lines, int n)
{
    for (int i = 0; i < n; i++) {
        free(lines[i]);
    }
}
