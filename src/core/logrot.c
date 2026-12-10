#include "core/logrot.h"

#include <stdlib.h>
#include <string.h>

bool fs_logrot_needed(int64_t size, int64_t cap)
{
    return cap > 0 && size >= cap;
}

int fs_logtail_old_wanted(int n_cur, int max)
{
    return max > n_cur && n_cur >= 0 ? max - n_cur : 0;
}

int fs_logtail_merge(char **old, int n_old, char **cur, int n_cur, int max, char **out)
{
    int total = n_old + n_cur;
    int skip = total > max ? total - max : 0; /* drop the oldest */
    int n = 0;
    for (int i = 0; i < total; i++) {
        char *line = i < n_old ? old[i] : cur[i - n_old];
        if (max > 0 && i >= skip) {
            out[n++] = line;
        } else {
            free(line);
        }
    }
    return n;
}

void fs_logline_mark_cut(char *buf)
{
    size_t len = strlen(buf);
    size_t cut = len > 3 ? len - 3 : 0; /* room for the dots */
    while (cut > 0 && (((unsigned char)buf[cut]) & 0xC0u) == 0x80u) { /* back to the start of a character */
        cut--;
    }
    memcpy(buf + cut, "...", 4);
}
