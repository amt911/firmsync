#include "core/ui_view.h"

#include <stdio.h>
#include <string.h>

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

    if (!v->busy) {
        m->action_enabled[FS_UI_ACT_CHECK] = v->can_check;
        m->action_enabled[FS_UI_ACT_UPDATE_LUMA] = v->comps[0].enabled && v->comps[0].status == FS_UV_UPDATE;
        m->action_enabled[FS_UI_ACT_UPDATE_GM9] = v->comps[1].enabled && v->comps[1].status == FS_UV_UPDATE;
    }
    /* FS_UI_ACT_SYNC_CTRNAND stays false until milestone 6. */

    fill_footer(m->footer, sizeof(m->footer), v);
    PUT(m->message, v->message);
    m->message_is_error = v->message_is_error;
    m->progress_permille = v->progress_permille < 0 ? -1 : (v->progress_permille > 1000 ? 1000 : v->progress_permille);
    PUT(m->progress_label, v->progress_label);
}
