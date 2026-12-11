/* Pure helpers of the check-progress screen: step count, per-step label, cancel summary, bar and spinner. */
#ifndef FIRMSYNC_CORE_CHECK_PROGRESS_H
#define FIRMSYNC_CORE_CHECK_PROGRESS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/i18n.h"

/* Steps of a check: Luma3DS and GodMode9 (comps_enabled of them), each enabled app, FirmSync itself when counted. */
int fs_check_total(int comps_enabled, int apps_enabled, bool self_counted);

/* "Checking <name> (<done>/<total>)…"; done is 1-based. Cut on a UTF-8 character boundary when n is small. */
void fs_check_step_label(fs_lang lang, const char *name, int done, int total, char *buf, size_t n);

/* "Check cancelled: <done> of <total> checked." */
void fs_check_cancel_summary(fs_lang lang, int done, int total, char *buf, size_t n);

/* Bar fill in 0..1000; 0 when total <= 0, capped at 1000. */
int fs_check_permille(int done, int total);

/* Spinner frame: (ms / 100) % phases; 0 when phases <= 0. */
int fs_check_spinner_phase(uint64_t ms, int phases);

#endif
