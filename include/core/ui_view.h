/* What the app knows, as plain data, and the pure rules that turn it into what the screens show
 * (fs_ui_model). No libctru, no network types: src/main.c fills an fs_ui_view from fs_app, the
 * battery and the Wi-Fi, and host tests pin every rule. Strings are UTF-8; NULL means "". */
#ifndef FIRMSYNC_CORE_UI_VIEW_H
#define FIRMSYNC_CORE_UI_VIEW_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/hash.h"
#include "core/i18n.h"
#include "core/luma_install.h"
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
    const char *ctrnand;       /* "CTRNAND: same as SD" (milestone 6); NULL or "" = no CTRNAND line */
    bool ctrnand_ok;           /* the CTRNAND file is the SD one (check mark), else a warning mark */
} fs_uv_comp;

typedef enum {
    FS_UV_APP_UNCHECKED = 0, /* GitHub not asked yet */
    FS_UV_APP_NOT_INSTALLED,
    FS_UV_APP_UP_TO_DATE,
    FS_UV_APP_UPDATE,
    FS_UV_APP_UNKNOWN_VERSION,
    FS_UV_APP_ERROR,
} fs_uv_app_status;

/* One app of apps.ini. */
typedef struct {
    bool enabled;
    const char *name;
    bool present;              /* a file exists at its path */
    fs_uv_app_status status;
    const char *installed_tag; /* "" = unknown */
    const char *latest_tag;    /* for a checked app */
    const char *error;         /* for FS_UV_APP_ERROR */
    const char *source;        /* "GitHub", "GitLab", "Codeberg", "Universal-DB"; NULL = not shown */
} fs_uv_app;

/* What the FirmSync row of the top screen says about FirmSync's own release. */
typedef enum {
    FS_UV_SELF_NONE = 0,   /* not checked, or up to date: nothing is shown */
    FS_UV_SELF_AVAILABLE,  /* a newer release can be installed (the chip is shown) */
    FS_UV_SELF_DEV,        /* a development build: the latest release is only shown */
    FS_UV_SELF_DEV_NONE,   /* a development build and nothing is published */
    FS_UV_SELF_REFUSED,    /* a newer release that must not be used (self_reason says why) */
    FS_UV_SELF_PUBLISHING, /* a newer release whose file is not attached yet: neutral, "try again in a few minutes" */
    FS_UV_SELF_OFF,        /* self-update is off for this run (self_reason says why) */
} fs_uv_self;

typedef struct {
    fs_lang lang;
    const char *version;         /* app version without the "v": "0.2.0" */
    int battery_percent;         /* -1 unknown */
    bool charging;
    int wifi_bars;               /* 0-3, -1 unknown */
    fs_uv_comp comps[2];         /* [0] Luma3DS, [1] GodMode9 */
    bool sync_offered;           /* some file can be copied SD -> CTRNAND (the Y action on the Firmware page) */
    const char *luma_running;    /* version of the running Luma3DS, NULL = not detected */
    int rate_remaining;          /* GitHub requests left, -1 unknown */
    int minutes_since_check;     /* -1 = never checked */
    bool can_check;              /* config loaded and network up */
    bool busy;                   /* an operation is running: no action is offered */
    const char *message;         /* bottom line */
    bool message_is_error;
    int progress_permille;       /* -1 = no progress bar */
    const char *progress_label;
    bool progress_spinner;       /* the check spinner is drawn next to the label */
    const char *progress_hint;   /* "B: cancel", NULL = none */
    int page;                    /* 0 = Firmware, 1 = Apps */
    int napps;
    fs_uv_app apps[FS_UI_MAX_APPS];
    int app_selected;            /* clamped by the builder */
    int app_scroll;
    const char *apps_error;      /* why apps.ini was not loaded, NULL = fine or absent */
    bool browser_on;             /* [apps] universal_db_browser */
    bool sound_on;               /* [general] sound */
    int nmissing;                /* apps "Install everything missing" would install */
    int nupdates;                /* apps "Update all" would update */
    fs_uv_self self;             /* FirmSync's own release */
    const char *self_tag;        /* "v0.2.0" for AVAILABLE, DEV, PUBLISHING and REFUSED */
    const char *self_reason;     /* why, for OFF and REFUSED (NULL or "" = no reason to show) */
} fs_ui_view;

/* Fills every field of *m. */
void fs_ui_build_model(const fs_ui_view *v, fs_ui_model *m);

