#include "core/ui_view.h"

#include <stdio.h>
#include <string.h>

#include "core/apps.h"
#include "core/cia.h"
#include "core/ui_layout.h"
#include "core/ui_text.h"

#define DASH "—"

/* Copies s (NULL = "") into a fixed buffer: control characters become spaces, the cut is on a
 * UTF-8 boundary. */
#define PUT(dst, s) fs_ui_sanitize((s), (dst), sizeof(dst))

#define PUTF(dst, ...)                                                                         \
    do {                                                                                       \
        char tmp_[512];                                                                        \
        snprintf(tmp_, sizeof(tmp_), __VA_ARGS__);                                             \
        PUT(dst, tmp_);                                                                        \
    } while (0)

static bool has(const char *s)
{
    return s != NULL && s[0] != '\0';
}

static const char *status_text(const fs_uv_comp *c, fs_lang lang)
{
    if (!c->enabled)
        return FS_TR(lang, "Disabled", "Desactivado");
    switch (c->status) {
    case FS_UV_UP_TO_DATE:
        return FS_TR(lang, "Up to date", "Al día");
    case FS_UV_UPDATE:
        return c->latest_version_known ? FS_TR(lang, "Update available", "Actualización disponible")
                                       : FS_TR(lang, "Unknown version", "Versión desconocida");
    case FS_UV_DOWNLOADED:
        return FS_TR(lang, "Downloaded", "Descargada");
    case FS_UV_ERROR:
        return FS_TR(lang, "Error", "Error");
    case FS_UV_UNKNOWN:
    default:
        return FS_TR(lang, "Not checked", "Sin comprobar");
    }
}

static fs_ui_status model_status(const fs_uv_comp *c)
{
    if (!c->enabled)
        return FS_UI_UNKNOWN;
    switch (c->status) {
    case FS_UV_UP_TO_DATE: return FS_UI_UP_TO_DATE;
    case FS_UV_UPDATE: return FS_UI_UPDATE_AVAILABLE;
    case FS_UV_DOWNLOADED: return FS_UI_DOWNLOADED;
    case FS_UV_ERROR: return FS_UI_ERROR;
    case FS_UV_UNKNOWN:
    default: return FS_UI_UNKNOWN;
    }
}

static void set_field(fs_ui_field *f, const char *label, const char *value)
{
    PUT(f->label, label);
    PUT(f->value, has(value) ? value : DASH);
}

static void fill_card(fs_ui_card *card, const fs_uv_comp *c, fs_lang lang, const char *running,
                      bool is_luma)
{
    const bool on = c->enabled;
    const char *sd = on && c->have_sd ? c->sd_version : NULL;
    const char *latest = on && c->checked ? c->latest_tag : NULL;

    memset(card, 0, sizeof(*card));
    PUT(card->title, c->title);
    card->status = model_status(c);
    PUT(card->status_text, status_text(c, lang));

    if (is_luma) {
        set_field(&card->fields[0], FS_TR(lang, "Running", "En ejecución"), on ? running : NULL);
        set_field(&card->fields[1], FS_TR(lang, "On the SD", "En la SD"), sd);
        set_field(&card->fields[2], FS_TR(lang, "Latest", "Última"), latest);
    } else {
        char files[24] = "";
        if (on && c->folder_files >= 0)
            snprintf(files, sizeof(files), FS_TR(lang, "%d files", "%d archivos"), c->folder_files);
        set_field(&card->fields[0], FS_TR(lang, "On the SD", "En la SD"), sd);
        set_field(&card->fields[1], FS_TR(lang, "Latest", "Última"), latest);
        set_field(&card->fields[2], FS_TR(lang, "Folder gm9/", "Carpeta gm9/"), files);
    }

    /* The note stays empty until milestone 6 has a real CTRNAND comparison to show. */
    if (on && c->status == FS_UV_ERROR) {
        PUT(card->note, has(c->error) ? c->error : FS_TR(lang, "Error", "Error"));
        card->note_ok = false;
    } else if (on && c->status == FS_UV_DOWNLOADED) {
        PUT(card->note, FS_TR(lang, "Downloaded and verified in tmp/", "Descargado y verificado en tmp/"));
        card->note_ok = true;
    }
}

