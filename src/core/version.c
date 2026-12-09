#include "core/version.h"

#include <stdio.h>

/* Reads one decimal part (no sign, at least one digit, value <= 65535). */
static bool read_part(const char **p, uint16_t *out)
{
    const char *s = *p;
    unsigned long value = 0;
    if (*s < '0' || *s > '9') {
        return false;
    }
    while (*s >= '0' && *s <= '9') {
        value = value * 10 + (unsigned long)(*s - '0');
        if (value > 65535) {
            return false;
        }
        s++;
    }
    *out = (uint16_t)value;
    *p = s;
    return true;
}

bool fs_version_parse(const char *tag, fs_version_t *out)
{
    if (tag == NULL) {
        return false;
    }
    const char *p = tag;
    if (*p == 'v') {
        p++;
    }
    uint16_t parts[3] = {0, 0, 0};
    unsigned n = 0;
    for (;;) {
        if (n == 3 || !read_part(&p, &parts[n])) {
            return false;
        }
        n++;
        if (*p == '\0') {
            break;
        }
        if (*p != '.') {
            return false;
        }
        p++;
    }
    if (n < 2) {
        return false;
    }
    out->major = parts[0];
    out->minor = parts[1];
    out->patch = parts[2];
    out->nparts = (uint8_t)n;
    return true;
}

int fs_version_compare(const fs_version_t *a, const fs_version_t *b)
{
    if (a->major != b->major) {
        return a->major < b->major ? -1 : 1;
    }
    if (a->minor != b->minor) {
        return a->minor < b->minor ? -1 : 1;
    }
    if (a->patch != b->patch) {
        return a->patch < b->patch ? -1 : 1;
    }
    return 0;
}

fs_version_t fs_version_from_luma(uint32_t packed)
{
    fs_version_t v;
    v.major = (uint16_t)((packed >> 24) & 0xFF);
    v.minor = (uint16_t)((packed >> 16) & 0xFF);
    v.patch = (uint16_t)((packed >> 8) & 0xFF);
    v.nparts = 3;
    return v;
}

void fs_version_format(const fs_version_t *v, char *buf, size_t n)
{
    if (n == 0) {
        return;
    }
    if (v->nparts == 3) {
        snprintf(buf, n, "v%u.%u.%u", (unsigned)v->major, (unsigned)v->minor, (unsigned)v->patch);
    } else {
        snprintf(buf, n, "v%u.%u", (unsigned)v->major, (unsigned)v->minor);
    }
}
