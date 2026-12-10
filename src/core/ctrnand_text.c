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
        fs_ui_sanitize(FS_TR(lang, "Dry run: a temporary file is still written to CTRNAND and deleted.",
                             "Simulacro: se escribe y se borra igualmente un archivo temporal en CTRNAND."),
                       lines[k++], FS_UI_CONFIRM_LINE_MAX);
    } else {
        fs_ui_sanitize(FS_TR(lang, "The old file is kept as .bak next to it.", "El archivo actual se guarda como .bak a su lado."),
                       lines[k++], FS_UI_CONFIRM_LINE_MAX);
    }
    fs_ui_sanitize(FS_TR(lang, "Have a GodMode9 NAND backup and an SD that boots.",
                         "Ten una copia de seguridad de la NAND (GodMode9) y una SD que arranque."),
                   lines[k++], FS_UI_CONFIRM_LINE_MAX);
    return k;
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
            add(out, cap, &len,
                FS_TR(lang, "; the old file is nand:%s.bak. With GodMode9 rename 1:%s.bak back to 1:%s.",
                      "; el archivo anterior está en nand:%s.bak. Con GodMode9 renombra 1:%s.bak a 1:%s."),
                r[i].dest, r[i].dest, r[i].dest);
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
        break;
    case FS_CN_O_FAILED:
        add(out, cap, &len, FS_TR(lang, "FAILED: %s", "FALLO: %s"), r->detail != NULL ? r->detail : "?");
        break;
    case FS_CN_O_FAILED_RESTORED:
        add(out, cap, &len, FS_TR(lang, "FAILED: %s; the previous file was restored", "FALLO: %s; se restauró el archivo anterior"),
            r->detail != NULL ? r->detail : "?");
        break;
    case FS_CN_O_FAILED_RESTORE_FAILED:
        add(out, cap, &len,
            FS_TR(lang, "FAILED: %s; RESTORE FAILED, the old file is nand:%s.bak (GodMode9: rename 1:%s.bak back)",
                  "FALLO: %s; NO SE PUDO RESTAURAR, el archivo anterior está en nand:%s.bak (GodMode9: renombra 1:%s.bak)"),
            r->detail != NULL ? r->detail : "?", r->dest, r->dest);
        break;
    case FS_CN_O_NOT_RUN:
        add(out, cap, &len, "%s", FS_TR(lang, "not attempted", "no se intentó"));
        break;
    }
}

/* Columns of the 3DS text line, not bytes (UTF-8 continuation bytes take none). */
#define WRAP_COLS 46

static size_t cols_of(const char *s, size_t n)
{
    size_t c = 0;
    for (size_t i = 0; i < n; i++) {
        c += ((unsigned char)s[i] & 0xC0) != 0x80;
    }
    return c;
}

/* Appends `text` word-wrapped into lines[*k..]; a word longer than a line is cut. False when the lines run out. */
static bool wrap_into(const char *text, char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX], int *k)
{
    char cur[FS_UI_CONFIRM_LINE_MAX];
    size_t cl = 0;
    const char *p = text;
    cur[0] = '\0';
    while (*p != '\0') {
        while (*p == ' ') {
            p++;
        }
        const char *e = p;
        while (*e != '\0' && *e != ' ') {
            e++;
        }
        size_t wl = (size_t)(e - p);
        if (wl == 0) {
            break;
        }
        while (wl > 0) {
            size_t used = cols_of(cur, cl);
            size_t room = cl == 0 ? WRAP_COLS : (used + 1 >= WRAP_COLS ? 0 : WRAP_COLS - used - 1);
            size_t take = wl;
            if (cols_of(p, wl) > room) {
                if (cl > 0 && cols_of(p, wl) <= WRAP_COLS) {
                    take = 0; /* the word fits on a line of its own: start a new line */
                } else { /* cut a word longer than a line, on a character boundary */
                    size_t c = 0;
                    take = 0;
                    while (take < wl && (c + (((unsigned char)p[take] & 0xC0) != 0x80)) <= room) {
                        c += ((unsigned char)p[take] & 0xC0) != 0x80;
                        take++;
                    }
                    while (take < wl && ((unsigned char)p[take] & 0xC0) == 0x80) {
                        take++;
                    }
                    if (take == 0 && cl == 0) {
                        take = 1;
                    }
                }
            }
            if (take == 0) {
                if (*k >= FS_UI_CONFIRM_MAX_LINES) {
                    return false;
                }
                memcpy(lines[(*k)++], cur, cl + 1);
                cl = 0;
                cur[0] = '\0';
                continue;
            }
            if (cl > 0) {
                cur[cl++] = ' ';
            }
            memcpy(cur + cl, p, take);
            cl += take;
            cur[cl] = '\0';
            p += take;
            wl -= take;
            if (wl > 0) { /* the rest of a cut word goes on the next line */
                if (*k >= FS_UI_CONFIRM_MAX_LINES) {
                    return false;
                }
                memcpy(lines[(*k)++], cur, cl + 1);
                cl = 0;
                cur[0] = '\0';
            }
        }
    }
    if (cl > 0) {
        if (*k >= FS_UI_CONFIRM_MAX_LINES) {
            return false;
        }
        memcpy(lines[(*k)++], cur, cl + 1);
    }
    return true;
}

int fs_cn_build_force_confirm(fs_lang lang, const fs_cn_input *in, unsigned mask, char *title, size_t tcap,
                              char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX])
{
    int k = 0;
    if (mask == 0 || (mask & ~FS_CN_FORCE_ALL) != 0) {
        return -1;
    }
    fs_ui_sanitize(FS_TR(lang, "Force the copy to CTRNAND?", "¿Forzar la copia a CTRNAND?"), title, tcap);
    for (unsigned bit = 1; bit <= FS_CN_FORCE_ALL; bit <<= 1) {
        if ((mask & bit) == 0) {
            continue;
        }
        char msg[320];
        fs_cn_force_message(bit, &in->sd.version, &in->running, lang, msg, sizeof(msg));
        if (!wrap_into(msg, lines, &k)) {
            return -1; /* it would not fit: a reason must never be dropped, so nothing is shown */
        }
    }
    return k;
}
