#include "core/cia.h"

#include <stdio.h>
#include <string.h>

#define HEADER_SIZE 0x2020u
#define SECTION_MAX 0x4000u /* a certificate chain, ticket or TMD this big is not a CIA */
#define TMD_HEADER 0xC4u
#define TMD_INFO_RECORDS 0x900u
#define CHUNK_SIZE 0x30u
#define TICKET_TITLE_ID 0x9Cu

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint64_t le64(const uint8_t *p)
{
    return (uint64_t)le32(p) | (uint64_t)le32(p + 4) << 32;
}

static uint32_t be32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | (uint32_t)p[3];
}

static uint16_t be16(const uint8_t *p)
{
    return (uint16_t)(p[0] << 8 | p[1]);
}

static uint64_t be64(const uint8_t *p)
{
    return (uint64_t)be32(p) << 32 | be32(p + 4);
}

static uint64_t align_up(uint64_t x, uint64_t a)
{
    return (x + a - 1) / a * a;
}

/* Bytes from the start of a TMD or ticket to the end of its signature block, 0 for an unknown type. */
static size_t sig_block(uint32_t type)
{
    switch (type) {
    case 0x010000: /* RSA-4096 SHA-1 */
    case 0x010003: /* RSA-4096 SHA-256 */
        return 0x240;
    case 0x010001: /* RSA-2048 SHA-1 */
    case 0x010004: /* RSA-2048 SHA-256 */
        return 0x140;
    case 0x010002: /* ECDSA SHA-1 */
    case 0x010005: /* ECDSA SHA-256 */
        return 0x80;
    }
    return 0;
}

fs_cia_result fs_cia_parse_head(const uint8_t *head, size_t head_len, uint64_t file_len, fs_cia_info *out)
{
    memset(out, 0, sizeof(*out));
    if (head_len < 0x20) {
        return FS_CIA_TRUNCATED;
    }
    if (le32(head) != HEADER_SIZE) {
        return FS_CIA_BAD_HEADER_SIZE;
    }
    uint32_t cert = le32(head + 8), tik = le32(head + 12), tmd = le32(head + 16), meta = le32(head + 20);
    uint64_t content = le64(head + 24);
    if (cert == 0 || cert > SECTION_MAX || tik == 0 || tik > SECTION_MAX || tmd == 0 || tmd > SECTION_MAX || meta > SECTION_MAX) {
        return FS_CIA_BAD_SECTION_SIZE;
    }
    uint64_t cert_off = align_up(HEADER_SIZE, 64), tik_off = align_up(cert_off + cert, 64), tmd_off = align_up(tik_off + tik, 64),
             content_off = align_up(tmd_off + tmd, 64);
    if (content > FS_CIA_CONTENT_CAP) {
        return FS_CIA_CONTENT_SIZE;
    }
    uint64_t meta_off = align_up(content_off + content, 64), total = meta_off + meta;
    out->content_off = content_off;
    out->total = total;
    if (tmd_off + tmd > file_len || content_off > file_len || total > file_len) {
        return FS_CIA_OUTSIDE_FILE;
    }
    if (total != file_len) {
        return FS_CIA_LENGTH_MISMATCH;
    }
    if (head_len < tmd_off + tmd) {
        return FS_CIA_TRUNCATED;
    }
    /* ticket */
    size_t ks = sig_block(be32(head + tik_off));
    size_t ts = sig_block(be32(head + tmd_off));
    if (ks == 0 || ts == 0) {
        return FS_CIA_BAD_SIG_TYPE;
    }
    if (tik < ks + TICKET_TITLE_ID + 8) {
        return FS_CIA_TICKET_TOO_SMALL;
    }
    if (tmd < ts + TMD_HEADER + TMD_INFO_RECORDS) {
        return FS_CIA_TMD_TOO_SMALL;
    }
    const uint8_t *th = head + tmd_off + ts;
    uint64_t tmd_id = be64(th + 0x4C), tik_id = be64(head + tik_off + ks + TICKET_TITLE_ID);
    if (tmd_id != tik_id) {
        return FS_CIA_TITLE_MISMATCH;
    }
    unsigned count = be16(th + 0x9E);
    if (count == 0) {
        return FS_CIA_NO_CONTENT;
    }
    if (count > FS_CIA_MAX_CONTENTS) {
        return FS_CIA_TOO_MANY_CONTENTS;
    }
    if (tmd < ts + TMD_HEADER + TMD_INFO_RECORDS + (size_t)count * CHUNK_SIZE) {
        return FS_CIA_TMD_TOO_SMALL;
    }
    out->title_id = tmd_id;
    out->title_version = be16(th + 0x9C);
    out->ncontents = (uint16_t)count;
    const uint8_t *rec = th + TMD_HEADER + TMD_INFO_RECORDS;
    uint64_t sum = 0, sum16 = 0;
    bool encrypted = false;
    for (unsigned i = 0; i < count; i++, rec += CHUNK_SIZE) {
        fs_cia_content_t *c = &out->contents[i];
        c->id = be32(rec);
        c->index = be16(rec + 4);
        c->type = be16(rec + 6);
        c->size = be64(rec + 8);
        memcpy(c->sha256, rec + 16, FS_SHA256_SIZE);
        if (c->size > FS_CIA_CONTENT_CAP) {
            return FS_CIA_CONTENT_SIZE;
        }
        sum += c->size;
        sum16 += align_up(c->size, 16);
        encrypted = encrypted || (c->type & 1u) != 0;
    }
    out->content_size = content; /* <= the cap already, and equal to the sum or its padded sum below */
    if (content == sum16) {
        out->pad = 16;
    } else if (content == sum) {
        out->pad = 1;
    } else {
        return FS_CIA_CONTENT_SIZE;
    }
    /* The header's content index bitmap (MSB first, 0x20..0x2020) sets exactly the records' indexes. */
    const uint8_t *map = head + 0x20;
    unsigned set = 0;
    for (unsigned i = 0; i < 0x2000; i++) {
        for (uint8_t b = map[i]; b != 0; b = (uint8_t)(b & (b - 1u))) {
            set++;
        }
    }
    for (unsigned i = 0; i < count; i++) {
        unsigned idx = out->contents[i].index;
        if ((map[idx >> 3] & (0x80u >> (idx & 7u))) == 0) {
            return FS_CIA_BAD_INDEX_MAP;
        }
    }
    if (set != count) {
        return FS_CIA_BAD_INDEX_MAP;
    }
    if (encrypted) {
        return FS_CIA_ENCRYPTED;
    }
    return FS_CIA_OK;
}

