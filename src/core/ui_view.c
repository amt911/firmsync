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

    /* An error comes first; otherwise the CTRNAND comparison (the status pill already says "downloaded"). */
    if (on && c->status == FS_UV_ERROR) {
        PUT(card->note, has(c->error) ? c->error : FS_TR(lang, "Error", "Error"));
        card->note_ok = false;
    } else if (on && has(c->ctrnand)) {
        PUT(card->note, c->ctrnand);
        card->note_ok = c->ctrnand_ok;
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

int fs_ui_build_zip_confirm(fs_lang lang, const fs_ui_zip_confirm *c, char *title, size_t tcap,
                            char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX])
{
    char tmp[512], a[64], b[64], ver[24], hex[17];
    int n = 0;
    const char *nm = c->name != NULL ? c->name : "", *tg = c->tag != NULL ? c->tag : "";
    snprintf(tmp, sizeof(tmp), c->update ? FS_TR(lang, "Update %s?", "¿Actualizar %s?") : FS_TR(lang, "Install %s?", "¿Instalar %s?"), nm);
    fs_ui_sanitize(tmp, title, tcap);
    snprintf(tmp, sizeof(tmp), "%s %s", nm, tg);
    fs_ui_sanitize(tmp, lines[n++], FS_UI_CONFIRM_LINE_MAX);
    const bool payload = c->payload != NULL && c->payload[0] != '\0';
    if (payload) {
        snprintf(tmp, sizeof(tmp), FS_TR(lang, "FIRM (valid): SD luma/payloads/%s", "FIRM (válido): SD luma/payloads/%s"), c->payload);
        fs_ui_sanitize(tmp, lines[n++], FS_UI_CONFIRM_LINE_MAX);
    }
    if (c->has_cia) {
        fs_cia_version_text(c->title_version, ver, sizeof(ver));
        fs_cia_title_hex(c->title_id, hex);
        size_text(c->cia_size, a, sizeof(a));
        snprintf(tmp, sizeof(tmp),
                 FS_TR(lang, "CIA: title %s, version %s; %s; contents match the TMD", "CIA: título %s, versión %s; %s; contenido acorde al TMD"), hex,
                 ver, a);
        fs_ui_sanitize(tmp, lines[n++], FS_UI_CONFIRM_LINE_MAX);
    }
    unsigned files = c->nwrite + c->nreplace + c->nconflict + c->nidentical;
    if (files > 0) {
        char parts[200] = "";
        size_t u = 0;
        const unsigned counts[4] = {c->nwrite, c->nreplace, c->nconflict, c->nidentical};
        const char *labels[4] = {FS_TR(lang, "new", "nuevos"), FS_TR(lang, "replaced with .bak", "reemplazados con .bak"), FS_TR(lang, "as .new", "como .new"),
                                 FS_TR(lang, "identical", "idénticos")};
        for (int k = 0; k < 4; k++) {
            if (counts[k] > 0 && u < sizeof(parts)) {
                u += (size_t)snprintf(parts + u, sizeof(parts) - u, "%s%s: %u", u > 0 ? ", " : "", labels[k], counts[k]);
            }
        }
        snprintf(tmp, sizeof(tmp), FS_TR(lang, "Files: %u (%s)", "Archivos: %u (%s)"), files, parts);
        fs_ui_sanitize(tmp, lines[n++], FS_UI_CONFIRM_LINE_MAX);
    }
    if (c->nwrite + c->nreplace + c->nconflict > 0 && c->first_dest != NULL && c->first_dest[0] != '\0') {
        bool several = c->nwrite + c->nreplace + c->nconflict > 1;
        snprintf(tmp, sizeof(tmp), several ? FS_TR(lang, "Into %s and others; hashes in the log", "En %s y otros; hashes en el log") : FS_TR(lang, "Into %s; hashes in the log", "En %s; hashes en el log"), c->first_dest);
        fs_ui_sanitize(tmp, lines[n++], FS_UI_CONFIRM_LINE_MAX);
    }
    if (c->nconflict > 0 && c->nconflict_names > 0) {
        size_t u = (size_t)snprintf(tmp, sizeof(tmp), ".new: ");
        for (unsigned i = 0; i < c->nconflict_names && i < 2 && u < sizeof(tmp); i++) {
            u += (size_t)snprintf(tmp + u, sizeof(tmp) - u, "%s%s", i > 0 ? ", " : "", c->conflict_names[i]);
        }
        fs_ui_sanitize(tmp, lines[n++], FS_UI_CONFIRM_LINE_MAX);
    }
    integrity_text(lang, c->site, c->integrity, c->sha256, b, sizeof(b));
    snprintf(tmp, sizeof(tmp), "zip: %s", b);
    fs_ui_sanitize(tmp, lines[n++], FS_UI_CONFIRM_LINE_MAX);
    if (c->kept != NULL && c->kept[0] != '\0' && n < FS_UI_CONFIRM_MAX_LINES) {
        snprintf(tmp, sizeof(tmp), FS_TR(lang, "Settings kept: %s", "Ajustes guardados: %s"), c->kept);
        fs_ui_sanitize(tmp, lines[n++], FS_UI_CONFIRM_LINE_MAX);
    }
    const char *note = payload ? FS_TR(lang, "Hold START at boot to choose a payload", "Mantén START al arrancar para elegir payload") : c->note;
    if (note != NULL && note[0] != '\0' && n < FS_UI_CONFIRM_MAX_LINES) {
        fs_ui_sanitize(note, lines[n++], FS_UI_CONFIRM_LINE_MAX);
    }
    return n;
}

