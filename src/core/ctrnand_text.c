#include "core/ctrnand_text.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "core/ui_text.h"

/* Appends printf-style text at *len of out[cap]; the text is cut (never overrun) and out stays terminated. */
static void add(char *out, size_t cap, size_t *len, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
static void add(char *out, size_t cap, size_t *len, const char *fmt, ...)
{
    if (cap == 0 || *len >= cap - 1) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(out + *len, cap - *len, fmt, ap);
    va_end(ap);
    if (n < 0) {
        out[*len] = '\0';
        return;
    }
    *len = (size_t)n >= cap - *len ? cap - 1 : *len + (size_t)n;
}

static void short_hex(const uint8_t h[FS_SHA256_SIZE], char out[17])
{
    char full[FS_SHA256_HEX_SIZE];
    fs_sha256_to_hex(h, full);
    memcpy(out, full, 16);
    out[16] = '\0';
}

static const char *comp_name(fs_cn_comp c)
{
    return c == FS_CN_LUMA ? "Luma3DS" : "GodMode9";
}

int fs_cn_build_confirm(fs_lang lang, const fs_cn_confirm_in *c, char *title, size_t tcap,
                        char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX])
{
    char tmp[512], sd[17], old[17], batt[64];
    int k = 0;
    snprintf(tmp, sizeof(tmp), FS_TR(lang, "Copy %s to CTRNAND?", "¿Copiar %s a CTRNAND?"), comp_name(c->comp));
    fs_ui_sanitize(tmp, title, tcap);

    snprintf(tmp, sizeof(tmp), FS_TR(lang, "From: %s", "Desde: %s"), c->src);
    fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    snprintf(tmp, sizeof(tmp), FS_TR(lang, "To: nand:%s", "A: nand:%s"), c->dest);
    fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    short_hex(c->sd_hash, sd);
    snprintf(tmp, sizeof(tmp), FS_TR(lang, "SD: %s.. (%llu KiB)", "SD: %s.. (%llu KiB)"), sd,
             (unsigned long long)((c->sd_size + 1023u) / 1024u));
    fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    if (c->ctr_present) {
        short_hex(c->ctr_hash, old);
        snprintf(tmp, sizeof(tmp), FS_TR(lang, "CTRNAND now: %s..", "CTRNAND ahora: %s.."), old);
    } else {
        snprintf(tmp, sizeof(tmp), "%s", FS_TR(lang, "CTRNAND now: missing", "CTRNAND ahora: no existe"));
    }
    fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    if (c->battery_percent < 0 || c->battery_percent > 100) {
        snprintf(batt, sizeof(batt), "%s", FS_TR(lang, "unknown", "desconocida"));
    } else {
        snprintf(batt, sizeof(batt), "%d %% (%s)", c->battery_percent,
                 c->charger ? FS_TR(lang, "charger connected", "cargador conectado") : FS_TR(lang, "no charger", "sin cargador"));
    }
    snprintf(tmp, sizeof(tmp), FS_TR(lang, "Battery: %s", "Batería: %s"), batt);
    fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    if (c->dry_run) {
        fs_ui_sanitize(FS_TR(lang, "Dry run: only a temp file, then deleted",
                             "Simulacro: solo un temporal, luego se borra"),
                       lines[k++], FS_UI_CONFIRM_LINE_MAX);
    } else if (!c->ctr_present) {
        fs_ui_sanitize(FS_TR(lang, "No file on CTRNAND yet; no backup needed.", "Aún no hay archivo en CTRNAND; no hace falta copia."),
                       lines[k++], FS_UI_CONFIRM_LINE_MAX);
    } else {
        fs_ui_sanitize(FS_TR(lang, "The old file is kept as .bak next to it.", "El actual se guarda como .bak a su lado."),
                       lines[k++], FS_UI_CONFIRM_LINE_MAX);
    }
    fs_ui_sanitize(FS_TR(lang, "Keep a NAND backup and a booting SD.",
                         "Ten copia de la NAND y una SD que arranque."),
                   lines[k++], FS_UI_CONFIRM_LINE_MAX);
    return k;
}

