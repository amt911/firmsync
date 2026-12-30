#include "core/ui_text.h"

#include <string.h>

static const char *const TABLE[FS_STR_COUNT][2] = {
    [FS_STR_ACTIONS_TITLE] = {"Actions", "Acciones"},
    [FS_STR_ACTIONS_HINT] = {"Tap or press a button", "Toca o pulsa el botón"},
    [FS_STR_BTN_CHECK_1] = {"Check", "Comprobar"},
    [FS_STR_BTN_CHECK_2] = {"for updates", "actualizaciones"},
    [FS_STR_BTN_LUMA_1] = {"Update", "Actualizar"},
    [FS_STR_BTN_LUMA_2] = {"Luma3DS (SD)", "Luma3DS (SD)"},
    [FS_STR_BTN_SYNC_1] = {"Sync", "Sincronizar"},
    [FS_STR_BTN_SYNC_2] = {"SD to CTRNAND", "SD con CTRNAND"},
    [FS_STR_BTN_GM9_1] = {"Update", "Actualizar"},
    [FS_STR_BTN_GM9_2] = {"GodMode9", "GodMode9"},
    [FS_STR_BAR_LOG] = {"SELECT  Log", "SELECT  Registro"},
    [FS_STR_BAR_EXIT] = {"START  Exit", "START  Salir"},
    [FS_STR_YES] = {"Yes (A)", "Sí (A)"},
    [FS_STR_NO] = {"No (B)", "No (B)"},
    [FS_STR_LOG_TITLE] = {"Log", "Registro"},
    [FS_STR_LOG_HINT_SCROLL] = {"D-pad or stick: scroll", "Cruceta o stick: desplazar"},
    [FS_STR_LOG_HINT_DRAG] = {"Drag with the stylus: scroll", "Arrastrar con el lápiz: desplazar"},
    [FS_STR_LOG_HINT_BACK] = {"B: back", "B: volver"},
    [FS_STR_LOG_BAR_BACK] = {"B  Back", "B  Volver"},
    [FS_STR_LOG_RANGE] = {"Lines %d–%d of %d", "Líneas %d–%d de %d"},
    [FS_STR_LOG_CUT_OLDER] = {"… older lines not shown", "… líneas anteriores sin mostrar"},
    [FS_STR_LOG_CUT_NEWER] = {"… the rest is not shown", "… el resto no se muestra"},
    [FS_STR_NOTES_BTN] = {"What's new|(X)", "Novedades|(X)"},
    [FS_STR_NOTES_NO_TEXT] = {"No text to show here: see the release's page.", "Sin texto que mostrar: mira la página de la versión."},
    [FS_STR_NOTES_NONE] = {"The author wrote no notes for this version.", "El autor no escribió novedades para esta versión."},
    [FS_STR_LOG_CUT_REST] = {"… rest of the line not shown", "… resto de la línea sin mostrar"},
    [FS_STR_LOG_NO_MEMORY] = {"Not enough memory: read 3ds/firmsync/log.txt on a PC",
                              "Sin memoria: lee 3ds/firmsync/log.txt en un PC"},
    [FS_STR_CHARGING] = {"Charging %d %%", "Cargando %d %%"},
    [FS_STR_TAB_FIRMWARE] = {"Firmware", "Firmware"},
    [FS_STR_TAB_APPS] = {"Apps", "Apps"},
    [FS_STR_APPS_HINT] = {"D-pad: page / select", "Cruceta: página / elegir"},
    [FS_STR_BTN_SEARCH_1] = {"Search", "Buscar"},
    [FS_STR_BTN_SEARCH_2] = {"Universal-DB", "Universal-DB"},
    [FS_STR_BTN_ALL_1] = {"Install all", "Instalar todo"},
    [FS_STR_BTN_ALL_2] = {"missing apps", "lo que falta"},
    [FS_STR_BTN_UPD_ALL_1] = {"Update all", "Actualizar todo"},
    [FS_STR_BTN_UPD_ALL_2] = {"installed apps", "lo instalado"},
    [FS_STR_CHIP_UDB_ON] = {"Universal-DB: on", "Universal-DB: sí"},
    [FS_STR_CHIP_UDB_OFF] = {"Universal-DB: off", "Universal-DB: no"},
    [FS_STR_APPS_HINT_REMOVE] = {"B: remove from list", "B: quitar de la lista"},
    [FS_STR_CHIP_SELF] = {"Update FirmSync", "Actualizar FirmSync"},
    [FS_STR_PICK_OK] = {"OK", "OK"},
    [FS_STR_PICK_HINT] = {"A or tap: mark   START: install", "A o tocar: marcar   START: instalar"},
    [FS_STR_PICK_BAR] = {"B  Cancel", "B  Cancelar"},
    [FS_STR_CHOICE_FIRST] = {"Use saved|(A)", "Usar guardados|(A)"},
    [FS_STR_CHOICE_SECOND] = {"Keep this|console's (X)", "Los de la|consola (X)"},
    [FS_STR_CHOICE_LATER] = {"Later|(B)", "Luego|(B)"},
    [FS_STR_LIST_HINT] = {"A: open   B: back", "A: abrir   B: volver"},
    [FS_STR_BTN_DL_LUMA_1] = {"Install", "Instalar"},
    [FS_STR_BTN_DL_LUMA_2] = {"Luma3DS", "Luma3DS"},
    [FS_STR_BTN_DL_GM9_1] = {"Install", "Instalar"},
    [FS_STR_BTN_DL_GM9_2] = {"GodMode9", "GodMode9"},
};

