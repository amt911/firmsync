#include "core/ctrnand.h"

#include <stdio.h>
#include <string.h>

#define BOOT_FIRM "/boot.firm"
#define LUMA_DIR "/rw/luma/"

/* ---- paths ---- */

fs_path_result fs_cn_dest_check(fs_cn_comp comp, const char *path)
{
    fs_path_result r = fs_path_check_ctrnand(path);
    if (r != FS_PATH_OK) {
        return r;
    }
    if (comp == FS_CN_LUMA) {
        return strcmp(path, BOOT_FIRM) == 0 ? FS_PATH_OK : FS_PATH_NOT_CTRNAND_ALLOWED;
    }
    if (strncmp(path, LUMA_DIR, strlen(LUMA_DIR)) != 0 || !fs_path_has_suffix(path, ".firm")) {
        return FS_PATH_NOT_CTRNAND_ALLOWED;
    }
    return FS_PATH_OK;
}

bool fs_cn_parent_dir(fs_cn_comp comp, const char *path, char *out, size_t n)
{
    if (fs_cn_dest_check(comp, path) != FS_PATH_OK) {
        return false;
    }
    const char *slash = strrchr(path, '/');
    size_t len = (size_t)(slash - path);
    if (len == 0 || len >= n) { /* "/boot.firm": the root needs no directory */
        return false;
    }
    memcpy(out, path, len);
    out[len] = '\0';
    return true;
}

fs_cn_read fs_cn_read_class(bool open_ok, uint32_t open_result, bool hashed_ok)
{
    if (open_ok) {
        return hashed_ok ? FS_CN_READ_OK : FS_CN_READ_FAILED;
    }
    return open_result == FS_CN_RESULT_NOT_FOUND ? FS_CN_READ_ABSENT : FS_CN_READ_FAILED;
}

bool fs_cn_sibling(fs_cn_comp comp, const char *path, fs_cn_sibling_kind kind, char *out, size_t n)
{
    const char *suffix = kind == FS_CN_TMP ? ".tmp" : kind == FS_CN_BAK ? ".bak" : ".bak.old";
    if (fs_cn_dest_check(comp, path) != FS_PATH_OK) {
        return false;
    }
    size_t len = strlen(path) + strlen(suffix);
    if (len >= FS_PATH_MAX || len >= n) {
        return false;
    }
    memcpy(out, path, strlen(path));
    strcpy(out + strlen(path), suffix);
    return true;
}

/* ---- compare ---- */

fs_cn_cmp fs_cn_compare(const fs_cn_input *in)
{
    if (!in->sd.present) {
        return FS_CN_NO_SD;
    }
    switch (in->ctr.read) {
    case FS_CN_READ_FAILED:
        return FS_CN_UNREADABLE;
    case FS_CN_READ_ABSENT:
        return FS_CN_MISSING;
    case FS_CN_READ_OK:
        break;
    }
    return memcmp(in->ctr.hash, in->sd.hash, FS_SHA256_SIZE) == 0 ? FS_CN_SAME : FS_CN_DIFFERS;
}

const char *fs_cn_cmp_label(fs_cn_cmp c, fs_lang lang)
{
    switch (c) {
    case FS_CN_SAME:
        return FS_TR(lang, "same as SD", "igual que la SD");
    case FS_CN_DIFFERS:
        return FS_TR(lang, "differs from SD", "distinto de la SD");
    case FS_CN_MISSING:
        return FS_TR(lang, "missing", "no existe");
    case FS_CN_UNREADABLE:
        return FS_TR(lang, "could not read", "no se pudo leer");
    case FS_CN_NO_SD:
        return FS_TR(lang, "no SD file to compare", "sin archivo en la SD para comparar");
    }
    return "?";
}

/* ---- decision ---- */

static bool battery_percent_valid(int p)
{
    return p >= 0 && p <= 100;
}

/* Lower bound of PTM's level: 5 = 61-100 %, 4 = 31-60 %, 3 = 11-30 %, 2 = 6-10 %, 1 = 1-5 %, 0 = empty. */
static int band_floor(int band)
{
    static const int floors[6] = {0, 1, 6, 11, 31, 61};
    return floors[band];
}