/* The "what to do" tail of a failed restore: each file and where it is, in GodMode9's own path style. */
static void hint_text(fs_lang lang, fs_cn_hint h, const char *dest, char *out, size_t cap)
{
    switch (h) {
    case FS_CN_HINT_STRANDED:
        snprintf(out, cap,
                 FS_TR(lang, "nand:%s is MISSING. The old file is nand:%s.bak, the verified new one nand:%s.tmp. With GodMode9 rename 1:%s.bak (or 1:%s.tmp) to 1:%s.",
                       "FALTA nand:%s. El archivo anterior está en nand:%s.bak y el nuevo verificado en nand:%s.tmp. Con GodMode9 renombra 1:%s.bak (o 1:%s.tmp) a 1:%s."),
                 dest, dest, dest, dest, dest, dest);
        break;
    case FS_CN_HINT_RESTORE_STRANDED:
        snprintf(out, cap,
                 FS_TR(lang, "nand:%s is MISSING. The old file is nand:%s.bak; the new one, which did not match the SD file, is nand:%s.tmp. With GodMode9 rename 1:%s.bak to 1:%s.",
                       "FALTA nand:%s. El archivo anterior está en nand:%s.bak; el nuevo, que no coincidía con el de la SD, en nand:%s.tmp. Con GodMode9 renombra 1:%s.bak a 1:%s."),
                 dest, dest, dest, dest, dest);
        break;
    case FS_CN_HINT_BAD_AT_DEST:
        snprintf(out, cap,
                 FS_TR(lang, "nand:%s holds a file that does not match the SD file. The old file is nand:%s.bak. With GodMode9 copy 1:%s.bak over 1:%s.",
                       "nand:%s tiene un archivo que no coincide con el de la SD. El anterior está en nand:%s.bak. Con GodMode9 copia 1:%s.bak sobre 1:%s."),
                 dest, dest, dest, dest);
        break;
    case FS_CN_HINT_BAD_AT_DEST_NO_BAK:
        snprintf(out, cap,
                 FS_TR(lang, "nand:%s holds a file that does not match the SD file; there was no file before, so there is no backup. With GodMode9 delete 1:%s.",
                       "nand:%s tiene un archivo que no coincide con el de la SD; antes no había archivo, así que no hay copia. Con GodMode9 borra 1:%s."),
                 dest, dest);
        break;
    case FS_CN_HINT_UNVERIFIED:
        snprintf(out, cap,
                 FS_TR(lang, "nand:%s could not be read back: its state is unknown. Check 1:%s in GodMode9; the old file is nand:%s.bak.",
                       "No se pudo releer nand:%s: se ignora su estado. Comprueba 1:%s con GodMode9; el archivo anterior está en nand:%s.bak."),
                 dest, dest, dest);
        break;
    case FS_CN_HINT_UNVERIFIED_NO_BAK:
        snprintf(out, cap,
                 FS_TR(lang, "nand:%s could not be read back: its state is unknown. Check 1:%s in GodMode9; there was no file before, so there is no .bak.",
                       "No se pudo releer nand:%s: se ignora su estado. Comprueba 1:%s con GodMode9; antes no había archivo, así que no hay .bak."),
                 dest, dest);
        break;
    }
}

