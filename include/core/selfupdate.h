/* FirmSync updating itself (docs/superpowers/specs/2026-12-09-udb-browser-self-update-design.md § 2).
 * Pure decisions only: whether the latest release of FirmSync's own repository may be offered, and the rules
 * for the file it would replace. Nothing here touches the network or the SD card. */
#ifndef FIRMSYNC_CORE_SELFUPDATE_H
#define FIRMSYNC_CORE_SELFUPDATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/cia.h"
#include "core/config.h"
#include "core/github.h"
#include "core/hash.h"
#include "core/i18n.h"

#define FS_SELF_ASSET_3DSX "FirmSync.3dsx"
#define FS_SELF_ASSET_CIA "FirmSync.cia"

typedef enum {
    FS_SELF_UP_TO_DATE = 0, /* the latest release is not newer than the running build */
    FS_SELF_DEV,            /* a development build: it shows the latest release and never updates */
    FS_SELF_NO_RELEASE,     /* nothing published (or only drafts) */
    FS_SELF_AVAILABLE,      /* a newer release with the right asset and its digest */
    FS_SELF_PUBLISHING,     /* a newer release whose file is not attached yet (CI adds it minutes later): wait, not an error */
    FS_SELF_REFUSED,        /* a newer release that must not be used: `why` says why */
} fs_self_state;

typedef enum {
    FS_SELF_WHY_NONE = 0,
    FS_SELF_WHY_BAD_JSON,
    FS_SELF_WHY_PRERELEASE,
    FS_SELF_WHY_TAG,       /* the tag is not a version */
    FS_SELF_WHY_NO_ASSET,  /* no FirmSync.3dsx / FirmSync.cia: for a newer release the state is FS_SELF_PUBLISHING */
    FS_SELF_WHY_MANY_ASSETS,
    FS_SELF_WHY_BAD_ASSET, /* bad name, address, size over the cap, or a malformed digest */
    FS_SELF_WHY_NO_DIGEST, /* GitHub gives no SHA-256 for it: no digest, no update */
    FS_SELF_WHY_BAD_URL,   /* the download address is not this repository's release download */
} fs_self_why;

typedef struct {
    fs_self_state state;
    fs_self_why why;
    bool have_release; /* `release` has at least the tag (dev builds show it) */
    fs_release_t release;
} fs_self_check;

/* A plain release version ("0.2.0", "1.0"): digits and dots only, and not 0.0(.0). Anything with a suffix
 * ("0.0.0-dev", "1.2.3-rc1") or no version at all is a development build. */
bool fs_self_is_release_version(const char *version);

/* "FirmSync.cia" or "FirmSync.3dsx": the only asset a self-update may use. */
const char *fs_self_asset_name(bool as_cia);

/* The latest release (GET /repos/{repo}/releases/latest, `json`; NULL = the site said there is none) against the
 * running version. `repo` is FirmSync's repository ("owner/name"): the asset must be downloaded from its releases. */
void fs_self_decide(const char *running, bool as_cia, const char *repo, const char *json, fs_self_check *out);

const char *fs_self_why_message(fs_self_why why, fs_lang lang);

/* The title ID of FirmSync's own CIA for a unique ID: 0x00040000 << 32 | unique << 8. */
uint64_t fs_self_title_id(uint32_t unique_id);

/* May this CIA be installed over FirmSync itself? Only FS_CIA_ALLOWED when its title ID is exactly FirmSync's own
 * (and a normal application). */
fs_cia_refusal fs_self_cia_check(uint64_t title_id, uint32_t self_unique_id);

/* The one shape of address a self-update downloads from: https://github.com/<repo>/releases/download/<tag>/<asset>,
 * exactly one tag segment, the exact asset name at the very end, and none of "..", "%", "?", "#", "\\", blanks or an
 * extra "/". The host and repository are matched without regard to case. */
bool fs_self_url_ok(const char *url, const char *repo, const char *asset);

/* Does the downloaded file match what GitHub lists for it? Size first, then the SHA-256. A release without a size or a
 * digest never verifies. The one check src/self.c applies to a .3dsx buffer and to a streamed CIA. */
typedef enum {
    FS_SELF_VERIFY_OK = 0,
    FS_SELF_VERIFY_SIZE,
    FS_SELF_VERIFY_DIGEST,
} fs_self_verify_result;

fs_self_verify_result fs_self_verify_digest(uint64_t len, const uint8_t sha256[FS_SHA256_SIZE], const fs_release_t *rel);
fs_self_verify_result fs_self_verify_buffer(const uint8_t *data, size_t len, const fs_release_t *rel);
const char *fs_self_verify_message(fs_self_verify_result r, fs_lang lang);

/* What the self part adds to the final status of a check, when nothing else speaks. `attempted`: a request was made;
 * `checked`: it was answered (`error` says why not). ERROR counts as a failed check, so "up to date" never follows
 * it; NEUTRAL is information (a release still being published, an update that cannot run here); NONE says nothing. */
typedef enum {
    FS_SELF_LINE_NONE = 0,
    FS_SELF_LINE_ERROR,
    FS_SELF_LINE_NEUTRAL,
} fs_self_line_kind;

fs_self_line_kind fs_self_status_line(bool attempted, bool checked, const char *error, bool enabled, const char *off, const fs_self_check *check,
                                      fs_lang lang, char *out, size_t cap);

/* The most bytes a download of this release may deliver: its listed size, and never above the generic cap. */
size_t fs_self_download_cap(const fs_release_t *rel);

/* argv[0] normalised once, for every decision about it: it must start with "sdmc:/" (any case), which is written
 * back in lower case; the rest is kept as it is. Returns false (and an empty `out`) for anything else or when it
 * does not fit. */
bool fs_self_normalize_argv0(const char *argv0, char *out, size_t cap);

/* How FirmSync is running. CIA needs positive proof: the program ID the system reports is exactly FirmSync's own title
 * ID (`have_title` false = it could not be read = no proof). Otherwise a normalised argv[0] ending in .3dsx means a
 * .3dsx run. Otherwise there is no mode and self-update is off. Never a CIA by default. */
typedef enum {
    FS_SELF_MODE_NONE = 0,
    FS_SELF_MODE_3DSX,
    FS_SELF_MODE_CIA,
} fs_self_mode;

fs_self_mode fs_self_pick_mode(bool have_title, uint64_t title_id, uint32_t self_unique_id, const char *norm_argv0);
const char *fs_self_no_mode_message(fs_lang lang);

/* Everything start-up decides, in one pure step: the repository, the mode, the destination and, when off, why. */
typedef struct {
    bool enabled;
    fs_self_mode mode;
    char dest[FS_PATH_MAX]; /* the normalised .3dsx path (empty for a CIA or when none) */
    char off[260];          /* why self-update is off (empty when enabled) */
} fs_self_plan;

/* `cfg` NULL = config.ini did not load. `argv0` is the raw argv[0] ("" if none). */
void fs_self_plan_make(fs_self_plan *plan, const char *repo, bool have_title, uint64_t title_id, uint32_t self_unique_id, const char *argv0, const fs_config_t *cfg, fs_lang lang);

#endif