void fs_ui_build_pick_title(fs_lang lang, const char *app, char *out, size_t n)
{
    char tmp[256];
    snprintf(tmp, sizeof(tmp), FS_TR(lang, "Which files of %s?", "¿Qué archivos de %s?"), app != NULL ? app : "");
    fs_ui_sanitize(tmp, out, n);
}

void fs_ui_build_pick_row(fs_lang lang, const char *name, uint64_t size, bool has_size, bool marked, char *out, size_t n)
{
    (void)lang;
    char tmp[256], sz[32];
    if (has_size) {
        size_text(size, sz, sizeof(sz));
        snprintf(tmp, sizeof(tmp), "[%c] %s  %s", marked ? 'x' : ' ', name != NULL ? name : "", sz);
    } else {
        snprintf(tmp, sizeof(tmp), "[%c] %s", marked ? 'x' : ' ', name != NULL ? name : "");
    }
    fs_ui_sanitize(tmp, out, n);
}

void fs_ui_build_pick_marked(fs_lang lang, int marked, char *out, size_t n)
{
    snprintf(out, n, "%d %s", marked, marked == 1 ? FS_TR(lang, "marked", "marcado") : FS_TR(lang, "marked", "marcados"));
}

void fs_ui_build_pick_more(fs_lang lang, char *out, size_t n)
{
    snprintf(out, n, "%s", FS_TR(lang, "More files than fit here: write the exact name in apps.ini.", "Hay más archivos de los que caben: escribe el nombre exacto en apps.ini."));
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
    if (c->kept != NULL && c->kept[0] != '\0' && k < FS_UI_CONFIRM_MAX_LINES) {
        snprintf(tmp, sizeof(tmp), FS_TR(lang, "Settings kept: %s", "Ajustes guardados: %s"), c->kept);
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

/* ---- Universal-DB browser -------------------------------------------------------------------- */

static void formats_text(const fs_ui_udb_entry *e, char *buf, size_t n)
{
    char a[40] = "", b[40] = "";
    if (e->has_3dsx) {
        size_text(e->size_3dsx, a, sizeof(a));
    }
    if (e->has_cia) {
        size_text(e->size_cia, b, sizeof(b));
    }
    if (e->has_3dsx && e->has_cia)
        snprintf(buf, n, ".3dsx %s, .cia %s", a, b);
    else if (e->has_3dsx)
        snprintf(buf, n, ".3dsx %s", a);
    else
        snprintf(buf, n, ".cia %s", b);
}

#define UDB_ICON_DEFAULT_RGB 0x30406au

/* Length of the UTF-8 character at s, 0 when it is cut or malformed. */
static size_t utf8_char_len(const char *s)
{
    unsigned char c = (unsigned char)s[0];
    size_t n = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
    for (size_t i = 1; i < n; i++) {
        if (((unsigned char)s[i] & 0xC0) != 0x80) {
            return 0;
        }
    }
    return n;
}

void fs_ui_build_udb_icon(const fs_ui_udb_entry *e, fs_ui_icon *out)
{
    memset(out, 0, sizeof(*out));
    out->shown = true;
    out->index = e->icon_index;
    out->rgb = e->has_color ? e->color : UDB_ICON_DEFAULT_RGB;
    size_t n = has(e->title) ? utf8_char_len(e->title) : 0;
    if (n == 0 || (unsigned char)e->title[0] < 0x20) {
        strcpy(out->initial, "?");
    } else {
        memcpy(out->initial, e->title, n);
        if (n == 1 && e->title[0] >= 'a' && e->title[0] <= 'z') {
            out->initial[0] = (char)(e->title[0] - 32);
        }
    }
}

void fs_ui_build_udb_row(fs_lang lang, const fs_ui_udb_entry *e, fs_ui_app_row *row)
{
    memset(row, 0, sizeof(*row));
    PUT(row->name, e->title);
    PUTF(row->versions, "%s%s%s", has(e->author) ? e->author : DASH, has(e->version) ? "  ·  " : "", has(e->version) ? e->version : "");
    PUT(row->source, e->has_3dsx && e->has_cia ? "3DSX+CIA" : e->has_cia ? "CIA" : "3DSX");
    row->status = e->listed ? FS_UI_UP_TO_DATE : FS_UI_UNKNOWN;
    PUT(row->status_text, e->listed ? FS_TR(lang, "In your list", "En tu lista") : "");
    fs_ui_build_udb_icon(e, &row->icon);
}

/* Longest prefix of s that fits `max` bytes, cut at a space when it can be, never inside a UTF-8 sequence. */
static size_t wrap_len(const char *s, size_t max)
{
    size_t len = strlen(s);
    if (len <= max)
        return len;
    size_t cut = max;
    while (cut > 0 && ((unsigned char)s[cut] & 0xC0) == 0x80)
        cut--;
    for (size_t i = cut; i > max / 2; i--) {
        if (s[i] == ' ')
            return i;
    }
    return cut;
}

int fs_ui_build_udb_entry_confirm(fs_lang lang, const fs_ui_udb_entry *e, char *title, size_t tcap,
                                  char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX])
{
    char tmp[512], f[96];
    int k = 0;
    snprintf(tmp, sizeof(tmp), e->listed ? FS_TR(lang, "%s (in your list)", "%s (ya en tu lista)") : FS_TR(lang, "Add %s?", "¿Añadir %s?"),
             has(e->title) ? e->title : "");
    fs_ui_sanitize(tmp, title, tcap);
    snprintf(tmp, sizeof(tmp), FS_TR(lang, "By %s   Version %s", "De %s   Versión %s"), has(e->author) ? e->author : DASH,
             has(e->version) ? e->version : DASH);
    fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    formats_text(e, f, sizeof(f));
    fs_ui_sanitize(f, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    if (e->ambiguous) {
        fs_ui_sanitize(FS_TR(lang, "Several files per format: pick one by hand in apps.ini.", "Varios archivos por formato: elige uno a mano en apps.ini."),
                       lines[k++], FS_UI_CONFIRM_LINE_MAX);
    }
    if (has(e->description)) {
        char d[200];
        fs_ui_sanitize(e->description, d, sizeof(d));
        const char *p = d;
        for (int row = 0; row < 2 && *p != '\0'; row++) {
            size_t n = wrap_len(p, 44);
            char one[FS_UI_CONFIRM_LINE_MAX];
            bool more = row == 1 && p[n] != '\0';
            snprintf(one, sizeof(one), "%.*s%s", (int)n, p, more ? "…" : "");
            fs_ui_sanitize(one, lines[k++], FS_UI_CONFIRM_LINE_MAX);
            p += n;
            while (*p == ' ')
                p++;
        }
    }
    if (!e->listed) {
        fs_ui_sanitize(FS_TR(lang, "Yes adds it to apps.ini, then asks to install.", "Sí lo añade a apps.ini y luego pide instalarlo."),
                       lines[k++], FS_UI_CONFIRM_LINE_MAX);
    }
    return k;
}

int fs_ui_build_remove_confirm(fs_lang lang, const char *name, char *title, size_t tcap,
                               char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX])
{
    char tmp[512];
    snprintf(tmp, sizeof(tmp), FS_TR(lang, "Remove %s?", "¿Quitar %s?"), name != NULL ? name : "");
    fs_ui_sanitize(tmp, title, tcap);
    fs_ui_sanitize(FS_TR(lang, "It leaves your list (its section of apps.ini).", "Sale de tu lista (su sección de apps.ini)."), lines[0],
                   FS_UI_CONFIRM_LINE_MAX);
    fs_ui_sanitize(FS_TR(lang, "The app stays installed on the SD card.", "La app sigue instalada en la tarjeta SD."), lines[1],
                   FS_UI_CONFIRM_LINE_MAX);
    fs_ui_sanitize(FS_TR(lang, "FirmSync stops checking it for updates.", "FirmSync deja de comprobar sus actualizaciones."), lines[2],
                   FS_UI_CONFIRM_LINE_MAX);
    return 3;
}

int fs_ui_build_install_all_confirm(fs_lang lang, const char *const *names, const unsigned char *flags, size_t n, char *title, size_t tcap,
                                    char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX], bool update)
{
    char tmp[512];
    int k = 0;
    if (update) {
        snprintf(tmp, sizeof(tmp), n == 1 ? FS_TR(lang, "Update %u app?", "¿Actualizar %u app?") : FS_TR(lang, "Update %u apps?", "¿Actualizar %u apps?"),
                 (unsigned)n);
    } else {
        snprintf(tmp, sizeof(tmp),
                 n == 1 ? FS_TR(lang, "Install %u missing app?", "¿Instalar %u app que falta?")
                        : FS_TR(lang, "Install %u missing apps?", "¿Instalar %u apps que faltan?"),
                 (unsigned)n);
    }
    fs_ui_sanitize(tmp, title, tcap);
    size_t shown = n > 5 ? 4 : n; /* five lines for names: with more than five, four names and an "and N more" line */
    for (size_t i = 0; i < shown; i++) {
        unsigned f = flags != NULL ? flags[i] : 0;
        snprintf(tmp, sizeof(tmp), "%s%s%s", names[i], (f & FS_UI_ALL_CIA) ? FS_TR(lang, " (CIA, asks again)", " (CIA, pregunta)") : "",
                 (f & FS_UI_ALL_EXTRAS) ? " +extras" : "");
        fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    }
    if (n > shown) {
        snprintf(tmp, sizeof(tmp), FS_TR(lang, "... and %u more", "... y %u más"), (unsigned)(n - shown));
        fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    }
    fs_ui_sanitize(FS_TR(lang, "One after another; each one gets its own result.", "Una tras otra; cada una tiene su propio resultado."),
                   lines[k++], FS_UI_CONFIRM_LINE_MAX);
    return k;
}