void fs_cn_build_result(fs_lang lang, const fs_cn_file_result *r, size_t n, bool dry_run, char *out, size_t cap)
{
    size_t len = 0, done = 0;
    if (cap == 0) {
        return;
    }
    out[0] = '\0';
    for (size_t i = 0; i < n; i++) {
        if (r[i].outcome == FS_CN_O_WRITTEN || r[i].outcome == FS_CN_O_DRY_OK) {
            done++;
        }
    }
    if (dry_run) {
        add(out, cap, &len, FS_TR(lang, "Dry run: %zu of %zu checked, nothing was replaced.", "Simulacro: %zu de %zu comprobados, no se reemplazó nada."),
            done, n);
    } else {
        add(out, cap, &len, FS_TR(lang, "CTRNAND: %zu of %zu written.", "CTRNAND: %zu de %zu escritos."), done, n);
    }
    for (size_t i = 0; i < n; i++) {
        if (r[i].outcome == FS_CN_O_DRY_OK && r[i].detail != NULL && r[i].detail[0] != '\0') { /* e.g. a folder the real sync would create */
            add(out, cap, &len, " nand:%s: %s.", r[i].dest, r[i].detail);
        }
        fs_cn_outcome o = r[i].outcome;
        if (o != FS_CN_O_FAILED && o != FS_CN_O_FAILED_RESTORED && o != FS_CN_O_FAILED_RESTORE_FAILED) {
            continue;
        }
        if (o == FS_CN_O_FAILED_RESTORE_FAILED) {
            add(out, cap, &len, FS_TR(lang, " RESTORE FAILED: nand:%s", " NO SE PUDO RESTAURAR: nand:%s"), r[i].dest);
        } else {
            add(out, cap, &len, FS_TR(lang, " Failed: nand:%s", " Falló: nand:%s"), r[i].dest);
        }
        if (r[i].detail != NULL && r[i].detail[0] != '\0') {
            add(out, cap, &len, " (%s)", r[i].detail);
        }
        if (o == FS_CN_O_FAILED_RESTORED) {
            add(out, cap, &len, "%s", FS_TR(lang, "; the previous file was restored.", "; se restauró el archivo anterior."));
        } else if (o == FS_CN_O_FAILED_RESTORE_FAILED) {
            char hint[420];
            hint_text(lang, r[i].hint, r[i].dest, hint, sizeof(hint));
            add(out, cap, &len, "; %s", hint);
        }
    }
    bool first = true;
    for (size_t i = 0; i < n; i++) {
        if (r[i].outcome == FS_CN_O_NOT_RUN) {
            add(out, cap, &len, first ? FS_TR(lang, " Not attempted: nand:%s", " No se intentó: nand:%s") : ", nand:%s", r[i].dest);
            first = false;
        }
    }
}

void fs_cn_build_log_line(fs_lang lang, const fs_cn_file_result *r, char *out, size_t cap)
{
    size_t len = 0;
    if (cap == 0) {
        return;
    }
    out[0] = '\0';
    add(out, cap, &len, "CTRNAND nand:%s: ", r->dest);
    switch (r->outcome) {
    case FS_CN_O_WRITTEN:
        add(out, cap, &len, "%s", FS_TR(lang, "written", "escrito"));
        break;
    case FS_CN_O_DRY_OK:
        add(out, cap, &len, "%s", FS_TR(lang, "checked (dry run)", "comprobado (simulacro)"));
        if (r->detail != NULL && r->detail[0] != '\0') {
            add(out, cap, &len, ": %s", r->detail);
        }
        break;
    case FS_CN_O_FAILED:
        add(out, cap, &len, FS_TR(lang, "FAILED: %s", "FALLO: %s"), r->detail != NULL ? r->detail : "?");
        break;
    case FS_CN_O_FAILED_RESTORED:
        add(out, cap, &len, FS_TR(lang, "FAILED: %s; the previous file was restored", "FALLO: %s; se restauró el archivo anterior"),
            r->detail != NULL ? r->detail : "?");
        break;
    case FS_CN_O_FAILED_RESTORE_FAILED:
        {
            char hint[420];
            hint_text(lang, r->hint, r->dest, hint, sizeof(hint));
            add(out, cap, &len, FS_TR(lang, "FAILED: %s; RESTORE FAILED: %s", "FALLO: %s; NO SE PUDO RESTAURAR: %s"),
                r->detail != NULL ? r->detail : "?", hint);
        }
        break;
    case FS_CN_O_NOT_RUN:
        add(out, cap, &len, "%s", FS_TR(lang, "not attempted", "no se intentó"));
        break;
    }
}