fs_cn_reason fs_cn_battery_check(const fs_cn_battery *b, int min_percent)
{
    bool charger = b->charging_known && b->charger;
    if (battery_percent_valid(b->percent)) {
        return (b->percent >= min_percent || charger) ? FS_CN_R_NONE : FS_CN_R_BATTERY_LOW;
    }
    if (b->band >= 0 && b->band <= 5) { /* the MCU read failed: PTM's band, only when even its lowest value is enough */
        return ((b->band >= 4 && band_floor(b->band) >= min_percent) || charger) ? FS_CN_R_NONE : FS_CN_R_BATTERY_LOW;
    }
    return FS_CN_R_BATTERY_UNKNOWN;
}

static uint64_t sat_add(uint64_t a, uint64_t b)
{
    return a > UINT64_MAX - b ? UINT64_MAX : a + b;
}

fs_cn_decision fs_cn_decide(const fs_cn_input *in)
{
    fs_cn_decision d = {FS_CN_REFUSED, FS_CN_R_NONE, 0};
#define REFUSE(why)        \
    do {                   \
        d.reason = (why);  \
        return d;          \
    } while (0)
    if (fs_cn_dest_check(in->comp, in->dest) != FS_PATH_OK) {
        REFUSE(FS_CN_R_BAD_DEST);
    }
    if (!in->sync_enabled) {
        REFUSE(FS_CN_R_DISABLED);
    }
    if (!in->sd.present) {
        REFUSE(FS_CN_R_NO_SD_FILE);
    }
    if (in->sd.firm != FS_FIRM_OK) {
        REFUSE(FS_CN_R_SD_NOT_FIRM);
    }
    if (!in->sd.recognised) {
        REFUSE(FS_CN_R_NOT_RECOGNISED);
    }
    if (in->ctr.read == FS_CN_READ_FAILED) { /* read-only first: no successful read, no write */
        REFUSE(FS_CN_R_CTR_UNREADABLE);
    }
    if (in->ctr.read == FS_CN_READ_OK && memcmp(in->ctr.hash, in->sd.hash, FS_SHA256_SIZE) == 0) {
        d.action = FS_CN_NOOP;
        return d;
    }
    if (!in->luma_running) {
        REFUSE(FS_CN_R_NO_LUMA);
    }
    fs_cn_reason b = fs_cn_battery_check(&in->batt, in->min_battery_percent);
    if (b != FS_CN_R_NONE) {
        REFUSE(b);
    }
    if (!in->free_known) {
        REFUSE(FS_CN_R_SPACE_UNKNOWN);
    }
    /* .tmp (the SD size) + the file being replaced, which becomes the .bak (its size) + a margin. A .bak and a .bak.old left by
     * earlier runs are not counted: the planner frees one of them only after the new file is in place, but if the room is
     * short the failure comes at the .tmp write, before anything is replaced, and is undone by deleting the .tmp. */
    uint64_t need = sat_add(in->sd.size, in->ctr.read == FS_CN_READ_OK ? in->ctr.size : 0);
    need = sat_add(need, FS_CN_SPACE_MARGIN); /* .tmp + .bak + margin */
    if (need == UINT64_MAX || in->free_bytes < need) { /* a saturated sum can never be met */
        REFUSE(FS_CN_R_SPACE_LOW);
    }
#undef REFUSE
    if (in->comp == FS_CN_LUMA) {
        if (!in->sd.version_known || !in->running_valid) {
            d.force_mask |= FS_CN_FORCE_VERSION_UNKNOWN; /* nothing to compare: never a plain offer */
        } else {
            /* Only the Luma that is running has booted: the SD file must be that very version. */
            int cmp = fs_version_compare(&in->running, &in->sd.version);
            if (cmp < 0) {
                d.force_mask |= FS_CN_FORCE_RUNNING_OLDER;
            } else if (cmp > 0) {
                d.force_mask |= FS_CN_FORCE_RUNNING_NEWER;
            }
        }
        if (in->optout) {
            d.force_mask |= FS_CN_FORCE_OPTOUT;
        }
    }
    d.action = d.force_mask != 0 ? FS_CN_NEEDS_FORCE : FS_CN_OFFER;
    return d;
}