void fs_ui_update_name(const char *name, const char *from, const char *to, char *out, size_t cap)
{
    bool both = from[0] != '\0' && strcmp(from, to) != 0;
    snprintf(out, cap, "%s: %s%s%s", name, both ? from : "", both ? " -> " : "", to);
}

static const char *stop_text(fs_lang lang, fs_all_stop stop)
{
    switch (stop) {
    case FS_ALL_STOP_CANCELLED: return FS_TR(lang, "cancelled", "cancelado");
    case FS_ALL_STOP_NETWORK: return FS_TR(lang, "network error", "error de red");
    case FS_ALL_STOP_RATE: return FS_TR(lang, "the site is limiting requests", "el sitio limita las consultas");
    case FS_ALL_STOP_SD: return FS_TR(lang, "SD card write failed", "falló la escritura en la SD");
    case FS_ALL_STOP_MEMORY: return FS_TR(lang, "out of memory", "sin memoria");
    case FS_ALL_STOP_BATTERY: return FS_TR(lang, "battery too low", "batería demasiado baja");
    case FS_ALL_STOP_NONE:
    default: return "";
    }
}

void fs_ui_build_install_all_result(fs_lang lang, unsigned installed, unsigned total, const char *const *failed, unsigned nfailed,
                                    unsigned skipped, const char *stopped_at, fs_all_stop stop, char *out, size_t cap, bool update)
{
    char tmp[512];
    int n = snprintf(tmp, sizeof(tmp), update ? FS_TR(lang, "%u of %u updated", "%u de %u actualizadas") : FS_TR(lang, "%u of %u installed", "%u de %u instaladas"),
                     installed, total);
    if (nfailed > 0) {
        n += snprintf(tmp + n, sizeof(tmp) - (size_t)n, "; %s: ", FS_TR(lang, "failed", "fallaron"));
        for (unsigned i = 0; i < nfailed && (size_t)n < sizeof(tmp) - 1; i++) {
            n += snprintf(tmp + n, sizeof(tmp) - (size_t)n, "%s%s", i > 0 ? ", " : "", failed[i]);
        }
    }
    if (skipped > 0 && (size_t)n < sizeof(tmp) - 1) {
        n += snprintf(tmp + n, sizeof(tmp) - (size_t)n, FS_TR(lang, "; %u skipped", "; %u omitidas"), skipped);
    }
    if (stop != FS_ALL_STOP_NONE && (size_t)n < sizeof(tmp) - 1) {
        n += snprintf(tmp + n, sizeof(tmp) - (size_t)n, "; %s %s: %s", FS_TR(lang, "stopped at", "parada en"), stopped_at != NULL ? stopped_at : "?",
                      stop_text(lang, stop));
    }
    if ((size_t)n < sizeof(tmp) - 1) {
        snprintf(tmp + n, sizeof(tmp) - (size_t)n, ".");
    }
    fs_ui_sanitize(tmp, out, cap);
}