fs_cia_result fs_cia_parse(const uint8_t *buf, size_t len, fs_cia_info *out)
{
    return fs_cia_parse_head(buf, len, len, out);
}

void fs_cia_verifier_init(fs_cia_verifier *v, const fs_cia_info *info)
{
    memset(v, 0, sizeof(*v));
    v->info = info;
    v->bad = FS_CIA_OK;
    fs_sha256_init(&v->sha);
}

static void finish_content(fs_cia_verifier *v)
{
    uint8_t d[FS_SHA256_SIZE];
    fs_sha256_final(&v->sha, d);
    if (memcmp(d, v->info->contents[v->cur].sha256, FS_SHA256_SIZE) != 0 && v->bad == FS_CIA_OK) {
        v->bad = FS_CIA_BAD_HASH;
        v->bad_index = v->cur;
    }
    uint64_t size = v->info->contents[v->cur].size;
    v->pad_left = v->info->pad == 16 ? align_up(size, 16) - size : 0;
    v->cur++;
    v->in_cur = 0;
    fs_sha256_init(&v->sha);
}

void fs_cia_verifier_feed(fs_cia_verifier *v, const uint8_t *data, size_t n)
{
    while (n > 0 && v->cur < v->info->ncontents + 0u) {
        if (v->pad_left > 0) {
            size_t skip = n < v->pad_left ? n : (size_t)v->pad_left;
            v->pad_left -= skip, data += skip, n -= skip, v->fed += skip;
            continue;
        }
        uint64_t left = v->info->contents[v->cur].size - v->in_cur;
        if (left == 0) { /* an empty content */
            finish_content(v);
            continue;
        }
        size_t take = n < left ? n : (size_t)left;
        fs_sha256_update(&v->sha, data, take);
        v->in_cur += take, data += take, n -= take, v->fed += take;
        if (v->in_cur == v->info->contents[v->cur].size) {
            finish_content(v);
        }
    }
}

fs_cia_result fs_cia_verifier_finish(fs_cia_verifier *v, unsigned *bad_index)
{
    /* trailing empty contents finish by themselves */
    while (v->cur < v->info->ncontents && v->pad_left == 0 && v->in_cur == 0 && v->info->contents[v->cur].size == 0) {
        finish_content(v);
    }
    if (v->bad != FS_CIA_OK) {
        if (bad_index != NULL) {
            *bad_index = v->bad_index;
        }
        return v->bad;
    }
    if (v->cur < v->info->ncontents) {
        return FS_CIA_CONTENT_SHORT;
    }
    return FS_CIA_OK;
}

fs_cia_result fs_cia_verify_buffer(const uint8_t *buf, size_t len, fs_cia_info *out)
{
    fs_cia_result r = fs_cia_parse(buf, len, out);
    if (r != FS_CIA_OK) {
        return r;
    }
    fs_cia_verifier v;
    fs_cia_verifier_init(&v, out);
    fs_cia_verifier_feed(&v, buf + out->content_off, (size_t)out->content_size);
    return fs_cia_verifier_finish(&v, NULL);
}

