#include "luma.h"

#include <3ds.h>
#include <stdlib.h>

#include "core/firm.h"
#include "fsutil.h"

bool fs_luma_running_version(fs_version_t *out)
{
    s64 packed = 0;
    Result rc = svcGetSystemInfo(&packed, 0x10000, 0);
    if (R_FAILED(rc) || packed == 0) {
        return false;
    }
    *out = fs_version_from_luma((uint32_t)packed);
    return true;
}

bool fs_file_version(const char *path, const char *prefix, fs_version_t *out)
{
    uint8_t *data = NULL;
    size_t len = 0;
    if (!fs_read_file(path, FS_FIRM_MAX_SIZE, &data, &len)) {
        return false;
    }
    bool ok = fs_find_version_after(data, len, prefix, out);
    free(data);
    return ok;
}