static void fill_footer(char *dst, size_t cap, const fs_ui_view *v)
{
    char when[48], rate[64] = "";
    const fs_lang l = v->lang;
    int mins = v->minutes_since_check;
    if (mins < 0)
        snprintf(when, sizeof(when), "%s", FS_TR(l, "Not checked yet", "Aún sin comprobar"));
    else if (mins == 0)
        snprintf(when, sizeof(when), "%s", FS_TR(l, "Checked just now", "Comprobado ahora mismo"));
    else if (mins < 60)
        snprintf(when, sizeof(when), FS_TR(l, "Checked %d min ago", "Comprobado hace %d min"), mins);
    else
        snprintf(when, sizeof(when), FS_TR(l, "Checked %d h ago", "Comprobado hace %d h"), mins / 60);
    if (v->rate_remaining >= 0)
        snprintf(rate, sizeof(rate), FS_TR(l, "  —  GitHub: %d requests left", "  —  GitHub: %d consultas libres"),
                 v->rate_remaining);
    char tmp[160];
    snprintf(tmp, sizeof(tmp), "%s%s", when, rate);
    fs_ui_sanitize(tmp, dst, cap);
}

static void fill_app_rows(fs_ui_model *m, const fs_ui_view *v)
{
    const fs_lang l = v->lang;
    int n = v->napps < 0 ? 0 : (v->napps > FS_UI_MAX_APPS ? FS_UI_MAX_APPS : v->napps);
    m->napps = n;
    for (int i = 0; i < n; i++) {
        const fs_uv_app *a = &v->apps[i];
        fs_ui_app_row *r = &m->apps[i];
        const char *pill;
        PUT(r->name, a->name);
        r->dimmed = !a->enabled;
        PUT(r->source, has(a->source) ? a->source : "");
        if (!a->enabled) {
            r->status = FS_UI_UNKNOWN;
            pill = FS_TR(l, "Disabled", "Desactivado");
            PUT(r->versions, DASH);
        } else {
            switch (a->status) {
            case FS_UV_APP_NOT_INSTALLED:
                r->status = FS_UI_UNKNOWN;
                pill = fs_app_status_message(FS_APP_NOT_INSTALLED, l);
                break;
            case FS_UV_APP_UP_TO_DATE:
                r->status = FS_UI_UP_TO_DATE;
                pill = fs_app_status_message(FS_APP_UP_TO_DATE, l);
                break;
            case FS_UV_APP_UPDATE:
                r->status = FS_UI_UPDATE_AVAILABLE;
                pill = fs_app_status_message(FS_APP_UPDATE, l);
                break;
            case FS_UV_APP_UNKNOWN_VERSION:
                r->status = FS_UI_UPDATE_AVAILABLE;
                pill = fs_app_status_message(FS_APP_UNKNOWN_VERSION, l);
                break;
            case FS_UV_APP_ERROR:
                r->status = FS_UI_ERROR;
                pill = FS_TR(l, "Error", "Error");
                break;
            case FS_UV_APP_UNCHECKED:
            default:
                r->status = FS_UI_UNKNOWN;
                pill = FS_TR(l, "Not checked", "Sin comprobar");
                break;
            }
            const char *lbl_inst = FS_TR(l, "Installed", "Instalada"), *lbl_latest = FS_TR(l, "Latest", "Última");
            if (a->status == FS_UV_APP_ERROR)
                PUT(r->versions, has(a->error) ? a->error : FS_TR(l, "Error", "Error"));
            else if (a->status == FS_UV_APP_UNCHECKED || !has(a->latest_tag))
                PUT(r->versions, "");
            else if (!a->present)
                PUTF(r->versions, "%s %s", lbl_latest, a->latest_tag);
            else
                PUTF(r->versions, "%s %s  %s %s", lbl_inst, has(a->installed_tag) ? a->installed_tag : "?", lbl_latest,
                     a->latest_tag);
        }
        PUT(r->status_text, pill);
    }
    m->app_selected = fs_ui_select_move(v->app_selected, n, 0);
    m->app_scroll = fs_ui_apps_scroll(m->app_selected, v->app_scroll, n);

    if (n == 0) {
        if (has(v->apps_error)) {
            PUT(m->apps_notice[0], FS_TR(l, "apps.ini has an error", "apps.ini tiene un error"));
            PUT(m->apps_notice[1], v->apps_error);
        } else {
            PUT(m->apps_notice[0], FS_TR(l, "No apps yet", "Aún no hay apps"));
            PUT(m->apps_notice[1], FS_TR(l, "Copy apps.ini to sdmc:/3ds/firmsync/ — example in the README",
                                         "Copia apps.ini a sdmc:/3ds/firmsync/ — hay un ejemplo en el README"));
        }
    }

    /* X on this page installs or updates the selected app. */
    bool can = false;
    const fs_uv_app *sel = n > 0 ? &v->apps[m->app_selected] : NULL;
    PUT(m->install_line1, FS_TR(l, "Install", "Instalar"));
    PUT(m->install_line2, sel != NULL ? sel->name : DASH);
    if (sel != NULL) {
        can = !v->busy && sel->enabled &&
              (sel->status == FS_UV_APP_NOT_INSTALLED || sel->status == FS_UV_APP_UPDATE ||
               sel->status == FS_UV_APP_UNKNOWN_VERSION);
        if (sel->status != FS_UV_APP_NOT_INSTALLED)
            PUT(m->install_line1, FS_TR(l, "Update", "Actualizar"));
    }
    m->action_enabled[FS_UI_ACT_UPDATE_LUMA] = can;
}

