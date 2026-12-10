/* Log rotation: when log.txt reaches the cap it becomes log.old.txt (one generation) and a new log starts. */
#ifndef FIRMSYNC_CORE_LOGROT_H
#define FIRMSYNC_CORE_LOGROT_H

#include <stdbool.h>
#include <stdint.h>

#define FS_LOG_CAP_BYTES (256u * 1024u)

/* size < 0 means the log does not exist or could not be measured: nothing to rotate. */
bool fs_logrot_needed(int64_t size, int64_t cap);

#endif
