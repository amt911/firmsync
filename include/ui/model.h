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
    FS_UI_ACT_PAGE_FIRMWARE,     /* 103: D-pad left, or a tap on the "Firmware" tab */
    FS_UI_ACT_PAGE_APPS,         /* 104: D-pad right, or a tap on the "Apps" tab */
    FS_UI_ACT_SELECT_UP,         /* 105: D-pad up (the app moves the selection on the Apps page) */
    FS_UI_ACT_SELECT_DOWN,       /* 106 */
    FS_UI_ACT_TOGGLE_BROWSER,    /* 107: the Universal-DB chip on the Apps page */
    FS_UI_ACT_REMOVE,            /* 108: B on the Apps page, "Remove from list" */
    FS_UI_ACT_SELF_UPDATE,       /* 109: the "Update FirmSync" chip on the Firmware page (only while an update is available) */
    FS_UI_ACT_TOGGLE_SOUND,      /* 110: the note chip in the bottom bar */
} fs_ui_action;

#define FS_UI_MAX_APPS 64 /* = FS_APPS_MAX */

/* The icon column of a row: a tile from the store sheets, or a coloured square with the initial. Zeroed = no column. */
typedef struct {
    bool shown;
    int index;       /* -1 = none */
    uint32_t rgb;    /* 0xRRGGBB */
    char initial[5]; /* one whole UTF-8 character */
} fs_ui_icon;

/* One row of the Apps page (top screen). */
typedef struct {
    char name[25];
    fs_ui_status status;      /* picks the pill colour */
    char status_text[32];     /* pill text */
    char versions[56];        /* "v3.0.0 → v3.0.1", an error text, ... */
    char source[24];   /* "GitLab"...: where its releases come from, "" = not shown */
    bool dimmed;              /* disabled in apps.ini */
    fs_ui_icon icon;          /* Universal-DB results only */
} fs_ui_app_row;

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
    bool progress_spinner;   /* the check spinner is drawn at the top right of the bar */
    char progress_hint[24];  /* "B: cancel", "" = none */
    int page;                /* 0 = Firmware (cards), 1 = Apps (rows) */
    int napps;
    fs_ui_app_row apps[FS_UI_MAX_APPS];
    int app_selected;        /* highlighted row, 0..napps-1 */
    int app_scroll;          /* first visible row */
    char apps_notice[2][100]; /* empty state / apps.ini error, "" = none; shown when napps == 0 */
    char install_line1[24];  /* label of the X button on the Apps page: "Install" / "Update" */
    char install_line2[28];  /*   and the selected app's name */
    bool browser_on;         /* [apps] universal_db_browser: Y searches Universal-DB on the Apps page */
    bool sound_on;           /* [general] sound: how the note chip is drawn */
    char self_pill[56];      /* footer pill of the top screen: "FirmSync v0.2.0 available", "" = none */
    fs_ui_status self_status; /* its colour */
    bool self_chip;          /* Firmware page: the touch chip that starts the self-update is shown */
    int nmissing;            /* apps "Install everything missing" would install (L on the Apps page) */
    int nupdates;            /* installed apps with an update: with any, L is "Update all" instead */
} fs_ui_model;

#endif