bool fs_cn_sync_button(fs_cn_cmp cmp)
{
    return cmp == FS_CN_DIFFERS || cmp == FS_CN_MISSING || cmp == FS_CN_UNREADABLE;
}

bool fs_cn_any_button(const fs_cn_state *s, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (s[i].checked && fs_cn_sync_button(s[i].cmp)) {
            return true;
        }
    }
    return false;
}

bool fs_cn_explain(fs_lang lang, const fs_cn_state *s, size_t n, bool only_refused, char *out, size_t cap)
{
    bool refused = false, full = false;
    size_t len = 0;
    if (cap == 0) {
        return false;
    }
    out[0] = '\0';
    for (size_t i = 0; i < n; i++) {
        const fs_cn_state *f = &s[i];
        bool is_refused = f->dec.action == FS_CN_REFUSED;
        if (!f->checked || (only_refused && !(is_refused && fs_cn_sync_button(f->cmp)))) {
            continue;
        }
        refused = refused || is_refused;
        if (full) {
            continue; /* full: the flag still counts the files that did not fit */
        }
        const char *why = f->dec.action == FS_CN_NOOP ? FS_TR(lang, "already the same as the SD", "ya es igual que la SD")
                                                      : fs_cn_reason_message(f->dec.reason, f->comp, lang);
        size_t w = (size_t)snprintf(out + len, cap - len, "%snand:%s: %s", len > 0 ? " " : "", f->dest, why);
        if (w < cap - len) {
            len += w;
            continue;
        }
        full = true; /* cut: back to the start of a character cut in two, then nothing more is appended */
        len = cap - 1;
        size_t lead = len;
        while (lead > 0 && ((unsigned char)out[lead - 1] & 0xC0) == 0x80) {
            lead--;
        }
        if (lead > 0 && ((unsigned char)out[lead - 1] & 0x80) != 0) {
            unsigned char c = (unsigned char)out[lead - 1];
            size_t need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
            if (lead - 1 + need > len) {
                len = lead - 1;
                out[len] = '\0';
            }
        }
    }
    return refused;
}

fs_cn_recheck_result fs_cn_recheck(const fs_cn_input *planned, const fs_cn_input *now, bool forced)
{
    fs_cn_decision dp = fs_cn_decide(planned);
    if (dp.action != FS_CN_OFFER && dp.action != FS_CN_NEEDS_FORCE) {
        return FS_CN_RECHECK_NOT_ALLOWED;
    }
    if (planned->comp != now->comp || strcmp(planned->dest, now->dest) != 0) {
        return FS_CN_RECHECK_DEST_CHANGED;
    }
    if (planned->sd.present != now->sd.present || memcmp(planned->sd.hash, now->sd.hash, FS_SHA256_SIZE) != 0 ||
        planned->sd.size != now->sd.size) {
        return FS_CN_RECHECK_SD_CHANGED;
    }
    if (planned->ctr.read != now->ctr.read) {
        return FS_CN_RECHECK_CTR_CHANGED;
    }
    if (planned->ctr.read == FS_CN_READ_OK &&
        (memcmp(planned->ctr.hash, now->ctr.hash, FS_SHA256_SIZE) != 0 || planned->ctr.size != now->ctr.size)) {
        return FS_CN_RECHECK_CTR_CHANGED;
    }
    fs_cn_decision dn = fs_cn_decide(now);
    if (dn.action == FS_CN_OFFER) {
        return FS_CN_RECHECK_OK;
    }
    if (dn.action == FS_CN_NEEDS_FORCE && forced && (dn.force_mask & ~dp.force_mask) == 0) {
        return FS_CN_RECHECK_OK;
    }
    return FS_CN_RECHECK_NOT_ALLOWED;
}

/* ---- messages ---- */

