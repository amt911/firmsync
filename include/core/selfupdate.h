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
#include "core/i18n.h"

#define FS_SELF_ASSET_3DSX "FirmSync.3dsx"
#define FS_SELF_ASSET_CIA "FirmSync.cia"

typedef enum {
    FS_SELF_UP_TO_DATE = 0, /* the latest release is not newer than the running build */
    FS_SELF_DEV,            /* a development build: it shows the latest release and never updates */
    FS_SELF_NO_RELEASE,     /* nothing published (or only drafts) */
    FS_SELF_AVAILABLE,      /* a newer release with the right asset and its digest */
    FS_SELF_REFUSED,        /* a newer release that must not be used: `why` says why */
} fs_self_state;

typedef enum {
    FS_SELF_WHY_NONE = 0,
    FS_SELF_WHY_BAD_JSON,
    FS_SELF_WHY_PRERELEASE,
    FS_SELF_WHY_TAG,       /* the tag is not a version */
    FS_SELF_WHY_NO_ASSET,  /* no FirmSync.3dsx / FirmSync.cia */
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

#endif
