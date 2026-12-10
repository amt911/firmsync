#include "core/logrot.h"

bool fs_logrot_needed(int64_t size, int64_t cap)
{
    return cap > 0 && size >= cap;
}
