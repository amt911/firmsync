/* What the app knows, as plain data, and the pure rules that turn it into what the screens show
 * (fs_ui_model). No libctru, no network types: src/main.c fills an fs_ui_view from fs_app, the
 * battery and the Wi-Fi, and host tests pin every rule. Strings are UTF-8; NULL means "". */
#ifndef FIRMSYNC_CORE_UI_VIEW_H
#define FIRMSYNC_CORE_UI_VIEW_H

#include <stdbool.h>

#include "core/i18n.h"
#include "ui/model.h"

typedef enum {
    FS_UV_UNKNOWN = 0, /* not checked yet */
    FS_UV_UP_TO_DATE,
    FS_UV_UPDATE,
    FS_UV_DOWNLOADED,
    FS_UV_ERROR,
} fs_uv_status;

typedef struct {
    bool enabled;              /* config.ini says to handle it */
    const char *title;         /* "Luma3DS" */
    bool have_sd;              /* a version was read from the SD file */
    const char *sd_version;    /* "v13.5" */
    bool checked;              /* GitHub answered */
    const char *latest_tag;    /* "v13.5" */
    fs_uv_status status;
    bool latest_version_known; /* the latest tag parsed as a version (UPDATE pill text) */
    const char *error;         /* for FS_UV_ERROR */
    int folder_files;          /* GodMode9 gm9/ folder: files on the SD, -1 unknown */
} fs_uv_comp;

typedef struct {
    fs_lang lang;
    const char *version;         /* app version without the "v": "0.2.0" */
    int battery_percent;         /* -1 unknown */
    bool charging;
    int wifi_bars;               /* 0-3, -1 unknown */
    fs_uv_comp comps[2];         /* [0] Luma3DS, [1] GodMode9 */
    const char *luma_running;    /* version of the running Luma3DS, NULL = not detected */
    int rate_remaining;          /* GitHub requests left, -1 unknown */
    int minutes_since_check;     /* -1 = never checked */
    bool can_check;              /* config loaded and network up */
    bool busy;                   /* an operation is running: no action is offered */
    const char *message;         /* bottom line */
    bool message_is_error;
    int progress_permille;       /* -1 = no progress bar */
    const char *progress_label;
} fs_ui_view;

/* Fills every field of *m. */
void fs_ui_build_model(const fs_ui_view *v, fs_ui_model *m);

#endif
