#include "core/firm.h"

#include <string.h>

#include "core/hash.h"

#define HEADER_SIZE 0x200u
#define SECTION_HEADERS 0x40u
#define SECTION_HEADER_SIZE 0x30u
#define ARM11_ENTRY 0x08u
#define ARM9_ENTRY 0x0Cu
#define B9S_MARKER 0x3Du /* reserved bytes 0x2D-0x2F of the 0x10 reserved area (GodMode9 firm.c) */

/* Load ranges a bootable FIRM may use: the intersection of Luma3DS checkFirm and GodMode9
 * FIRM_VALID_ADDRESS_BOOT (docs/RESEARCH.md § 4). [start, end], both inclusive for the end. */
static const struct {
    uint32_t start, end;
} LOAD_RANGES[] = {
    {0x08000040u, 0x08100000u}, /* ARM9 internal RAM */
    {0x18000000u, 0x18600000u}, /* VRAM */
    {0x1FF00000u, 0x1FFFFC00u}, /* DSP / AXI WRAM */
    {0x20000000u, 0x27FFFA00u}, /* FCRAM */
};

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool address_allowed(uint32_t address, uint32_t size)
{
    uint64_t end = (uint64_t)address + size;
    for (size_t i = 0; i < sizeof(LOAD_RANGES) / sizeof(LOAD_RANGES[0]); i++) {
        if (address >= LOAD_RANGES[i].start && end <= LOAD_RANGES[i].end) {
            return true;
        }
    }
    return false;
}

static bool inside(uint32_t entry, uint32_t address, uint32_t size)
{
    return entry >= address && (uint64_t)entry < (uint64_t)address + size;
}

fs_firm_result fs_firm_validate(const uint8_t *data, size_t size, int *bad_section)
{
    int dummy;
    if (bad_section == NULL) {
        bad_section = &dummy;
    }
    *bad_section = -1;

    if (data == NULL || size < FS_FIRM_MIN_SIZE || size > FS_FIRM_MAX_SIZE) {
        return FS_FIRM_ERR_SIZE;
    }
    if (memcmp(data, "FIRM", 4) != 0) {
        return FS_FIRM_ERR_MAGIC;
    }
    if (data[B9S_MARKER] == 'B' && data[B9S_MARKER + 1] == '9' && data[B9S_MARKER + 2] == 'S') {
        return FS_FIRM_ERR_BOOT9STRAP;
    }

    uint32_t arm9_entry = get32(data + ARM9_ENTRY);
    uint32_t arm11_entry = get32(data + ARM11_ENTRY);
    bool any_section = false, arm9_found = false, arm11_found = false;

    for (int i = 0; i < 4; i++) {
        const uint8_t *h = data + SECTION_HEADERS + SECTION_HEADER_SIZE * (unsigned)i;
        uint32_t offset = get32(h);
        uint32_t address = get32(h + 4);
        uint32_t sec_size = get32(h + 8);
        const uint8_t *expected_hash = h + 0x10;

        if (sec_size == 0) {
            continue;
        }
        *bad_section = i;
        if (offset < HEADER_SIZE) {
            return FS_FIRM_ERR_SECTION_OFFSET;
        }
        if ((offset % 0x200u) != 0 || (sec_size % 0x200u) != 0 || (address % 4u) != 0) {
            return FS_FIRM_ERR_SECTION_ALIGN;
        }
        if ((uint64_t)offset + sec_size > size) {
            return FS_FIRM_ERR_SECTION_BOUNDS;
        }
        if (!address_allowed(address, sec_size)) {
            return FS_FIRM_ERR_SECTION_ADDRESS;
        }
        uint8_t digest[FS_SHA256_SIZE];
        fs_sha256(data + offset, sec_size, digest);
        if (memcmp(digest, expected_hash, FS_SHA256_SIZE) != 0) {
            return FS_FIRM_ERR_SECTION_HASH;
        }
        *bad_section = -1;

        any_section = true;
        arm9_found = arm9_found || inside(arm9_entry, address, sec_size);
        arm11_found = arm11_found || inside(arm11_entry, address, sec_size);
    }

    if (!any_section) {
        return FS_FIRM_ERR_NO_SECTIONS;
    }
    if (!arm9_found || (arm11_entry != 0 && !arm11_found)) { /* entry 0 is in no allowed range */
        return FS_FIRM_ERR_ENTRYPOINT;
    }
    return FS_FIRM_OK;
}

