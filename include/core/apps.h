/* Extra homebrew apps (Anemone3DS and similar): is the .3dsx on the SD up to date?
 * docs/superpowers/specs/2026-12-09-extra-apps-design.md § Knowing the installed version. */
#ifndef FIRMSYNC_CORE_APPS_H
#define FIRMSYNC_CORE_APPS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/cia.h"
#include "core/config.h"
#include "core/github.h"
#include "core/hash.h"
#include "core/i18n.h"
#include "core/state.h"

typedef enum {
    FS_APP_NOT_INSTALLED = 0, /* no file at the app's path: FirmSync only updates, nothing offered */
    FS_APP_UP_TO_DATE,
    FS_APP_UPDATE,            /* a newer release, or one that cannot be ordered against the installed tag */
    FS_APP_UNKNOWN_VERSION,   /* a file FirmSync did not write (or that changed since): update offered */
} fs_app_status;

/* `present` / `file_sha256`: the file at app->path. `st` may be NULL (no state.json). When
 * `installed_tag` is not NULL it gets the installed tag, "" when unknown; it points into `st` or
 * `latest`. */
fs_app_status fs_app_status_of(const fs_app_entry_t *app, bool present, const uint8_t file_sha256[FS_SHA256_SIZE],
                               const fs_state_t *st, const fs_release_t *latest, const char **installed_tag);

/* The app's file is the FirmSync binary that is running (argv[0], an sdmc:/ path): installing over it
 * would replace the program in use. Case-insensitive; false when `self` is NULL or empty. */
bool fs_app_is_running_binary(const char *app_path, const char *self);

/* AM's answer for one title on the SD (queried=false: AM could not be asked). */
typedef struct {
    bool queried;
    bool installed;
    uint16_t version;
} fs_am_title;

/* What the head of the release's .cia says (its first bytes up to the end of the TMD): read without downloading the
 * whole file, so an app installed by another tool (FBI, Universal-Updater) or not installed at all gets a real status. */
typedef struct {
    bool known;
    uint64_t title_id;
    uint16_t title_version;
} fs_cia_head;

/* Parses the first `len` bytes of a CIA of `file_len` bytes (fs_cia_parse_head: every check up to the TMD). False, and
 * out->known false, when they are too few or anything is wrong. */
bool fs_cia_head_from_bytes(const uint8_t *bytes, size_t len, uint64_t file_len, fs_cia_head *out);

/* The length of the whole .cia, which fs_cia_head_from_bytes checks the head against: the source's asset size when it gives
 * one, else the Content-Length the download reported, else the bytes read when the whole file came (`complete`); 0 = unknown
 * (the head is then not read). */
uint64_t fs_cia_head_file_len(bool has_size, uint32_t asset_size, uint64_t reported, bool complete, size_t got);

/* Is the head worth fetching? With no record, always: the head gives the title ID to ask AM about (and AM is asked again
 * with it). With a record, only when AM answered that the title is installed with another version than the record (the
 * title changed outside FirmSync); not when AM could not be asked or says it is not installed. */
bool fs_cia_head_wanted(const fs_cia_record_t *rec, const fs_am_title *am);

/* The title ID to ask AM about: the CIA record's, else the head's (when known), else the one Universal-DB's
 * `unique_ids` give; 0 for none. `head` may be NULL. */
uint64_t fs_cia_status_title(const fs_cia_record_t *rec, const fs_release_t *latest, const fs_cia_head *head);

/* Status of the app's CIA. `rec` is its record or NULL; `latest` the release's .cia; `head` what that .cia's head says
 * (NULL or not known: unknown); `am` the answer for fs_cia_status_title(). `installed_tag` as in fs_app_status_of. */
fs_app_status fs_cia_status_of(const fs_app_entry_t *app, const fs_cia_record_t *rec, const fs_release_t *latest,
                               const fs_cia_head *head, const fs_am_title *am, const char **installed_tag);

/* What FirmSync knows about the installed copy of a zip app (format = zip), read from state.json, AM and the SD. */
typedef struct {
    const fs_cia_record_t *cia; /* this section's CIA record (fs_state_find_cia_for), NULL for none */
    const fs_am_title *am;      /* AM's answer for fs_cia_status_title(cia, latest, head) (ignored when that is 0) */
    size_t nfiles;              /* how many files state.json records for this section */
    bool files_intact;          /* every one of them still has the hash FirmSync recorded */
    const char *files_tag;      /* the release those records came from ("" or NULL for none) */
    const char *files_updated;  /* Universal-DB: its `updated` ("" or NULL for none) */
    bool files_partial;         /* an install started and did not end (fs_state_zip_partial): never "up to date", whatever the CIA says */
    const fs_cia_head *head;    /* the head of the CIA inside this release's zip; NULL or not known: unknown */
} fs_zip_installed;