/* The confirmation shown before an install or update: title (`tcap` bytes) and three lines. */
#define FS_UI_CONFIRM_LINE_MAX 96
/* What the file will be checked against: GitHub's SHA-256, only the size the site states, or neither. */
typedef enum { FS_UI_INTEGRITY_SHA256 = 0, FS_UI_INTEGRITY_SIZE, FS_UI_INTEGRITY_TLS } fs_ui_integrity;
void fs_ui_build_install_confirm(fs_lang lang, bool update, const char *name, const char *tag, const char *path,
                                 const char *site, fs_ui_integrity integrity, const uint8_t *sha256, char *title,
                                 size_t tcap, char lines[3][FS_UI_CONFIRM_LINE_MAX]);

/* The confirmation for an app that has a CIA (alone, or with its .3dsx): up to FS_UI_CONFIRM_MAX_LINES lines.
 * Returns how many are filled. `path` NULL = no .3dsx is written. The CIA lines show the title ID, the version
 * (6/6/4 bits), the size and which checks it passed. */
#define FS_UI_CONFIRM_MAX_LINES 7
typedef enum { FS_UI_EXTRAS_NONE = 0, FS_UI_EXTRAS_PLAN, FS_UI_EXTRAS_REFUSED } fs_ui_extras;
typedef struct {
    bool update;
    const char *name, *tag;
    const char *path;          /* the .3dsx's, NULL for none */
    const char *site;
    fs_ui_integrity integrity; /* of the .3dsx */
    const uint8_t *sha256;
    bool has_cia;
    uint64_t title_id;
    uint16_t title_version;
    uint64_t cia_size;
    fs_ui_integrity cia_integrity;
    const uint8_t *cia_sha256;
    fs_ui_extras extras;       /* the app's extra files: none, a plan, or refused */
    unsigned extras_files;     /* to be written (replacements and conflicts included) */
    unsigned extras_replaced;  /* of those, existing files the install replaces (each is kept once as .bak) */
    unsigned extras_conflicts; /* different files in the way: the extra goes to <file>.new */
    const char *extras_error;  /* why they were refused (already a full line), NULL = a generic one */
    const char *kept;          /* the app's `keep` paths joined with ", " (NULL or "" = none): one "Settings kept:" line, dropped when the 7 lines are full */
} fs_ui_app_confirm;
int fs_ui_build_app_confirm(fs_lang lang, const fs_ui_app_confirm *c, char *title, size_t tcap,
                            char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX]);

/* The confirmation for a zip app ("format = zip"): the CIA inside, the files it unpacks and where they go. Up to
 * FS_UI_CONFIRM_MAX_LINES lines; returns how many. Counts come from the plan; nothing here reads the SD. */
typedef struct {
    bool update;
    const char *name, *tag, *site;
    fs_ui_integrity integrity;
    const uint8_t *sha256;
    bool has_cia;
    uint64_t title_id;
    uint16_t title_version;
    uint64_t cia_size;
    unsigned nwrite, nreplace, nconflict, nidentical;
    const char *first_dest;         /* the first destination, "" = none */
    const char *conflict_names[2];  /* a few of the files that go to .new */
    unsigned nconflict_names;
    const char *kept;               /* the app's `keep` paths joined with ", " (NULL or "" = none): one "Settings kept:" line, before the note */
    const char *payload;            /* the validated FIRM that goes to luma/payloads/ (NULL or "" = none): its line, and the START hint as the note */
    const char *note;               /* one last line (e.g. a hint for a known app), NULL = none */
} fs_ui_zip_confirm;
int fs_ui_build_zip_confirm(fs_lang lang, const fs_ui_zip_confirm *c, char *title, size_t tcap,
                            char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX]);

/* The several-files picker's texts. */
void fs_ui_build_pick_title(fs_lang lang, const char *app, char *out, size_t n);
void fs_ui_build_pick_row(fs_lang lang, const char *name, uint64_t size, bool has_size, bool marked, char *out, size_t n);
void fs_ui_build_pick_marked(fs_lang lang, int marked, char *out, size_t n);
void fs_ui_build_pick_more(fs_lang lang, char *out, size_t n);

/* The second question when AM says that version, or a newer one, is installed: five lines. */
void fs_ui_build_reinstall_confirm(fs_lang lang, const char *name, uint64_t title_id, uint16_t title_version, char *title,
                                   size_t tcap, char lines[5][FS_UI_CONFIRM_LINE_MAX]);

/* "GitHub 3DSX+CIA": the source label with the formats the app installs, cut to n bytes (NULL source: just the formats). */
const char *fs_ui_source_format_label(const char *source, bool cia, bool dsx, char *buf, size_t n);

/* ---- Universal-DB browser -------------------------------------------------------------------- */

/* One Universal-DB entry, as plain data (src/main.c copies it from fs_udb_hit). */
typedef struct {
    const char *title, *author, *version;
    bool has_3dsx, has_cia;
    uint64_t size_3dsx, size_cia;
    bool ambiguous; /* more than one .3dsx or .cia in the release: asset names need a hand-written apps.ini line */
    bool listed;    /* already in apps.ini */
    const char *description; /* one line, "" = none */
    int icon_index;          /* -1 = none */
    uint32_t color;          /* 0xRRGGBB, valid when has_color */
    bool has_color;
} fs_ui_udb_entry;

