#include "core/check_progress.h"

#include <stdio.h>
#include <string.h>

#include "core/ui_text.h"

int fs_check_total(int comps_enabled, int apps_enabled, bool self_counted)
{
    return comps_enabled + apps_enabled + (self_counted ? 1 : 0);
}

/* Copies `full` into buf (n bytes), cut on a character boundary: when the cut falls inside a multi-byte
 * character (the first byte dropped is a continuation byte), the partial character is popped. */
static void copy_cut(const char *full, char *buf, size_t n)
{
    if (n == 0)
        return;
    size_t len = strlen(full);
    size_t cut = len < n - 1 ? len : n - 1;
    memcpy(buf, full, cut);
    buf[cut] = '\0';
    if (cut < len && ((unsigned char)full[cut] & 0xC0) == 0x80)
        (void)fs_ui_utf8_pop(buf);
}

void fs_check_step_label(fs_lang lang, const char *name, int done, int total, char *buf, size_t n)
{
    char tmp[512];
    snprintf(tmp, sizeof tmp, FS_TR(lang, "Checking %s (%d/%d)\xE2\x80\xA6", "Comprobando %s (%d/%d)\xE2\x80\xA6"), name ? name : "", done, total);
    copy_cut(tmp, buf, n);
}

void fs_check_cancel_summary(fs_lang lang, int done, int total, char *buf, size_t n)
{
    char tmp[512];
    snprintf(tmp, sizeof tmp, FS_TR(lang, "Check cancelled: %d of %d checked.", "Comprobaci\xC3\xB3n cancelada: %d de %d comprobados."), done,
             total);
    copy_cut(tmp, buf, n);
}

int fs_check_permille(int done, int total)
{
    if (total <= 0 || done <= 0)
        return 0;
    if (done >= total)
        return 1000;
    return (int)((long long)done * 1000 / total);
}

int fs_check_spinner_phase(uint64_t ms, int phases)
{
    if (phases <= 0)
        return 0;
    return (int)((ms / 100) % (uint64_t)phases);
}