const char *fs_cia_result_message(fs_cia_result r, fs_lang lang)
{
    switch (r) {
    case FS_CIA_OK:
        return FS_TR(lang, "The CIA is valid.", "El CIA es válido.");
    case FS_CIA_TRUNCATED:
        return FS_TR(lang, "The CIA is cut short: its headers are incomplete.", "El CIA está cortado: sus cabeceras están incompletas.");
    case FS_CIA_BAD_HEADER_SIZE:
        return FS_TR(lang, "Not a CIA: the header size is wrong.", "No es un CIA: el tamaño de la cabecera no es correcto.");
    case FS_CIA_BAD_SECTION_SIZE:
        return FS_TR(lang, "The CIA has a section of an impossible size.", "El CIA tiene una sección con un tamaño imposible.");
    case FS_CIA_OUTSIDE_FILE:
        return FS_TR(lang, "A section of the CIA reaches past the end of the file.", "Una sección del CIA llega más allá del final del archivo.");
    case FS_CIA_LENGTH_MISMATCH:
        return FS_TR(lang, "The CIA's length does not match its sections.", "El tamaño del CIA no coincide con sus secciones.");
    case FS_CIA_BAD_SIG_TYPE:
        return FS_TR(lang, "The CIA has an unknown signature type.", "El CIA tiene un tipo de firma desconocido.");
    case FS_CIA_TMD_TOO_SMALL:
        return FS_TR(lang, "The CIA's title metadata is too small for what it lists.", "Los metadatos del título del CIA son demasiado pequeños para lo que listan.");
    case FS_CIA_TICKET_TOO_SMALL:
        return FS_TR(lang, "The CIA's ticket is too small.", "El ticket del CIA es demasiado pequeño.");
    case FS_CIA_TITLE_MISMATCH:
        return FS_TR(lang, "The CIA's ticket and title metadata name different titles.", "El ticket y los metadatos del CIA nombran títulos distintos.");
    case FS_CIA_NO_CONTENT:
        return FS_TR(lang, "The CIA has no content.", "El CIA no tiene contenido.");
    case FS_CIA_TOO_MANY_CONTENTS:
        return FS_TR(lang, "The CIA lists too many contents.", "El CIA lista demasiados contenidos.");
    case FS_CIA_CONTENT_SIZE:
        return FS_TR(lang, "The CIA's content size does not match its content records.", "El tamaño del contenido del CIA no coincide con sus registros.");
    case FS_CIA_ENCRYPTED:
        return FS_TR(lang, "The CIA's content is encrypted, so its checksum cannot be verified.", "El contenido del CIA está cifrado: no se puede comprobar su suma.");
    case FS_CIA_BAD_HASH:
        return FS_TR(lang, "The CIA's content does not match its checksum: corrupt file.", "El contenido del CIA no coincide con su suma: archivo corrupto.");
    case FS_CIA_BAD_INDEX_MAP:
        return FS_TR(lang, "The CIA's content index list does not match its content records.", "La lista de índices de contenido del CIA no coincide con sus registros.");
    case FS_CIA_CONTENT_SHORT:
        return FS_TR(lang, "The CIA is shorter than its content records say.", "El CIA es más corto de lo que dicen sus registros.");
    }
    return FS_TR(lang, "Unknown CIA error.", "Error de CIA desconocido.");
}

uint32_t fs_cia_unique_id(uint64_t title_id)
{
    return (uint32_t)((title_id >> 8) & 0xFFFFFFu);
}

uint64_t fs_cia_title_id_from_unique(uint32_t unique_id)
{
    return 0x0004000000000000ull | ((uint64_t)(unique_id & 0xFFFFFFu) << 8);
}

fs_cia_refusal fs_cia_title_allowed(uint64_t title_id, uint32_t self_unique_id, bool allow_self)
{
    if ((title_id >> 32) != 0x00040000u) {
        return FS_CIA_NOT_APPLICATION;
    }
    uint32_t unique = fs_cia_unique_id(title_id);
    if (unique < 0x300) {
        return FS_CIA_SYSTEM_RANGE;
    }
    if (unique == self_unique_id && !allow_self) {
        return FS_CIA_SELF;
    }
    return FS_CIA_ALLOWED;
}

bool fs_cia_install_mode_ok(bool self_update, bool delete_first)
{
    return !(self_update && delete_first);
}

