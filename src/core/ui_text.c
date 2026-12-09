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
    [FS_STR_CHARGING] = {"Charging %d %%", "Cargando %d %%"},
};

const char *fs_ui_text(int lang, fs_ui_str id)
{
    if ((int)id < 0 || id >= FS_STR_COUNT)
        return "";
    return TABLE[id][lang == 1 ? 1 : 0];
}

size_t fs_ui_sanitize(const char *in, char *out, size_t cap)
{
    size_t n = 0;
    if (cap == 0)
        return 0;
    if (in == NULL)
        in = "";
    for (size_t i = 0; in[i] != '\0';) {
        unsigned char c = (unsigned char)in[i];
        size_t len = 1;
        if (c >= 0xF0)
            len = 4;
        else if (c >= 0xE0)
            len = 3;
        else if (c >= 0xC0)
            len = 2;
        if (len == 1) {
            if (n + 1 >= cap)
                break;
            out[n++] = (c < 0x20 || c == 0x7F) ? ' ' : (char)c;
            i++;
            continue;
        }
        /* multi-byte: copy whole, if all its bytes exist and fit */
        size_t avail = 0;
        while (avail < len && in[i + avail] != '\0')
            avail++;
        if (avail < len || n + len >= cap)
            break;
        memcpy(out + n, in + i, len);
        n += len;
        i += len;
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
