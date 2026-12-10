#include "core/t3x.h"

#include <stdio.h>

#define HDR 5u
#define SUB 12u
#define MAX_SUB 1024
#define MAX_COORD 1024u

static bool fail(char *err, size_t errlen, const char *msg)
{
    if (err != NULL && errlen > 0) {
        snprintf(err, errlen, "%s", msg);
    }
    return false;
}

static unsigned rd16(const uint8_t *p)
{
    return (unsigned)p[0] | (unsigned)p[1] << 8;
}

/* Walks the stream at s[0..n) the way libctru's decompress_lz11 reads it, writing nothing. */
static bool walk(const uint8_t *s, size_t n, size_t want, size_t *used, char *err, size_t errlen)
{
    size_t in = 4, out = 0;
    while (out < want) {
        if (in >= n) {
            return fail(err, errlen, "LZ11 stream ends before the texture is complete");
        }
        unsigned flags = s[in++];
        for (int bit = 7; bit >= 0 && out < want; bit--) {
            if (((flags >> bit) & 1u) == 0) {
                if (in >= n) {
                    return fail(err, errlen, "LZ11 stream ends before the texture is complete");
                }
                in++;
                out++;
                continue;
            }
            if (in >= n) {
                return fail(err, errlen, "LZ11 stream ends inside a block");
            }
            unsigned b0 = s[in];
            size_t need, len;
            unsigned disp;
            unsigned form = b0 >> 4;
            if (form == 0) {
                need = 3;
            } else if (form == 1) {
                need = 4;
            } else {
                need = 2;
            }
            if (n - in < need) {
                return fail(err, errlen, "LZ11 stream ends inside a block");
            }
            if (form == 0) {
                len = (((size_t)b0 << 4) | (s[in + 1] >> 4)) + 0x11;
                disp = ((unsigned)(s[in + 1] & 0xF) << 8) | s[in + 2];
            } else if (form == 1) {
                len = ((((size_t)b0 & 0xF) << 12) | ((size_t)s[in + 1] << 4) | (s[in + 2] >> 4)) + 0x111;
                disp = ((unsigned)(s[in + 2] & 0xF) << 8) | s[in + 3];
            } else {
                len = (size_t)(b0 >> 4) + 1;
                disp = ((unsigned)(b0 & 0xF) << 8) | s[in + 1];
            }
            in += need;
            if ((size_t)disp + 1 > out) {
                return fail(err, errlen, "LZ11 back-reference reaches before the start of the output");
            }
            if (len > want - out) {
                len = want - out; /* libctru clips the last block */
            }
            out += len;
        }
    }
    *used = in;
    return true;
}

bool fs_t3x_check(const uint8_t *b, size_t len, fs_t3x_info *out, char *err, size_t errlen)
{
    if (b == NULL || len < HDR) {
        return fail(err, errlen, "file shorter than the .t3x header");
    }
    unsigned nsub = rd16(b);
    if (nsub < 1 || nsub > MAX_SUB) {
        return fail(err, errlen, "sub-image count outside 1-1024");
    }
    unsigned packed = b[2];
    unsigned type = (packed >> 6) & 1u;
    if (type != 0 || (packed >> 7) != 0) {
        return fail(err, errlen, "texture type is not a 2D texture");
    }
    if (b[3] != 0) {
        return fail(err, errlen, "texture format is not RGBA8");
    }
    if (b[4] != 0) {
        return fail(err, errlen, "texture has mipmaps");
    }
    size_t w = (size_t)1 << ((packed & 7u) + 3);
    size_t h = (size_t)1 << (((packed >> 3) & 7u) + 3);
    size_t table_end = HDR + (size_t)nsub * SUB;
    if (len < table_end + 4) {
        return fail(err, errlen, "file shorter than the sub-image table and stream header");
    }
    for (unsigned i = 0; i < nsub; i++) {
        const uint8_t *p = b + HDR + (size_t)i * SUB;
        unsigned sw = rd16(p), sh = rd16(p + 2);
        if (sw < 1 || sw > w || sh < 1 || sh > h) {
            return fail(err, errlen, "sub-image size outside 1..texture size");
        }
        for (int k = 4; k < 12; k += 2) {
            if (rd16(p + k) > MAX_COORD) {
                return fail(err, errlen, "sub-image coordinate outside 0-1024");
            }
        }
    }
    const uint8_t *s = b + table_end;
    size_t n = len - table_end;
    if (s[0] != 0x11) {
        return fail(err, errlen, "texture stream is not LZ11 (0x11) or uses the extended size");
    }
    size_t size = (size_t)s[1] | (size_t)s[2] << 8 | (size_t)s[3] << 16;
    if (size != w * h * 4) {
        return fail(err, errlen, "LZ11 size differs from width x height x 4");
    }
    size_t used = 0;
    if (!walk(s, n, size, &used, err, errlen)) {
        return false;
    }
    if (out != NULL) {
        out->nsub = (int)nsub;
        out->width = (int)w;
        out->height = (int)h;
        out->tex_bytes = size;
        out->trailing = n - used;
    }
    return true;
}