fs_cia_refusal fs_cia_title_check(uint64_t title_id, uint32_t self_unique_id, bool self_update)
{
    if (!self_update) {
        return fs_cia_title_allowed(title_id, self_unique_id, false);
    }
    fs_cia_refusal why = fs_cia_title_allowed(title_id, self_unique_id, true);
    if (why != FS_CIA_ALLOWED) {
        return why;
    }
    return title_id == fs_cia_title_id_from_unique(self_unique_id) ? FS_CIA_ALLOWED : FS_CIA_NOT_OWN;
}

const char *fs_cia_refusal_message(fs_cia_refusal why, uint64_t title_id, fs_lang lang)
{
    switch (why) {
    case FS_CIA_ALLOWED:
        return FS_TR(lang, "The title may be installed.", "El título se puede instalar.");
    case FS_CIA_SYSTEM_RANGE:
        return FS_TR(lang, "Refused: that title ID is in the system range.", "Rechazado: ese ID de título está en el rango del sistema.");
    case FS_CIA_SELF:
        return FS_TR(lang, "Refused: that is FirmSync itself.", "Rechazado: es el propio FirmSync.");
    case FS_CIA_NOT_OWN:
        return FS_TR(lang, "Refused: this CIA is not FirmSync (a self-update installs only FirmSync's own title).", "Rechazado: este CIA no es FirmSync (la autoactualización solo instala el título propio).");
    case FS_CIA_NOT_APPLICATION:
        break;
    }
    switch ((uint32_t)(title_id >> 32)) {
    case 0x00040010:
        return FS_TR(lang, "Refused: a system application, not a normal application.", "Rechazado: es una aplicación del sistema, no una normal.");
    case 0x00040030:
        return FS_TR(lang, "Refused: a system applet, not a normal application.", "Rechazado: es un applet del sistema, no una aplicación normal.");
    case 0x00040130:
        return FS_TR(lang, "Refused: a system module, not a normal application.", "Rechazado: es un módulo del sistema, no una aplicación normal.");
    case 0x00040138:
        return FS_TR(lang, "Refused: system firmware, never installed from here.", "Rechazado: es firmware del sistema, nunca se instala desde aquí.");
    case 0x0004001B:
    case 0x0004009B:
    case 0x000400DB:
        return FS_TR(lang, "Refused: a system data archive, not a normal application.", "Rechazado: es un archivo de datos del sistema, no una aplicación normal.");
    case 0x0004008C:
        return FS_TR(lang, "Refused: DLC, not a normal application.", "Rechazado: es DLC, no una aplicación normal.");
    case 0x0004000E:
        return FS_TR(lang, "Refused: a patch, not a normal application.", "Rechazado: es un parche, no una aplicación normal.");
    case 0x00040002:
        return FS_TR(lang, "Refused: a demo, not a normal application.", "Rechazado: es una demo, no una aplicación normal.");
    case 0x00048004:
    case 0x00048005:
    case 0x0004800F:
    case 0x00048001:
    case 0x00048000:
        return FS_TR(lang, "Refused: DSiWare or a DSi title, not a normal 3DS application.", "Rechazado: es DSiWare o un título DSi, no una aplicación normal de 3DS.");
    }
    return FS_TR(lang, "Refused: not a 3DS application title (title ID class not allowed).", "Rechazado: no es un título de aplicación de 3DS (clase de ID no permitida).");
}

void fs_cia_version_text(uint16_t v, char *buf, size_t n)
{
    snprintf(buf, n, "%u.%u.%u", (unsigned)(v >> 10), (unsigned)((v >> 4) & 0x3F), (unsigned)(v & 0xF));
}

void fs_cia_title_hex(uint64_t id, char out[17])
{
    static const char digits[] = "0123456789abcdef";
    for (int i = 0; i < 16; i++) {
        out[i] = digits[(id >> (60 - 4 * i)) & 0xF];
    }
    out[16] = '\0';
}

bool fs_cia_am_needs_reinstall(uint32_t am_result)
{
    return am_result == 0xC8E083FCu || am_result == 0xD8E08027u;
}

const char *fs_cia_am_message(uint32_t r, fs_lang lang)
{
    switch (r) {
    case 0xC8E083FCu:
        return FS_TR(lang, "That exact version is already installed.", "Esa misma versión ya está instalada.");
    case 0xD8E08027u:
        return FS_TR(lang, "A newer version is already installed.", "Ya hay instalada una versión más nueva.");
    case 0xD8E0806Au:
        return FS_TR(lang, "The system refused the CIA's signature (is Luma's signature patch on?).", "El sistema rechazó la firma del CIA (¿está activo el parche de firmas de Luma?).");
    }
    return NULL;
}

bool fs_cia_whole_digest_ok(const uint8_t *expected, const uint8_t got[32])
{
    return expected == NULL || memcmp(expected, got, 32) == 0;
}