/* The pill about FirmSync's own release (top screen footer) and the chip that starts the self-update. */
static void fill_self(fs_ui_model *m, const fs_ui_view *v)
{
    const fs_lang l = v->lang;
    const char *tag = has(v->self_tag) ? v->self_tag : "?";
    m->self_pill[0] = '\0';
    m->self_status = FS_UI_UNKNOWN;
    m->self_chip = false;
    switch (v->self) {
    case FS_UV_SELF_AVAILABLE:
        PUTF(m->self_pill, FS_TR(l, "FirmSync %s available", "FirmSync %s disponible"), tag);
        m->self_status = FS_UI_UPDATE_AVAILABLE;
        m->self_chip = m->page == 0 && !v->busy;
        break;
    case FS_UV_SELF_DEV:
        PUTF(m->self_pill, FS_TR(l, "Dev build · latest %s", "Compilación de desarrollo · última %s"), tag);
        break;
    case FS_UV_SELF_DEV_NONE:
        PUT(m->self_pill, FS_TR(l, "Dev build · no release yet", "Compilación de desarrollo · sin versión publicada"));
        break;
    case FS_UV_SELF_REFUSED:
        if (has(v->self_reason)) {
            PUTF(m->self_pill, FS_TR(l, "Update refused: %s", "Actualización rechazada: %s"), v->self_reason);
        } else {
            PUT(m->self_pill, FS_TR(l, "FirmSync update refused", "Actualización de FirmSync rechazada"));
        }
        m->self_status = FS_UI_ERROR;
        break;
    case FS_UV_SELF_PUBLISHING: /* neutral: nothing is wrong, the files just are not there yet */
        PUTF(m->self_pill, FS_TR(l, "FirmSync %s is being published", "FirmSync %s se está publicando"), tag);
        break;
    case FS_UV_SELF_OFF:
        if (has(v->self_reason)) {
            PUTF(m->self_pill, FS_TR(l, "Self-update off: %s", "Sin autoactualización: %s"), v->self_reason);
        } else {
            PUT(m->self_pill, FS_TR(l, "Self-update off", "Sin autoactualización"));
        }
        break;
    case FS_UV_SELF_NONE:
    default:
        break;
    }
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
    if (m->page == 0 && !v->busy) {
        m->action_enabled[FS_UI_ACT_SYNC_CTRNAND] = v->sync_offered; /* Y: copy SD to CTRNAND */
    }
    fill_app_rows(m, v); /* the rows are always filled; on the Apps page X is the install button */
    if (m->page == 0)
        m->action_enabled[FS_UI_ACT_UPDATE_LUMA] = !v->busy && v->comps[0].enabled && v->comps[0].status == FS_UV_UPDATE;

    fill_self(m, v);
    m->browser_on = v->browser_on;
    m->sound_on = v->sound_on;
    m->nmissing = v->nmissing < 0 ? 0 : v->nmissing;
    m->nupdates = v->nupdates < 0 ? 0 : v->nupdates;
    if (m->page == 1 && !v->busy) {
        m->action_enabled[FS_UI_ACT_SYNC_CTRNAND] = v->browser_on && v->can_check; /* Y: Search */
        m->action_enabled[FS_UI_ACT_UPDATE_GM9] = m->nupdates > 0 || m->nmissing > 0; /* L: update all; with no update, install everything missing */
    }

    fill_footer(m->footer, sizeof(m->footer), v);
    PUT(m->message, v->message);
    m->message_is_error = v->message_is_error;
    m->progress_permille = v->progress_permille < 0 ? -1 : (v->progress_permille > 1000 ? 1000 : v->progress_permille);
    PUT(m->progress_label, v->progress_label);
    m->progress_spinner = v->progress_spinner;
    PUT(m->progress_hint, v->progress_hint);
}

