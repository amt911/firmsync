/* What to do with each file of a new GodMode9 release inside gm9/ (spec § Política para la
 * carpeta gm9/). There is no delete action, by design: FirmSync never deletes in gm9/. */
#ifndef FIRMSYNC_CORE_GM9_POLICY_H
#define FIRMSYNC_CORE_GM9_POLICY_H

#include <stdbool.h>
#include <stdint.h>

#include "core/hash.h"

typedef enum {
    FS_GM9_COPY,      /* not on the SD: copy it */
    FS_GM9_OVERWRITE, /* on the SD, untouched since the previous release: replace it */
    FS_GM9_WRITE_NEW, /* changed by the user, or no previous state: write <file>.new, report conflict */
    FS_GM9_SKIP,      /* already identical to the new release */
} fs_gm9_action;

typedef struct {
    bool exists_on_sd;
    uint8_t sd_hash[FS_SHA256_SIZE];      /* valid when exists_on_sd */
    const uint8_t *prev_release_hash;     /* NULL: no previous state for this file */
    uint8_t new_hash[FS_SHA256_SIZE];
} fs_gm9_file_t;

fs_gm9_action fs_gm9_decide(const fs_gm9_file_t *f);

#endif
