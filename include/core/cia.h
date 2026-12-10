/* CIA files: structure, integrity and which titles FirmSync may hand to the system installer (AM).
 * Pure logic, host-tested with synthetic CIAs. Facts: docs/RESEARCH.md § Apps A5 and the real
 * homebrew CIAs measured there (one unencrypted content whose SHA-256 is the TMD's).
 * Design: docs/superpowers/specs/2026-12-09-apps-sources-cia-extras-design.md § 2. */
#ifndef FIRMSYNC_CORE_CIA_H
#define FIRMSYNC_CORE_CIA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/hash.h"
#include "core/i18n.h"

#define FS_CIA_MAX_CONTENTS 64
#define FS_CIA_CONTENT_CAP (64u * 1024u * 1024u) /* one content, and all of them together, at most (= FS_CIA_MAX_SIZE) */
#define FS_CIA_HEAD_MAX (64u * 1024u) /* header + certificates + ticket + TMD must fit in this */

typedef struct {
    uint32_t id;
    uint16_t index;
    uint16_t type;       /* bit 0 = encrypted */
    uint64_t size;
    uint8_t sha256[FS_SHA256_SIZE];
} fs_cia_content_t;

typedef struct {
    uint64_t title_id;      /* TMD's (equal to the ticket's, checked) */
    uint16_t title_version; /* u16: major 6 bits, minor 6 bits, micro 4 bits */
    uint64_t content_off;   /* where the content section starts = bytes of the head */
    uint64_t content_size;  /* the header's figure, equal to the sum of the content records */
    uint64_t total;         /* where the file must end (meta included) */
    unsigned pad;           /* 1 or 16: how the contents are laid out in the section */
    uint16_t ncontents;
    fs_cia_content_t contents[FS_CIA_MAX_CONTENTS];
} fs_cia_info;

typedef enum {
    FS_CIA_OK = 0,
    FS_CIA_TRUNCATED,         /* the bytes given do not reach the end of the TMD */
    FS_CIA_BAD_HEADER_SIZE,   /* header size field is not 0x2020 */
    FS_CIA_BAD_SECTION_SIZE,  /* a certificate/ticket/TMD size is zero or absurd */
    FS_CIA_OUTSIDE_FILE,      /* a section reaches past the end of the file */
    FS_CIA_LENGTH_MISMATCH,   /* file length differs from where the last section ends */
    FS_CIA_BAD_SIG_TYPE,      /* TMD or ticket signature type unknown */
    FS_CIA_TMD_TOO_SMALL,     /* TMD cannot hold its header and its content records */
    FS_CIA_TICKET_TOO_SMALL,
    FS_CIA_TITLE_MISMATCH,    /* TMD title ID differs from the ticket's */
    FS_CIA_NO_CONTENT,        /* no content record */
    FS_CIA_TOO_MANY_CONTENTS,
    FS_CIA_CONTENT_SIZE,      /* the header's content size does not match the records */
    FS_CIA_ENCRYPTED,         /* a content is encrypted: its hash cannot be checked */
    FS_CIA_BAD_HASH,          /* a content's SHA-256 differs from the TMD's */
    FS_CIA_CONTENT_SHORT,     /* fewer content bytes than the records say */
    FS_CIA_BAD_INDEX_MAP,     /* the header's content index bitmap differs from the TMD's record indexes */
} fs_cia_result;

/* The first `head_len` bytes of a CIA of `file_len` bytes: everything up to the end of the TMD is needed.
 * Checks every field named in fs_cia_result up to FS_CIA_ENCRYPTED. */
fs_cia_result fs_cia_parse_head(const uint8_t *head, size_t head_len, uint64_t file_len, fs_cia_info *out);

/* The whole file in memory: fs_cia_parse_head over it. */
fs_cia_result fs_cia_parse(const uint8_t *buf, size_t len, fs_cia_info *out);

/* Integrity of the content section, fed in order from `content_off` in pieces of any size (padding between
 * contents included). Each content's SHA-256 must be the TMD's. */