const char *fs_firm_result_message(fs_firm_result r, fs_lang lang)
{
    switch (r) {
    case FS_FIRM_OK:
        return FS_TR(lang, "Valid FIRM.",
                     "FIRM válido.");
    case FS_FIRM_ERR_SIZE:
        return FS_TR(lang, "Impossible FIRM size (under 512 bytes or over 4 MiB).",
                     "Tamaño de FIRM imposible (menos de 512 bytes o más de 4 MiB).");
    case FS_FIRM_ERR_MAGIC:
        return FS_TR(lang, "Not a FIRM: it does not start with 'FIRM'.",
                     "No es un FIRM: no empieza por 'FIRM'.");
    case FS_FIRM_ERR_NO_SECTIONS:
        return FS_TR(lang, "The FIRM has no sections.",
                     "El FIRM no tiene ninguna sección.");
    case FS_FIRM_ERR_SECTION_OFFSET:
        return FS_TR(lang, "A FIRM section starts inside the header.",
                     "Una sección del FIRM empieza dentro de la cabecera.");
    case FS_FIRM_ERR_SECTION_ALIGN:
        return FS_TR(lang, "A FIRM section is not aligned.",
                     "Una sección del FIRM no está alineada.");
    case FS_FIRM_ERR_SECTION_BOUNDS:
        return FS_TR(lang, "A FIRM section goes past the end of the file (incomplete download?).",
                     "Una sección del FIRM se sale del archivo (¿descarga incompleta?).");
    case FS_FIRM_ERR_SECTION_ADDRESS:
        return FS_TR(lang, "A FIRM section loads at a forbidden address.",
                     "Una sección del FIRM se carga en una dirección no permitida.");
    case FS_FIRM_ERR_SECTION_HASH:
        return FS_TR(lang, "A FIRM section's SHA-256 does not match: corrupt file.",
                     "El SHA-256 de una sección del FIRM no coincide: archivo corrupto.");
    case FS_FIRM_ERR_ENTRYPOINT:
        return FS_TR(lang, "The FIRM entry point is outside every section.",
                     "El punto de entrada del FIRM no está dentro de ninguna sección.");
    case FS_FIRM_ERR_BOOT9STRAP:
        return FS_TR(lang, "This is a boot9strap installer: FirmSync never writes it.",
                     "Es un instalador de boot9strap: FirmSync nunca lo escribe.");
    }
    return FS_TR(lang, "Unknown error while validating the FIRM.", "Error desconocido al validar el FIRM.");
}

bool fs_find_marker(const uint8_t *data, size_t size, const char *prefix)
{
    size_t plen = strlen(prefix);
    if (data == NULL || plen == 0 || size < plen) {
        return false;
    }
    for (size_t i = 0; i + plen <= size; i++) {
        if (memcmp(data + i, prefix, plen) == 0) {
            return true;
        }
    }
    return false;
}

bool fs_find_version_after(const uint8_t *data, size_t size, const char *prefix, fs_version_t *out)
{
    size_t plen = strlen(prefix);
    if (data == NULL || plen == 0 || size < plen) {
        return false;
    }
    for (size_t i = 0; i + plen <= size; i++) {
        if (memcmp(data + i, prefix, plen) != 0) {
            continue;
        }
        char tag[24] = {0};
        size_t n = 0;
        size_t j = i + plen;
        while (j < size && n < sizeof(tag) - 1 &&
               ((data[j] >= '0' && data[j] <= '9') || data[j] == '.')) {
            tag[n++] = (char)data[j++];
        }
        tag[n] = '\0';
        if (j >= size) {
            continue; /* no terminator inside the buffer */
        }
        uint8_t next = data[j];
        if (next != ' ' && next != '-' && next != '\0') {
            continue;
        }
        fs_version_t v;
        if (fs_version_parse(tag, &v)) {
            *out = v;
            return true;
        }
    }
    return false;
}
