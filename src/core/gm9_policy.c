#include "core/gm9_policy.h"

#include <string.h>

fs_gm9_action fs_gm9_decide(const fs_gm9_file_t *f)
{
    if (!f->exists_on_sd) {
        return FS_GM9_COPY;
    }
    if (memcmp(f->sd_hash, f->new_hash, FS_SHA256_SIZE) == 0) {
        return FS_GM9_SKIP;
    }
    if (f->prev_release_hash != NULL && memcmp(f->sd_hash, f->prev_release_hash, FS_SHA256_SIZE) == 0) {
        return FS_GM9_OVERWRITE;
    }
    return FS_GM9_WRITE_NEW;
}