/* The row's icon: the entry's index and colour (0x30406a without one) and the first character of its title ("?" when none). */
void fs_ui_build_udb_icon(const fs_ui_udb_entry *e, fs_ui_icon *out);

/* A row of the results list: title, "author · version", formats, "In your list" when listed. */
void fs_ui_build_udb_row(fs_lang lang, const fs_ui_udb_entry *e, fs_ui_app_row *row);

/* The entry screen (a confirmation: Yes = add to apps.ini and install). Returns the number of lines. */
int fs_ui_build_udb_entry_confirm(fs_lang lang, const fs_ui_udb_entry *e, char *title, size_t tcap,
                                  char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX]);

/* The confirmation before FirmSync replaces itself: versions, file, size, destination (NULL = the HOME Menu, a CIA),
 * the checksum, and a dry-run line. Returns the line count (at most FS_UI_CONFIRM_MAX_LINES). */
int fs_ui_build_self_confirm(fs_lang lang, const char *running, const char *tag, const char *asset, uint64_t size,
                             const uint8_t sha256[FS_SHA256_SIZE], const char *dest, bool dry_run, char *title, size_t tcap,
                             char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX]);

/* "Remove <name> from the list?": says the app itself stays installed. Returns the line count. */
int fs_ui_build_remove_confirm(fs_lang lang, const char *name, char *title, size_t tcap,
                               char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX]);

/* "Install N missing apps?" (`update`: "Update N apps?"): the first names, then "and N more". Returns the line count. */
#define FS_UI_ALL_CIA 1u    /* the app installs a CIA: its own confirmation (title ID, version, integrity) comes first */
#define FS_UI_ALL_EXTRAS 2u /* the app has extra files */
int fs_ui_build_install_all_confirm(fs_lang lang, const char *const *names, const unsigned char *flags, size_t n, char *title, size_t tcap,
                                    char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX], bool update);

/* An app's line in "Update N apps?": "name: old -> new" ("name: new" with no old tag, or the same one). Cut to `cap`. */
void fs_ui_update_name(const char *name, const char *from, const char *to, char *out, size_t cap);

/* Why "Install everything missing" or "Update all" stopped before the last app. */
typedef enum {
    FS_ALL_STOP_NONE = 0,
    FS_ALL_STOP_CANCELLED, /* HOME / closing */
    FS_ALL_STOP_NETWORK,
    FS_ALL_STOP_RATE,
    FS_ALL_STOP_SD,
    FS_ALL_STOP_MEMORY,
    FS_ALL_STOP_BATTERY,
} fs_all_stop;

/* "N of M installed (`update`: updated); failed: A, B; 2 skipped; stopped at X: reason." (a part only when it applies; `stopped_at` NULL is
 * not shown). The text is cut to `cap`, never overrun. */
void fs_ui_build_install_all_result(fs_lang lang, unsigned installed, unsigned total, const char *const *failed, unsigned nfailed,
                                    unsigned skipped, const char *stopped_at, fs_all_stop stop, char *out, size_t cap, bool update);

/* ---- Luma3DS on the SD (milestone 5) ---- */

typedef struct {
    const fs_luma_plan *plan; /* verdict OK */
    bool have_sd;             /* the SD boot.firm is Luma and has this version */
    fs_version_t sd;
    bool have_running;
    fs_version_t running;
    bool dry_run;
} fs_ui_luma_confirm;

/* The one confirmation of "Download Luma3DS": versions (SD, running, new), then per file its destination and old -> new
 * short SHA-256 (or "same, skipped"), a line when there is no boot.firm on the SD yet, and the dry-run line. Up to 6 lines;
 * returns how many. */
int fs_ui_build_luma_confirm(fs_lang lang, const fs_ui_luma_confirm *c, char *title, size_t tcap,
                             char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX]);

/* The question shown when the SD boot.firm is not Luma3DS (plan verdict FS_LUMA_NOT_LUMA): the sentence, then what would
 * be replaced: the destination, the old and new short SHA-256 and the version inside the new file. Returns the lines. */
int fs_ui_build_notluma_confirm(fs_lang lang, const fs_luma_plan *p, char *title, size_t tcap,
                                char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX]);

/* A question made of one title and a sentence, the sentence cut into lines at word boundaries (the second confirmations
 * and the refusal of a boot.firm that is not Luma). Returns how many lines. */
int fs_ui_build_sentence_confirm(const char *title_text, const char *sentence, char *title, size_t tcap,
                                 char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX]);

#endif
