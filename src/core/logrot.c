#include "core/logrot.h"

#include <stdlib.h>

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