/* "SHA-256 from GitHub: 10111213…2c2d2e2f", "GitHub: size only, ...", "GitLab: no size or checksum, TLS only". */
static void integrity_text(fs_lang lang, const char *site, fs_ui_integrity integrity, const uint8_t *sha256, char *tmp, size_t n)
{
    const char *st = site != NULL ? site : "";
    if (integrity == FS_UI_INTEGRITY_SHA256 && sha256 != NULL) {
        snprintf(tmp, n, FS_TR(lang, "SHA-256 from %s: %02x%02x%02x%02x…%02x%02x%02x%02x", "SHA-256 de %s: %02x%02x%02x%02x…%02x%02x%02x%02x"), st,
                 sha256[0], sha256[1], sha256[2], sha256[3], sha256[FS_SHA256_SIZE - 4], sha256[FS_SHA256_SIZE - 3],
                 sha256[FS_SHA256_SIZE - 2], sha256[FS_SHA256_SIZE - 1]);
    } else if (integrity == FS_UI_INTEGRITY_TLS) {
        snprintf(tmp, n, FS_TR(lang, "%s: no size or checksum, TLS only", "%s: sin tamaño ni suma, solo TLS"), st);
    } else {
        snprintf(tmp, n, FS_TR(lang, "%s: size only, no checksum", "%s: solo tamaño, sin suma de comprobación"), st);
    }
}

void fs_ui_build_install_confirm(fs_lang lang, bool update, const char *name, const char *tag, const char *path,
                                 const char *site, fs_ui_integrity integrity, const uint8_t *sha256, char *title,
                                 size_t tcap, char lines[3][FS_UI_CONFIRM_LINE_MAX])
{
    char tmp[512];
    const char *n = name != NULL ? name : "", *t = tag != NULL ? tag : "";
    snprintf(tmp, sizeof(tmp), update ? FS_TR(lang, "Update %s?", "¿Actualizar %s?") : FS_TR(lang, "Install %s?", "¿Instalar %s?"), n);
    fs_ui_sanitize(tmp, title, tcap);
    snprintf(tmp, sizeof(tmp), "%s %s", n, t);
    fs_ui_sanitize(tmp, lines[0], FS_UI_CONFIRM_LINE_MAX);
    snprintf(tmp, sizeof(tmp), FS_TR(lang, "Path: %s", "Ruta: %s"), path != NULL ? path : "");
    fs_ui_sanitize(tmp, lines[1], FS_UI_CONFIRM_LINE_MAX);
    integrity_text(lang, site, integrity, sha256, tmp, sizeof(tmp));
    fs_ui_sanitize(tmp, lines[2], FS_UI_CONFIRM_LINE_MAX);
}