typedef struct {
    const fs_cia_info *info;
    unsigned cur;       /* content being hashed */
    uint64_t in_cur;    /* bytes of it seen */
    uint64_t pad_left;  /* padding bytes still to skip after it */
    uint64_t fed;
    fs_sha256_ctx sha;
    fs_cia_result bad;
    unsigned bad_index;
} fs_cia_verifier;

void fs_cia_verifier_init(fs_cia_verifier *v, const fs_cia_info *info);
void fs_cia_verifier_feed(fs_cia_verifier *v, const uint8_t *data, size_t n);
/* FS_CIA_OK, FS_CIA_BAD_HASH (index in *bad_index when not NULL) or FS_CIA_CONTENT_SHORT. */
fs_cia_result fs_cia_verifier_finish(fs_cia_verifier *v, unsigned *bad_index);

/* The whole file in memory, parsed and verified. */
fs_cia_result fs_cia_verify_buffer(const uint8_t *buf, size_t len, fs_cia_info *out);

const char *fs_cia_result_message(fs_cia_result r, fs_lang lang);

/* Which titles may be installed. Only normal applications: high word exactly 0x00040000, unique ID
 * (bits 8..31 of the low word) at least 0x300, and not FirmSync's own unique ID unless `allow_self`. */
typedef enum {
    FS_CIA_ALLOWED = 0,
    FS_CIA_NOT_APPLICATION, /* high word is not 0x00040000: system, applet, module, firmware, DLC, patch, demo, DSiWare... */
    FS_CIA_SYSTEM_RANGE,    /* unique ID below 0x300 */
    FS_CIA_SELF,            /* FirmSync's own title */
    FS_CIA_NOT_OWN,         /* a self-update CIA whose title is not FirmSync's own */
} fs_cia_refusal;

fs_cia_refusal fs_cia_title_allowed(uint64_t title_id, uint32_t self_unique_id, bool allow_self);

/* The rule the installer applies. `self_update` false: any normal application except FirmSync (fs_cia_title_allowed
 * with allow_self false). `self_update` true: ONLY FirmSync's own title (exactly 0x00040000 << 32 | unique << 8);
 * every other title is refused. allow_self is never true anywhere else. */
fs_cia_refusal fs_cia_title_check(uint64_t title_id, uint32_t self_unique_id, bool self_update);

/* Whether an install request is allowed at all: FirmSync's own update is never delete-first (a failure after the
 * removal would leave no FirmSync). */
bool fs_cia_install_mode_ok(bool self_update, bool delete_first);

/* The whole-file SHA-256 of the bytes streamed to AM against the one the source published: NULL `expected` = the
 * source gave none (nothing to compare), otherwise the two must be equal. */
bool fs_cia_whole_digest_ok(const uint8_t *expected, const uint8_t got[32]);

/* Why not, in words that name the class of title ("system application", "DSiWare"...). */
const char *fs_cia_refusal_message(fs_cia_refusal why, uint64_t title_id, fs_lang lang);

uint32_t fs_cia_unique_id(uint64_t title_id);
/* 0x0004000000000000 | unique_id << 8: the title ID of a Universal-DB `unique_ids` value (variation 0). */
uint64_t fs_cia_title_id_from_unique(uint32_t unique_id);
/* "1.0.0" from the u16 version. */
void fs_cia_version_text(uint16_t v, char *buf, size_t n);
/* 16 lower-case hex digits. */
void fs_cia_title_hex(uint64_t id, char out[17]);

/* AM's answer for "that version is not newer than the installed one": 0xC8E083FC (same) and 0xD8E08027
 * (older), 3dbrew. Then, and only then, FirmSync may ask to remove the installed copy first. */
bool fs_cia_am_needs_reinstall(uint32_t am_result);

/* A sentence for an AM result code worth explaining, NULL for the rest (the caller shows the code anyway). */
const char *fs_cia_am_message(uint32_t am_result, fs_lang lang);

#endif
