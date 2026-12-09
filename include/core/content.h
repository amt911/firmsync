/* Checks on the kept files of a release before they are written (besides FIRMs, see firm.h). */
#ifndef FIRMSYNC_CORE_CONTENT_H
#define FIRMSYNC_CORE_CONTENT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* A 3DSX homebrew executable (3dbrew "3DSX Format"): "3DSX" magic, header 0x20 or 0x2C bytes,
 * relocation header 8, format version 0, and its segments fit in the file. */
bool fs_check_3dsx(const uint8_t *data, size_t len);

/* A PEM bundle of CA certificates: 1 B..1 MiB, no NUL or control bytes other than tab/CR/LF (UTF-8
 * in comments is fine), as many END as BEGIN CERTIFICATE lines and at least one. Returns the
 * number of certificates, 0 if not valid. */
size_t fs_check_pem_bundle(const uint8_t *data, size_t len);

/* GodMode9 ships GodMode9.firm.sha = the 32 raw bytes of the .firm's SHA-256. */
bool fs_check_gm9_sha(const uint8_t *firm, size_t firm_len, const uint8_t *sha_file, size_t sha_len);

#endif