int fs_cn_build_force_confirm(fs_lang lang, const fs_cn_input *in, unsigned mask, char *title, size_t tcap,
                              char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX])
{
    if (mask == 0 || (mask & ~FS_CN_FORCE_ALL) != 0) {
        return -1;
    }
    /* One sentence of every set reason, wrapped by the same builder every confirmation uses. */
    char all[1024];
    size_t len = 0;
    all[0] = '\0';
    for (unsigned bit = 1; bit <= FS_CN_FORCE_ALL; bit <<= 1) {
        if ((mask & bit) == 0) {
            continue;
        }
        char msg[320];
        fs_cn_force_message(bit, &in->sd.version, &in->running, lang, msg, sizeof(msg));
        len += (size_t)snprintf(all + len, sizeof(all) - len, "%s%s", len > 0 ? " " : "", msg);
        if (len >= sizeof(all)) {
            return -1;
        }
    }
    int k = fs_ui_build_sentence_confirm(FS_TR(lang, "Force the copy to CTRNAND?", "¿Forzar la copia a CTRNAND?"), all, title, tcap, lines);
    /* That builder stops when the lines run out. A reason must never be dropped: the lines, spaces aside, must hold the
     * whole text, else nothing is shown (-1) and the caller does not go on. */
    char joined[FS_UI_CONFIRM_MAX_LINES * FS_UI_CONFIRM_LINE_MAX];
    size_t j = 0;
    for (int i = 0; i < k; i++) {
        for (const char *c = lines[i]; *c != '\0'; c++) {
            if (*c != ' ') {
                joined[j++] = *c;
            }
        }
    }
    joined[j] = '\0';
    char want[sizeof(all)];
    size_t w = 0;
    for (const char *c = all; *c != '\0'; c++) {
        if (*c != ' ') {
            want[w++] = *c;
        }
    }
    want[w] = '\0';
    return strcmp(joined, want) == 0 ? k : -1;
}

int fs_cn_wrap_clip(const char *text, size_t width, int max_lines, char lines[][FS_UI_CONFIRM_LINE_MAX])
{
    int n = fs_cn_wrap(text, width, max_lines, lines);
    if (n >= 0) {
        return n;
    }
    if (max_lines <= 0) {
        return 0;
    }
    size_t len = strlen(text);
    if (len > FS_CN_CLIP_MAX) {
        len = FS_CN_CLIP_MAX;
        while (len > 0 && ((unsigned char)text[len] & 0xC0) == 0x80) {
            len--; /* the clamp never ends inside a character */
        }
    }
    /* The character boundaries of the kept start; binary search for the longest that fits with "…" (more text never
     * needs fewer lines). 0 bytes kept is tried last: "…" alone may not fit a very narrow width. */
    static const char ell[] = "\xE2\x80\xA6";
    uint16_t cuts[FS_CN_CLIP_MAX + 1];
    size_t nc = 0;
    cuts[nc++] = 0; /* nothing kept but "…": tried even for a text that starts with a stray continuation byte */
    for (size_t i = 1; i <= len; i++) {
        if (i == len || ((unsigned char)text[i] & 0xC0) != 0x80) {
            cuts[nc++] = (uint16_t)i;
        }
    }
    char buf[FS_CN_CLIP_MAX + sizeof(ell)];
    size_t lo = 0, hi = nc - 1; /* indices into cuts: the answer is the largest index that fits */
    int best = -1;
    while (lo <= hi) {
        size_t mid = lo + (hi - lo) / 2;
        memcpy(buf, text, cuts[mid]);
        memcpy(buf + cuts[mid], ell, sizeof(ell));
        int k = fs_cn_wrap(buf, width, max_lines, lines);
        if (k >= 0) {
            best = (int)mid;
            lo = mid + 1;
        } else if (mid == 0) {
            break;
        } else {
            hi = mid - 1;
        }
    }
    if (best < 0) {
        return 0;
    }
    memcpy(buf, text, cuts[best]);
    memcpy(buf + cuts[best], ell, sizeof(ell));
    return fs_cn_wrap(buf, width, max_lines, lines);
}

int fs_cn_wrap(const char *text, size_t width, int max_lines, char lines[][FS_UI_CONFIRM_LINE_MAX])
{
    if (width == 0 || width >= FS_UI_CONFIRM_LINE_MAX) {
        return -1;
    }
    int k = 0;
    const char *p = text;
    while (*p != '\0') {
        while (*p == ' ') {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        size_t len = strlen(p), cut = len;
        if (len > width) {
            cut = width;
            while (cut > 0 && p[cut] != ' ') {
                cut--;
            }
            if (cut == 0) { /* one word longer than a line: cut it, never inside a UTF-8 character */
                cut = width;
                while (cut > 0 && ((unsigned char)p[cut] & 0xC0) == 0x80) {
                    cut--;
                }
                if (cut == 0) {
                    return -1;
                }
            }
        }
        if (k >= max_lines) {
            return -1;
        }
        memcpy(lines[k], p, cut);
        while (cut > 0 && lines[k][cut - 1] == ' ') {
            cut--;
        }
        lines[k][cut] = '\0';
        k++;
        p += cut;
    }
    return k;
}
