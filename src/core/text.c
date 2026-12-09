#include "core/text.h"

#include <stdbool.h>
#include <stdint.h>

static const struct {
    uint32_t code_point;
    unsigned char cp437;
} MAP[] = {
    {0x00E1, 0xA0}, /* á */
    {0x00E9, 0x82}, /* é */
    {0x00ED, 0xA1}, /* í */
    {0x00F3, 0xA2}, /* ó */
    {0x00FA, 0xA3}, /* ú */
    {0x00F1, 0xA4}, /* ñ */
    {0x00D1, 0xA5}, /* Ñ */
    {0x00FC, 0x81}, /* ü */
    {0x00DC, 0x9A}, /* Ü */
    {0x00BF, 0xA8}, /* ¿ */
    {0x00A1, 0xAD}, /* ¡ */
    {0x00C9, 0x90}, /* É */
    {0x00E7, 0x87}, /* ç */
    {0x00C7, 0x80}, /* Ç */
    {0x00AA, 0xA6}, /* ª */
    {0x00BA, 0xA7}, /* º */
    {0x00AB, 0xAE}, /* « */
    {0x00BB, 0xAF}, /* » */
    {0x00C1, 'A'},  /* Á: not in the font */
    {0x00CD, 'I'},  /* Í: not in the font */
    {0x00D3, 'O'},  /* Ó: not in the font */
    {0x00DA, 'U'},  /* Ú: not in the font */
};

static bool is_cont(unsigned char c)
{
    return (c & 0xC0) == 0x80;
}

/* Decodes one UTF-8 sequence at `s`. Returns its length and sets `*cp`; on an invalid sequence
 * returns how many bytes to skip (the lead byte and the continuation bytes after it) and sets
 * `*cp` to UINT32_MAX. */
static size_t decode(const unsigned char *s, uint32_t *cp)
{
    unsigned char c = s[0];
    size_t len;
    uint32_t min, value;
    if (c < 0x80) {
        *cp = c;
        return 1;
    } else if (c >= 0xC2 && c <= 0xDF) {
        len = 2, min = 0x80, value = c & 0x1F;
    } else if (c >= 0xE0 && c <= 0xEF) {
        len = 3, min = 0x800, value = c & 0x0F;
    } else if (c >= 0xF0 && c <= 0xF4) {
        len = 4, min = 0x10000, value = c & 0x07;
    } else {
        len = 0, min = 0, value = 0; /* invalid lead byte */
    }

    size_t i = 1;
    if (len != 0) {
        for (; i < len && is_cont(s[i]); i++) {
            value = (value << 6) | (s[i] & 0x3F);
        }
        /* Surrogates and values above U+10FFFF need no check here: they are not in MAP, so they
         * print as '?' like any other unmapped code point. Overlong forms do need it: they would
         * otherwise turn into ASCII. */
        if (i == len && value >= min) {
            *cp = value;
            return len;
        }
    }
    /* Invalid: skip the lead byte and any continuation bytes right after it. */
    for (i = 1; i < 4 && s[i] != '\0' && is_cont(s[i]); i++) {
    }
    *cp = UINT32_MAX;
    return i;
}

static unsigned char to_cp437(uint32_t cp)
{
    if (cp == '\n') {
        return '\n';
    }
    if (cp < 0x20 || cp == 0x7F) {
        return '?'; /* ESC, CR, TAB...: would move the console cursor */
    }
    if (cp < 0x80) {
        return (unsigned char)cp;
    }
    for (size_t i = 0; i < sizeof(MAP) / sizeof(MAP[0]); i++) {
        if (MAP[i].code_point == cp) {
            return MAP[i].cp437;
        }
    }
    return '?';
}

size_t fs_utf8_to_cp437(const char *in, char *out, size_t outlen)
{
    if (outlen == 0) {
        return 0;
    }
    size_t n = 0;
    const unsigned char *p = (const unsigned char *)in;
    while (p != NULL && *p != '\0' && n + 1 < outlen) {
        uint32_t cp;
        p += decode(p, &cp);
        out[n++] = (char)(cp == UINT32_MAX ? '?' : to_cp437(cp));
    }
    out[n] = '\0';
    return n;
}