const char *fs_cn_reason_message(fs_cn_reason r, fs_cn_comp comp, fs_lang lang)
{
    bool luma = comp == FS_CN_LUMA;
    switch (r) {
    case FS_CN_R_NONE:
        return "";
    case FS_CN_R_BAD_DEST:
        return FS_TR(lang, "The CTRNAND destination is not allowed (only /boot.firm and files inside /rw/luma/).",
                     "El destino en CTRNAND no está permitido (solo /boot.firm y archivos dentro de /rw/luma/).");
    case FS_CN_R_DISABLED:
        return luma ? FS_TR(lang, "Luma3DS CTRNAND sync is turned off (ctrnand_sync = false).",
                            "La sincronización de Luma3DS con CTRNAND está desactivada (ctrnand_sync = false).")
                    : FS_TR(lang, "GodMode9 CTRNAND sync is turned off (ctrnand_payload_sync = false).",
                            "La sincronización de GodMode9 con CTRNAND está desactivada (ctrnand_payload_sync = false).");
    case FS_CN_R_NO_SD_FILE:
        return luma ? FS_TR(lang, "There is no Luma3DS boot.firm on the SD to copy.",
                            "No hay boot.firm de Luma3DS en la SD que copiar.")
                    : FS_TR(lang, "There is no GodMode9 payload on the SD to copy.",
                            "No hay payload de GodMode9 en la SD que copiar.");
    case FS_CN_R_SD_NOT_FIRM:
        return FS_TR(lang, "The SD file is not a valid FIRM: it is never copied to CTRNAND.",
                     "El archivo de la SD no es un FIRM válido: nunca se copia a CTRNAND.");
    case FS_CN_R_NOT_RECOGNISED:
        return luma ? FS_TR(lang, "The SD boot.firm is not recognised as Luma3DS: it is never copied to CTRNAND.",
                            "El boot.firm de la SD no se reconoce como Luma3DS: nunca se copia a CTRNAND.")
                    : FS_TR(lang, "The SD payload is not recognised as GodMode9: it is never copied to CTRNAND.",
                            "El payload de la SD no se reconoce como GodMode9: nunca se copia a CTRNAND.");
    case FS_CN_R_CTR_UNREADABLE:
        return FS_TR(lang, "CTRNAND could not be read, so nothing is written there (read first, then write).",
                     "No se pudo leer CTRNAND, así que no se escribe nada allí (primero leer, luego escribir).");
    case FS_CN_R_NO_LUMA:
        return FS_TR(lang, "Luma3DS is not running (not detected): CTRNAND is not touched.",
                     "Luma3DS no está en ejecución (no detectado): no se toca CTRNAND.");
    case FS_CN_R_BATTERY_LOW:
        return FS_TR(lang, "Battery too low and no charger: connect the charger or charge the console.",
                     "Batería demasiado baja y sin cargador: conecta el cargador o carga la consola.");
    case FS_CN_R_BATTERY_UNKNOWN:
        return FS_TR(lang, "The battery level could not be read: nothing is written to CTRNAND.",
                     "No se pudo leer el nivel de batería: no se escribe nada en CTRNAND.");
    case FS_CN_R_SPACE_LOW:
        return FS_TR(lang, "Not enough free space on CTRNAND for the temporary file, the backup and a margin.",
                     "No hay espacio libre suficiente en CTRNAND para el temporal, la copia de seguridad y un margen.");
    case FS_CN_R_SPACE_UNKNOWN:
        return FS_TR(lang, "The free space of CTRNAND could not be read: nothing is written there.",
                     "No se pudo leer el espacio libre de CTRNAND: no se escribe nada allí.");
    }
    return "?";
}