static void size_text(uint64_t bytes, char *buf, size_t n)
{
    if (bytes >= 1024u * 1024u) {
        uint64_t tenths = bytes * 10 / (1024u * 1024u);
        snprintf(buf, n, "%u.%u MiB", (unsigned)(tenths / 10), (unsigned)(tenths % 10));
    } else {
        snprintf(buf, n, "%u KiB", (unsigned)(bytes / 1024u));
    }
}

int fs_ui_build_app_confirm(fs_lang lang, const fs_ui_app_confirm *c, char *title, size_t tcap,
                            char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX])
{
    char tmp[512], a[160], b[64], ver[16], hex[17];
    const char *n = c->name != NULL ? c->name : "", *t = c->tag != NULL ? c->tag : "";
    int k = 0;
    snprintf(tmp, sizeof(tmp), c->update ? FS_TR(lang, "Update %s?", "¿Actualizar %s?") : FS_TR(lang, "Install %s?", "¿Instalar %s?"), n);
    fs_ui_sanitize(tmp, title, tcap);
    snprintf(tmp, sizeof(tmp), "%s %s", n, t);
    fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    if (c->path != NULL) {
        snprintf(tmp, sizeof(tmp), FS_TR(lang, "Path: %s", "Ruta: %s"), c->path);
        fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    }
    if (c->has_cia) {
        fs_cia_title_hex(c->title_id, hex);
        fs_cia_version_text(c->title_version, ver, sizeof(ver));
        snprintf(tmp, sizeof(tmp), FS_TR(lang, "CIA: title %s, version %s", "CIA: título %s, versión %s"), hex, ver);
        fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
        size_text(c->cia_size, b, sizeof(b));
        snprintf(tmp, sizeof(tmp), FS_TR(lang, "CIA size: %s; contents match their TMD hash", "Tamaño del CIA: %s; el contenido coincide con el hash del TMD"), b);
        fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    }
    if (c->path != NULL) {
        integrity_text(lang, c->site, c->integrity, c->sha256, a, sizeof(a));
        snprintf(tmp, sizeof(tmp), "%s%s", c->has_cia ? ".3dsx: " : "", a);
        fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    }
    if (c->has_cia) {
        integrity_text(lang, c->site, c->cia_integrity, c->cia_sha256, a, sizeof(a));
        snprintf(tmp, sizeof(tmp), "CIA: %s", a);
        fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    }
    if (c->extras == FS_UI_EXTRAS_PLAN && c->extras_files > 0) {
        unsigned f = c->extras_files, r = c->extras_replaced, m = c->extras_conflicts;
        snprintf(tmp, sizeof(tmp), FS_TR(lang, "Extras: %u %s, %u %s (old kept as .bak), %u %s", "Extras: %u %s, %u %s (viejo en .bak), %u %s"), f,
                 f == 1 ? FS_TR(lang, "file", "archivo") : FS_TR(lang, "files", "archivos"), r,
                 r == 1 ? FS_TR(lang, "replaces", "reemplaza") : FS_TR(lang, "replace", "reemplazan"), m,
                 m == 1 ? FS_TR(lang, "conflict", "conflicto") : FS_TR(lang, "conflicts", "conflictos"));
        fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    } else if (c->extras == FS_UI_EXTRAS_REFUSED) {
        snprintf(tmp, sizeof(tmp), "%s", c->extras_error != NULL ? c->extras_error : FS_TR(lang, "Extras: not copied", "Extras: no se copian"));
        fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    }
    return k;
}

