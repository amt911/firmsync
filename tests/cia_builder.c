#include "cia_builder.h"

#include <string.h>

#include "core/hash.h"

static void put_be(uint8_t *p, uint64_t v, int n)
{
    for (int i = n - 1; i >= 0; i--) {
        p[i] = (uint8_t)v, v >>= 8;
    }
}

static void put_le(uint8_t *p, uint64_t v, int n)
{
    for (int i = 0; i < n; i++) {
        p[i] = (uint8_t)v, v >>= 8;
    }
}

static size_t align64(size_t x)
{
    return (x + 63) & ~(size_t)63;
}

static size_t sig_len(uint32_t t)
{
    switch (t) {
    case 0x10000: case 0x10003: return 0x240;
    case 0x10001: case 0x10004: return 0x140;
    case 0x10002: case 0x10005: return 0x80;
    }
    return 0x140;
}

size_t cia_build(const cia_spec *s, uint8_t *buf, size_t cap)
{
    int n = s->ncontents > 0 ? s->ncontents : 1;
    uint32_t sizes[4];
    for (int i = 0; i < n; i++) {
        sizes[i] = s->content_size[i] != 0 ? s->content_size[i] : 0x30;
    }
    uint32_t tsig = s->tmd_sig != 0 ? s->tmd_sig : 0x10004, ksig = s->ticket_sig != 0 ? s->ticket_sig : 0x10004;
    size_t tmd_size = sig_len(tsig) + 0xC4 + 0x900 + 0x30 * (size_t)n + (size_t)s->tmd_extra;
    size_t tik_size = s->ticket_size != 0 ? (size_t)s->ticket_size : sig_len(ksig) + 0x178 - 0x0;
    size_t cert = s->cert_size != 0 ? (size_t)s->cert_size : 0xA00;
    uint32_t hs = s->header_size != 0 ? s->header_size : 0x2020;
    size_t content = 0;
    for (int i = 0; i < n; i++) {
        content += s->pad16 ? (sizes[i] + 15u) & ~15u : sizes[i];
    }
    size_t co = align64(0x2020), to = align64(co + cert), tmo = align64(to + tik_size), cto = align64(tmo + tmd_size),
           mo = align64(cto + content), total = mo + (size_t)s->meta_size;
    if (total + 64 > cap) {
        return 0;
    }
    memset(buf, 0, total + 64);
    put_le(buf, hs, 4);
    put_le(buf + 8, cert, 4);
    put_le(buf + 12, tik_size, 4);
    put_le(buf + 16, tmd_size, 4);
    put_le(buf + 20, (uint64_t)s->meta_size, 4);
    put_le(buf + 24, (uint64_t)((int64_t)content + s->content_size_delta), 8);

    /* ticket */
    put_be(buf + to, ksig, 4);
    if (tik_size >= sig_len(ksig) + 0xA4) {
        put_be(buf + to + sig_len(ksig) + 0x9C, s->ticket_title_id, 8);
    }
    /* TMD */
    uint8_t *tmd = buf + tmo;
    put_be(tmd, tsig, 4);
    uint8_t *h = tmd + sig_len(tsig);
    put_be(h + 0x4C, s->tmd_title_id, 8);
    put_be(h + 0x9C, s->version, 2);
    put_be(h + 0x9E, (uint64_t)n, 2);
    /* contents: filled with a pattern, hashed into the chunk records */
    size_t off = cto;
    uint8_t *rec = h + 0xC4 + 0x900;
    for (int i = 0; i < n; i++) {
        for (uint32_t k = 0; k < sizes[i]; k++) {
            buf[off + k] = (uint8_t)(k * 7 + i * 13 + 1);
        }
        put_be(rec, 0x1000u + (uint32_t)i, 4);
        put_be(rec + 4, (uint64_t)i, 2);
        buf[0x20 + i / 8] |= (uint8_t)(0x80 >> (i % 8)); /* the header's content index bitmap */
        put_be(rec + 6, s->content_type[i], 2);
        put_be(rec + 8, sizes[i], 8);
        fs_sha256(buf + off, sizes[i], rec + 16);
        if (s->bad_hash == i + 1) {
            rec[16] ^= 0xFF;
        }
        off += s->pad16 ? (sizes[i] + 15u) & ~15u : sizes[i];
        rec += 0x30;
    }
    return (size_t)((int64_t)total + s->length_delta);
}