const char *fs_cn_force_message(unsigned bit, const fs_version_t *sd, const fs_version_t *running, fs_lang lang, char *buf, size_t n)
{
    char a[24] = "?", b[24] = "?";
    if (n == 0) {
        return buf;
    }
    if (sd != NULL) {
        fs_version_format(sd, a, sizeof(a));
    }
    if (running != NULL) {
        fs_version_format(running, b, sizeof(b));
    }
    switch (bit) {
    case FS_CN_FORCE_RUNNING_OLDER:
        snprintf(buf, n, "%s",
                 FS_TR(lang,
                       "Reboot and check that the new Luma boots before copying it to CTRNAND (Luma 12 and later copies itself on that boot).",
                       "Reinicia y comprueba que el nuevo Luma arranca antes de copiarlo a CTRNAND (Luma 12 o posterior se copia solo en ese arranque)."));
        break;
    case FS_CN_FORCE_RUNNING_NEWER:
        snprintf(buf, n,
                 FS_TR(lang, "The SD Luma (%s) is not the one running (%s): copying it would put an unproven Luma on CTRNAND.",
                       "El Luma de la SD (%s) no es el que está en ejecución (%s): copiarlo pondría en CTRNAND un Luma sin probar."),
                 a, b);
        break;
    case FS_CN_FORCE_VERSION_UNKNOWN:
        snprintf(buf, n, "%s",
                 FS_TR(lang, "The Luma version on the SD or the running one could not be compared: the copy could put an unproven Luma on CTRNAND.",
                       "No se pudo comparar la versión de Luma de la SD con la que se ejecuta: la copia podría poner en CTRNAND un Luma sin probar."));
        break;
    case FS_CN_FORCE_OPTOUT:
        snprintf(buf, n, "%s",
                 FS_TR(lang, "sdmc:/luma/.i_am_fine_with_outdated_luma_on_nand exists: you chose to keep CTRNAND as it is.",
                       "Existe sdmc:/luma/.i_am_fine_with_outdated_luma_on_nand: elegiste dejar CTRNAND como está."));
        break;
    default:
        snprintf(buf, n, "?");
        break;
    }
    return buf;
}

const char *fs_cn_recheck_message(fs_cn_recheck_result r, fs_lang lang)
{
    switch (r) {
    case FS_CN_RECHECK_OK:
        return "";
    case FS_CN_RECHECK_SD_CHANGED:
        return FS_TR(lang, "The SD file changed after the confirmation: nothing was written. Check again.",
                     "El archivo de la SD cambió tras la confirmación: no se escribió nada. Comprueba de nuevo.");
    case FS_CN_RECHECK_CTR_CHANGED:
        return FS_TR(lang, "The CTRNAND file changed after the confirmation: nothing was written. Check again.",
                     "El archivo de CTRNAND cambió tras la confirmación: no se escribió nada. Comprueba de nuevo.");
    case FS_CN_RECHECK_DEST_CHANGED:
        return FS_TR(lang, "The destination is not the one you confirmed: nothing was written. Check again.",
                     "El destino no es el que confirmaste: no se escribió nada. Comprueba de nuevo.");
    case FS_CN_RECHECK_NOT_ALLOWED:
        return FS_TR(lang, "The conditions changed (battery, space, Luma or the rules): nothing was written. Check again.",
                     "Las condiciones cambiaron (batería, espacio, Luma o las reglas): no se escribió nada. Comprueba de nuevo.");
    }
    return "?";
}

uint64_t fs_cn_free_with_tmp(uint64_t free_bytes, uint64_t tmp_size)
{
    return sat_add(free_bytes, tmp_size);
}

fs_cn_post fs_cn_postcheck(bool read_ok, bool hash_equal, bool target_existed)
{
    if (!read_ok) {
        return FS_CN_POST_UNKNOWN;
    }
    if (hash_equal) {
        return FS_CN_POST_OK;
    }
    return target_existed ? FS_CN_POST_RESTORE : FS_CN_POST_REMOVE_NEW;
}

fs_cn_config_paths fs_cn_paths_from_config(const fs_config_t *cfg, fs_cn_comp comp)
{
    if (comp == FS_CN_LUMA) {
        return (fs_cn_config_paths){cfg->luma.sd_path, cfg->luma.ctrnand_path, cfg->luma.ctrnand_sync};
    }
    return (fs_cn_config_paths){cfg->gm9.sd_payload_path, cfg->gm9.ctrnand_payload_path, cfg->gm9.ctrnand_payload_sync};
}
