#include "check.h"
#include "core/logrot.h"

int main(void)
{
    CHECK(!fs_logrot_needed(-1, FS_LOG_CAP_BYTES));
    CHECK(!fs_logrot_needed(0, FS_LOG_CAP_BYTES));
    CHECK(!fs_logrot_needed(FS_LOG_CAP_BYTES - 1, FS_LOG_CAP_BYTES));
    CHECK(fs_logrot_needed(FS_LOG_CAP_BYTES, FS_LOG_CAP_BYTES));
    CHECK(fs_logrot_needed(10 * (int64_t)FS_LOG_CAP_BYTES, FS_LOG_CAP_BYTES));
    CHECK(!fs_logrot_needed(100, 0)); /* a zero cap never rotates (no rotate-every-time loop) */
    CHECK_EQ_INT(FS_LOG_CAP_BYTES, 262144);
    return CHECK_DONE();
}
