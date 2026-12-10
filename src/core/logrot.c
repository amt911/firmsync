#include "core/logrot.h"

bool fs_logrot_needed(int64_t size, int64_t cap)
{
    return cap > 0 && size >= cap;
}

int fs_logtail_merge(char *const *old, int n_old, char *const *cur, int n_cur, int max, char **out)
{
    if (max <= 0) {
        return 0;
    }
    int total = n_old + n_cur;
    int skip = total > max ? total - max : 0; /* drop the oldest */
    int n = 0;
    for (int i = skip; i < total; i++) {
        out[n++] = i < n_old ? old[i] : cur[i - n_old];
    }
    return n;
}