void fs_ui_build_reinstall_confirm(fs_lang lang, const char *name, uint64_t title_id, uint16_t title_version, char *title,
                                   size_t tcap, char lines[5][FS_UI_CONFIRM_LINE_MAX])
{
    char tmp[512], ver[16], hex[17];
    snprintf(tmp, sizeof(tmp), FS_TR(lang, "Reinstall %s?", "¿Reinstalar %s?"), name != NULL ? name : "");
    fs_ui_sanitize(tmp, title, tcap);
    fs_cia_title_hex(title_id, hex);
    fs_cia_version_text(title_version, ver, sizeof(ver));
    snprintf(tmp, sizeof(tmp), FS_TR(lang, "Installed: version %s or newer.", "Instalada: versión %s o más nueva."), ver);
    fs_ui_sanitize(tmp, lines[0], FS_UI_CONFIRM_LINE_MAX);
    snprintf(tmp, sizeof(tmp), FS_TR(lang, "Title ID %s.", "ID del título %s."), hex);
    fs_ui_sanitize(tmp, lines[1], FS_UI_CONFIRM_LINE_MAX);
    fs_ui_sanitize(FS_TR(lang, "To reinstall it, the installed copy is removed first.", "Para reinstalarlo se quita antes la copia instalada."), lines[2],
                   FS_UI_CONFIRM_LINE_MAX);
    fs_ui_sanitize(FS_TR(lang, "Data the app keeps in its system save would be lost.", "Los datos que la app guarda en su guardado de sistema se perderían."),
                   lines[3], FS_UI_CONFIRM_LINE_MAX);
    fs_ui_sanitize(FS_TR(lang, "FirmSync does not delete tickets.", "FirmSync no borra tickets."), lines[4], FS_UI_CONFIRM_LINE_MAX);
}

const char *fs_ui_source_format_label(const char *source, bool cia, bool dsx, char *buf, size_t n)
{
    const char *fmt = cia && dsx ? "3DSX+CIA" : cia ? "CIA" : "";
    char tmp[64];
    snprintf(tmp, sizeof(tmp), "%s%s%s", source != NULL ? source : "", source != NULL && fmt[0] != '\0' ? " " : "", fmt);
    snprintf(buf, n, "%s", tmp);
    return buf;
}

void fs_ui_build_model(const fs_ui_view *v, fs_ui_model *m)
{
    memset(m, 0, sizeof(*m));
    m->lang = v->lang == FS_LANG_ES ? 1 : 0;

    if (has(v->version) && v->version[0] >= '0' && v->version[0] <= '9')
        PUTF(m->version, "v%s", v->version);
    else
        PUT(m->version, v->version);
    m->battery_percent = v->battery_percent < 0 ? -1 : (v->battery_percent > 100 ? 100 : v->battery_percent);
    m->charging = v->charging;
    m->wifi_bars = v->wifi_bars < 0 ? -1 : (v->wifi_bars > 3 ? 3 : v->wifi_bars);

    fill_card(&m->cards[0], &v->comps[0], v->lang, v->luma_running, true);
    fill_card(&m->cards[1], &v->comps[1], v->lang, NULL, false);

    m->page = v->page == 1 ? 1 : 0;
    if (!v->busy) {
        m->action_enabled[FS_UI_ACT_CHECK] = v->can_check;
        if (m->page == 0) {
            m->action_enabled[FS_UI_ACT_UPDATE_LUMA] = v->comps[0].enabled && v->comps[0].status == FS_UV_UPDATE;
            m->action_enabled[FS_UI_ACT_UPDATE_GM9] = v->comps[1].enabled && v->comps[1].status == FS_UV_UPDATE;
        }
    }
    /* FS_UI_ACT_SYNC_CTRNAND stays false until milestone 6. */
    fill_app_rows(m, v); /* the rows are always filled; on the Apps page X is the install button */
    if (m->page == 0)
        m->action_enabled[FS_UI_ACT_UPDATE_LUMA] = !v->busy && v->comps[0].enabled && v->comps[0].status == FS_UV_UPDATE;

    fill_footer(m->footer, sizeof(m->footer), v);
    PUT(m->message, v->message);
    m->message_is_error = v->message_is_error;
    m->progress_permille = v->progress_permille < 0 ? -1 : (v->progress_permille > 1000 ? 1000 : v->progress_permille);
    PUT(m->progress_label, v->progress_label);
}
