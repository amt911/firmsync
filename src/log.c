#include "log.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void fs_log(const char *fmt, ...)
{
    FILE *f = fopen(FS_LOG_PATH, "a");
    if (f == NULL) {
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
}

int fs_log_tail(char **lines, int max_lines)
{
    FILE *f = fopen(FS_LOG_PATH, "r");
    if (f == NULL || max_lines <= 0) {
        if (f) {
            fclose(f);
        }
        return 0;
    }
    int n = 0;
    char buf[512];
    while (fgets(buf, sizeof(buf), f) != NULL) {
        buf[strcspn(buf, "\r\n")] = '\0';
        size_t blen = strlen(buf) + 1;
        char *copy = malloc(blen);
        if (copy != NULL) {
            memcpy(copy, buf, blen);
        }
        if (copy == NULL) {
            break;
        }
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

void fs_log_free_lines(char **lines, int n)
{
    for (int i = 0; i < n; i++) {
        free(lines[i]);
    }
}