/* A zip is downloaded whole to read the head of the CIA in it, so only up to this size: a zip without a CIA leaves nothing to cache,
 * and every check would download it again until it is installed. Nimbus, the case this is for, is 1.4 MB. */
#define FS_ZIP_HEAD_MAX (2u * 1024u * 1024u)

/* Is this release's zip worth downloading in a check, to know which title its CIA is? As fs_cia_head_wanted, and only for a
 * zip of a stated size within FS_ZIP_HEAD_MAX; never for a payload app, nor for one whose `nfiles` files FirmSync installed
 * without a CIA (`rec` NULL), nor when several `sections` (fs_apps_cia_sections) share the repo: state.json keeps one head per
 * repo, so each would push the other's out and every check would download both. */
bool fs_zip_head_wanted(const fs_app_entry_t *app, const fs_cia_record_t *rec, const fs_am_title *am, size_t nfiles,
                        size_t sections, const fs_release_t *latest);

/* Status of a zip app: its CIA when it has a record, or its head is known and no files are recorded (AM's answer, as fs_cia_status_of: also a copy
 * another tool installed); else the recorded files, while every one still has its hash (a changed file: version unknown);
 * else not installed. */
fs_app_status fs_zip_status_of(const fs_app_entry_t *app, const fs_zip_installed *in, const fs_release_t *latest,
                               const char **installed_tag);

/* Which other section already installed the CIA with this title ID? Returns its index in cfg->apps, or -1 for none. A CIA
 * whose title ID another section installed would replace that app (two files of one release, like ftpd.cia and
 * ftpd-classic.cia, are one title), so the caller refuses before AM is called. A record without a recorded file (state.json from before this) belongs to the first section of its repo that installs a CIA, the one that existed then (new sections are appended). */
/* How many sections of apps.ini on `repo` (without case) install a CIA: format cia, both or zip. */
size_t fs_apps_cia_sections(const fs_config_t *cfg, const char *repo);

/* The title ID of the CIA that section `app` (format cia, both or zip) is, for asking AM whether it is installed without the network:
 * its CIA record's; else, for an app another tool installed (it has no record), `checked`, the ID this run's check asked AM about
 * (0 = no check yet); else the one in the .cia head cached in state.json, whatever its release (one app keeps its title ID), only
 * if the head's file matches the section's `cia_asset`. state.json has one head per repo, so with two sections on one repo only
 * `checked` knows both. A zip app: the same, with the head of the CIA inside its zip (cached under the zip's name). 0 = not known. */
uint64_t fs_apps_installed_title(const fs_config_t *cfg, const fs_state_t *st, size_t app, uint64_t checked);

int fs_apps_title_owner(const fs_config_t *cfg, const fs_state_t *st, size_t app, uint64_t title_id);

/* "Several matching files" (FS_GH_MANY_ASSETS): ask the user when there is a screen to ask on, otherwise skip the app
 * and say so. Never choose one. */
typedef enum { FS_PICK_NONE = 0, FS_PICK_ASK, FS_PICK_SKIP } fs_pick_action;
fs_pick_action fs_pick_decide(fs_github_result r, bool can_ask);
/* The app's error line while its file is not chosen yet. */
const char *fs_pick_needed_message(fs_lang lang);

/* One format of an app (.3dsx or .cia): `present` = the app's format wants it and the release has it. */
typedef struct {
    bool present;
    fs_app_status status;
} fs_part_status;

/* What the Apps page shows for an app with a .3dsx part and a .cia part. */
fs_app_status fs_app_combine_status(fs_part_status dsx, fs_part_status cia);

/* Does an install or update write this part? Never one the release lacks or that is up to date; a part that is not
 * installed only when nothing of the app is installed yet. */
bool fs_app_part_offered(fs_part_status part, fs_part_status other);

/* "Install everything missing" (`want` = Not installed) and "Update all" (Update): which apps of apps.ini the action takes.
 * `eligible[i]` = the app was checked and got an answer (not disabled, blocked or failed); `status[i]` its combined status.
 * The apps whose status is `want`, in file order (their indices into out, at most `outmax`); returns how many there are, even
 * past outmax. */
size_t fs_apps_with_status(const fs_app_status *status, const bool *eligible, size_t n, fs_app_status want, size_t *out, size_t outmax);

/* Can "Update all" take an app of these two parts? Not when a part it would write has an unknown version. */
bool fs_app_update_all_ok(fs_part_status dsx, fs_part_status cia);

const char *fs_app_status_message(fs_app_status s, fs_lang lang);

#endif
