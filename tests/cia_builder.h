/* Synthetic CIAs for the host tests: never a real one in git. */
#ifndef FIRMSYNC_TESTS_CIA_BUILDER_H
#define FIRMSYNC_TESTS_CIA_BUILDER_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint64_t tmd_title_id, ticket_title_id;
    uint16_t version;
    uint32_t tmd_sig, ticket_sig; /* signature types, 0 = 0x10004 (RSA-2048 SHA-256) */
    int ncontents;                 /* 0 = one */
    uint32_t content_size[4];      /* bytes of each content, 0 = 0x30 for the first */
    uint16_t content_type[4];      /* 1 = encrypted */
    int bad_hash;                  /* 1 + index of the content whose TMD hash is wrong */
    int content_size_delta;        /* added to the header's content size */
    int meta_size;                 /* 0 = none, else bytes of meta */
    int cert_size, ticket_size, tmd_extra;  /* 0 = defaults (0xA00, ticket for the signature, TMD for the records) */
    uint32_t header_size;          /* 0 = 0x2020 */
    int pad16;                     /* contents padded to 16 bytes each, header content size = the padded sum */
    int length_delta;              /* added to the file length (negative cuts bytes) */
} cia_spec;

/* Fills buf (cap bytes) and returns the length. */
size_t cia_build(const cia_spec *s, uint8_t *buf, size_t cap);

#endif