const char *fs_ui_text(int lang, int id)
{
    if (id < 0 || id >= FS_STR_COUNT)
        return "";
    return TABLE[id][lang == 1 ? 1 : 0];
}

/* Length (1-4) of the well-formed UTF-8 sequence at s, or 0 if there is none (lone continuation
 * byte, bytes 0xC0/0xC1/0xF5+, overlong forms, surrogates, > U+10FFFF, truncated, or a byte that
 * is not a continuation inside the sequence). */
static size_t utf8_seq_len(const char *s)
{
    unsigned char c = (unsigned char)s[0];
    size_t len;
    unsigned char lo = 0x80, hi = 0xBF; /* allowed range of the second byte */
    if (c < 0x80)
        return 1;
    if (c < 0xC2 || c > 0xF4)
        return 0;
    if (c < 0xE0) {
        len = 2;
    } else if (c < 0xF0) {
        len = 3;
        if (c == 0xE0)
            lo = 0xA0; /* no overlong */
        if (c == 0xED)
            hi = 0x9F; /* no surrogates */
    } else {
        len = 4;
        if (c == 0xF0)
            lo = 0x90;
        if (c == 0xF4)
            hi = 0x8F;
    }
    for (size_t k = 1; k < len; k++) {
        unsigned char b = (unsigned char)s[k]; /* a NUL fails the range test: truncated */
        if (k == 1 ? (b < lo || b > hi) : (b & 0xC0) != 0x80)
            return 0;
    }
    return len;
}

size_t fs_ui_sanitize(const char *in, char *out, size_t cap)
{
    size_t n = 0;
    if (cap == 0)
        return 0;
    if (in == NULL)
        in = "";
    for (size_t i = 0; in[i] != '\0';) {
        size_t len = utf8_seq_len(in + i);
        if (len == 0) { /* invalid or truncated: the offending byte becomes a space */
            if (n + 1 >= cap)
                break;
            out[n++] = ' ';
            i++;
        } else if (len == 1) {
            unsigned char c = (unsigned char)in[i];
            if (n + 1 >= cap)
                break;
            out[n++] = (c < 0x20 || c == 0x7F) ? ' ' : (char)c;
            i++;
        } else {
            if (n + len >= cap)
                break;
            memcpy(out + n, in + i, len);
            n += len;
            i += len;
        }
    }
    out[n] = '\0';
    return n;
}

bool fs_ui_utf8_pop(char *s)
{
    size_t n = strlen(s);
    if (n == 0)
        return false;
    n--;
    while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80)
        n--;
    s[n] = '\0';
    return true;
}
