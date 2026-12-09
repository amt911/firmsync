/* What the screens show. Filled by the app (network / file side), drawn by src/ui.c.
 * Plain data, no libctru types, all strings UTF-8 (the console's system font has every accent).
 * Dynamic strings (card fields, status, message...) arrive already translated into `lang`.
 * The producer truncates them to the buffer sizes below (on a UTF-8 boundary); whatever is still
 * too wide for its place on screen the UI shrinks and then ellipsizes ("…"). Control characters
 * (newline, tab...) are drawn as spaces. */
#ifndef FIRMSYNC_UI_MODEL_H
#define FIRMSYNC_UI_MODEL_H

#include <stdbool.h>

typedef enum {
    FS_UI_UNKNOWN = 0,
    FS_UI_CHECKING,
    FS_UI_UP_TO_DATE,
    FS_UI_UPDATE_AVAILABLE,
    FS_UI_DOWNLOADED,
    FS_UI_ERROR,
} fs_ui_status;

typedef struct {
    char label[24]; /* "En ejecución", "En la SD", "Última" */
    char value[24]; /* "v13.5", "—", "21 archivos" */
} fs_ui_field;

typedef struct {
    char title[24];       /* "Luma3DS", "GodMode9" */
    fs_ui_status status;  /* picks the pill colour */
    char status_text[40]; /* pill text: "Al día", "Actualización disponible", "Error"... */
    fs_ui_field fields[3];
    bool note_ok;         /* check mark (true) or warning mark (false) before the note */
    char note[64];        /* "CTRNAND: igual que la SD"; "" = no note line */
} fs_ui_card;

typedef enum {
    FS_UI_ACT_NONE = -1,
    FS_UI_ACT_CHECK = 0,      /* A */
    FS_UI_ACT_UPDATE_LUMA,    /* X */
    FS_UI_ACT_SYNC_CTRNAND,   /* Y */
    FS_UI_ACT_UPDATE_GM9,     /* L */
    FS_UI_ACT_COUNT,
    FS_UI_ACT_LOG = 100,      /* SELECT */
    FS_UI_ACT_EXIT,           /* START */
    FS_UI_ACT_TOGGLE_LANG = 102, /* R, or a touch on the EN/ES chip in the bottom bar */
} fs_ui_action;

typedef struct {
    int lang;                /* 0 = English (default), 1 = Español: fixed labels drawn by ui.c */
    char version[24];        /* "v0.2.0" */
    int battery_percent;     /* 0-100, -1 unknown */
    bool charging;
    int wifi_bars;           /* 0-3, -1 unknown */
    fs_ui_card cards[2];     /* [0] Luma3DS, [1] GodMode9 */
    bool action_enabled[FS_UI_ACT_COUNT];
    char footer[96];         /* "Comprobado hace 1 min — GitHub: 58 consultas libres" */
    char message[128];       /* bottom-screen status line; "" = none */
    bool message_is_error;
    int progress_permille;   /* 0-1000; -1 = no progress bar */
    char progress_label[64]; /* "Descargando GodMode9… 1,2 / 3,4 MB" */
} fs_ui_model;

#endif