int fs_ui_build_self_confirm(fs_lang lang, const char *running, const char *tag, const char *asset, uint64_t size,
                             const uint8_t sha256[FS_SHA256_SIZE], const char *dest, bool dry_run, char *title, size_t tcap,
                             char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX])
{
    char tmp[512], sz[32];
    const char *r = running != NULL ? running : "", *t = tag != NULL ? tag : "";
    int k = 0;
    fs_ui_sanitize(FS_TR(lang, "Update FirmSync?", "¿Actualizar FirmSync?"), title, tcap);
    snprintf(tmp, sizeof(tmp), "%s%s -> %s%s", r[0] >= '0' && r[0] <= '9' ? "v" : "", r, t[0] >= '0' && t[0] <= '9' ? "v" : "", t);
    fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    size_text(size, sz, sizeof(sz));
    snprintf(tmp, sizeof(tmp), FS_TR(lang, "File: %s, %s", "Archivo: %s, %s"), asset != NULL ? asset : "", sz);
    fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    if (dest != NULL) {
        snprintf(tmp, sizeof(tmp), FS_TR(lang, "Replaces: %s (.bak kept)", "Reemplaza: %s (se guarda .bak)"), dest);
    } else {
        snprintf(tmp, sizeof(tmp), "%s", FS_TR(lang, "Installs: HOME Menu (CIA), over the current one", "Instala: menú HOME (CIA), sobre el actual"));
    }
    fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    integrity_text(lang, "GitHub", FS_UI_INTEGRITY_SHA256, sha256, tmp, sizeof(tmp));
    fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    if (dry_run) {
        fs_ui_sanitize(FS_TR(lang, "Dry run: checked, nothing is written", "Simulacro: se comprueba, no se escribe nada"), lines[k++], FS_UI_CONFIRM_LINE_MAX);
    }
    return k;
}

/* ---- Luma3DS on the SD ---- */

#define LUMA_LINE_FIT 56 /* characters of a confirmation line that stay readable on the bottom screen */

static void short_hash(const uint8_t sha[FS_SHA256_SIZE], char out[9])
{
    snprintf(out, 9, "%02x%02x%02x%02x", sha[0], sha[1], sha[2], sha[3]);
}

static void version_or_none(fs_lang lang, bool have, const fs_version_t *v, char *out, size_t n)
{
    if (have) {
        fs_version_format(v, out, n);
    } else {
        snprintf(out, n, "%s", FS_TR(lang, "none", "ninguna"));
    }
}

int fs_ui_build_luma_confirm(fs_lang lang, const fs_ui_luma_confirm *c, char *title, size_t tcap,
                             char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX])
{
    const fs_luma_plan *p = c->plan;
    char tmp[512], nv[24], sv[24], rv[24];
    int k = 0;
    version_or_none(lang, p->have_new, &p->new_version, nv, sizeof(nv));
    snprintf(tmp, sizeof(tmp), p->not_luma_forced ? FS_TR(lang, "Replace boot.firm with %s?", "¿Reemplazar boot.firm por %s?")
                                                   : FS_TR(lang, "Install Luma3DS %s?", "¿Instalar Luma3DS %s?"),
             nv);
    fs_ui_sanitize(tmp, title, tcap);
    if (!c->have_sd && p->n > 0 && p->steps[p->n - 1].old_exists) {
        snprintf(sv, sizeof(sv), "%s", FS_TR(lang, "not Luma", "no es Luma")); /* a boot.firm that is not Luma3DS */
    } else {
        version_or_none(lang, c->have_sd, &c->sd, sv, sizeof(sv));
    }
    version_or_none(lang, c->have_running, &c->running, rv, sizeof(rv));
    snprintf(tmp, sizeof(tmp), FS_TR(lang, "On the SD: %s. Running: %s. New: %s.", "En la SD: %s. En marcha: %s. Nueva: %s."), sv, rv, nv);
    fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    /* Per file: "old -> new  dest" (hashes first, so a long destination can never hide them). A destination too long for
     * the line goes on its own line; when that makes more lines than fit, the folding is dropped. */
    int fold_from = k;
    for (int fold = 1; fold >= 0; fold--) {
        k = fold_from;
        for (size_t i = 0; i < p->n; i++) {
            const fs_luma_step *st = &p->steps[i];
            char nh[9], oh[9], hs[64];
            short_hash(st->new_sha256, nh);
            if (!st->write) {
                snprintf(hs, sizeof(hs), FS_TR(lang, "same %s (skipped)", "igual %s (se omite)"), nh);
            } else if (st->old_exists) {
                short_hash(st->old_sha256, oh);
                snprintf(hs, sizeof(hs), "%s -> %s", oh, nh);
            } else {
                snprintf(hs, sizeof(hs), FS_TR(lang, "none -> %s", "ninguno -> %s"), nh);
            }
            if (fold && strlen(hs) + 2 + strlen(st->dest) > LUMA_LINE_FIT) {
                fs_ui_sanitize(hs, lines[k++], FS_UI_CONFIRM_LINE_MAX);
                snprintf(tmp, sizeof(tmp), "  %s", st->dest);
            } else {
                snprintf(tmp, sizeof(tmp), "%s  %s", hs, st->dest);
            }
            fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
        }
        if (k + 1 + (c->dry_run ? 1 : 0) <= FS_UI_CONFIRM_MAX_LINES) {
            break; /* the note and the dry-run line still fit */
        }
    }
    if (p->not_luma_forced) {
        fs_ui_sanitize(FS_TR(lang, "The SD boot.firm is NOT Luma3DS; kept as .bak", "El boot.firm de la SD NO es Luma3DS; queda como .bak"), lines[k++],
                       FS_UI_CONFIRM_LINE_MAX);
    } else if (p->sd_firm_missing) {
        fs_ui_sanitize(FS_TR(lang, "No boot.firm on the SD yet: this adds one (boot.firm last)", "Aún no hay boot.firm en la SD: esto añade uno (boot.firm el último)"), lines[k++],
                       FS_UI_CONFIRM_LINE_MAX);
    } else {
        fs_ui_sanitize(FS_TR(lang, "Old files are kept as .bak; boot.firm is written last", "Los archivos viejos quedan como .bak; boot.firm se escribe el último"), lines[k++],
                       FS_UI_CONFIRM_LINE_MAX);
    }
    if (c->dry_run) {
        fs_ui_sanitize(FS_TR(lang, "Dry run: checked, nothing is written", "Simulacro: se comprueba, no se escribe nada"), lines[k++], FS_UI_CONFIRM_LINE_MAX);
    }
    return k;
}

#define SENTENCE_WIDTH 46

int fs_ui_build_sentence_confirm(const char *title_text, const char *sentence, char *title, size_t tcap,
                                 char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX])
{
    fs_ui_sanitize(title_text != NULL ? title_text : "", title, tcap);
    const char *s = sentence != NULL ? sentence : "";
    int k = 0;
    while (*s != '\0' && k < FS_UI_CONFIRM_MAX_LINES) {
        while (*s == ' ') {
            s++;
        }
        size_t len = strlen(s), cut = len;
        if (len > SENTENCE_WIDTH) {
            cut = SENTENCE_WIDTH;
            while (cut > 0 && s[cut] != ' ') {
                cut--;
            }
            if (cut == 0) {
                cut = SENTENCE_WIDTH;
            }
        }
        char piece[FS_UI_CONFIRM_LINE_MAX + 1];
        size_t n = cut < FS_UI_CONFIRM_LINE_MAX ? cut : FS_UI_CONFIRM_LINE_MAX - 1;
        memcpy(piece, s, n);
        piece[n] = '\0';
        fs_ui_sanitize(piece, lines[k++], FS_UI_CONFIRM_LINE_MAX);
        s += cut;
    }
    return k;
}

int fs_ui_build_notluma_confirm(fs_lang lang, const fs_luma_plan *p, char *title, size_t tcap,
                                char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX])
{
    int k = fs_ui_build_sentence_confirm(FS_TR(lang, "boot.firm is not Luma3DS", "boot.firm no es Luma3DS"),
                                         FS_TR(lang, "The SD boot.firm is not Luma3DS (another FIRM that someone boots). Replace it anyway? It is kept as .bak.",
                                               "El boot.firm de la SD no es Luma3DS (otro FIRM que alguien arranca). ¿Reemplazarlo igualmente? Queda como .bak."),
                                         title, tcap, lines);
    if (p->n == 0 || k > FS_UI_CONFIRM_MAX_LINES - 3) {
        return k;
    }
    const fs_luma_step *st = &p->steps[p->n - 1]; /* boot.firm is the last step */
    char tmp[512], oh[9], nh[9], nv[24];
    short_hash(st->old_sha256, oh);
    short_hash(st->new_sha256, nh);
    snprintf(tmp, sizeof(tmp), FS_TR(lang, "File: %s", "Archivo: %s"), st->dest);
    fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    snprintf(tmp, sizeof(tmp), FS_TR(lang, "Now %s -> new %s", "Ahora %s -> nuevo %s"), oh, nh);
    fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    version_or_none(lang, p->have_new, &p->new_version, nv, sizeof(nv));
    snprintf(tmp, sizeof(tmp), FS_TR(lang, "Detected: no Luma3DS version text. The release is %s.", "Detectado: sin texto de versión de Luma3DS. La nueva es %s."), nv);
    fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    return k;
}
