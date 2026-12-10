#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/msgfmt.h"

static void long_path(char *out, char c, const char *suffix)
{
    size_t len = 255 - strlen(suffix);
    memcpy(out, "sdmc:/", 6);
    memset(out + 6, c, len - 6);
    strcpy(out + len, suffix);
}

int main(void)
{
    char out[FS_MSG_PATH_MAX];
    fs_msg_short_path("sdmc:/boot.firm", out, sizeof(out));
    CHECK_EQ_STR(out, "sdmc:/boot.firm"); /* short: unchanged */
    char p[256];
    long_path(p, 'a', "/boot.firm");
    CHECK_EQ_INT(strlen(p), 255);
    fs_msg_short_path(p, out, sizeof(out));
    CHECK(strlen(out) < sizeof(out));
    CHECK(strstr(out, "...") != NULL);
    CHECK(strncmp(out, "sdmc:/", 6) == 0);
    CHECK(strcmp(out + strlen(out) - 10, "/boot.firm") == 0); /* the end is kept */
    /* exactly cap-1 bytes still fits; cap bytes does not */
    char fit[FS_MSG_PATH_MAX + 1];
    memset(fit, 'x', sizeof(fit));
    fit[FS_MSG_PATH_MAX - 1] = '\0';
    fs_msg_short_path(fit, out, sizeof(out));
    CHECK_EQ_STR(out, fit);
    fit[FS_MSG_PATH_MAX - 1] = 'x';
    fit[FS_MSG_PATH_MAX] = '\0';
    fs_msg_short_path(fit, out, sizeof(out));
    CHECK(strstr(out, "...") != NULL && strlen(out) == FS_MSG_PATH_MAX - 1);

    /* the STOPPED text with 255-byte paths: it fits FS_MSG_MAX with room, keeps the instruction, the old file and the log hint */
    char path[256], tmp[260], bak[260];
    long_path(path, 'p', "/GodMode9.firm");
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    snprintf(bak, sizeof(bak), "%s.bak", path);
    for (int lang = 0; lang < 2; lang++) {
        char msg[FS_MSG_MAX];
        fs_msg_stopped((fs_lang)lang, path, tmp, bak, msg, sizeof(msg));
        CHECK(strlen(msg) < FS_MSG_MAX - 40); /* nothing was cut by the buffer, and there is room for a prefix */
        CHECK(strstr(msg, lang == 0 ? "MISSING" : "FALTA") != NULL);
        CHECK(strstr(msg, lang == 0 ? "Rename" : "Renombra") != NULL);
        CHECK(strstr(msg, lang == 0 ? "GodMode9 or a PC" : "GodMode9 o un PC") != NULL);
        CHECK(strstr(msg, lang == 0 ? "Old file:" : "Archivo viejo:") != NULL);
        CHECK(strstr(msg, "GodMode9.firm.bak. ") != NULL); /* the end of the old file's name survived */
        const char *hint = lang == 0 ? "Full paths: log.txt." : "Rutas completas: log.txt.";
        CHECK(strcmp(msg + strlen(msg) - strlen(hint), hint) == 0); /* the text ends with the pointer to the log */
        /* path and path.tmp are shown in one form: the shortened base appears with and without the suffix */
        const char *dots = strstr(msg, "...");
        CHECK(dots != NULL);
        char base[FS_MSG_PATH_MAX], want[FS_MSG_PATH_MAX + 8];
        fs_msg_short_path(path, base, sizeof(base));
        snprintf(want, sizeof(want), "%s.tmp", base);
        CHECK(strstr(msg, want) != NULL); /* the same shortened base, plus the suffix */
        snprintf(want, sizeof(want), "%s.bak", base);
        CHECK(strstr(msg, want) != NULL);
    }
    /* the worst case with a prefix like "Luma3DS: 2 of 3 files written; stopped at " still fits whole */
    char worst[FS_MSG_MAX];
    fs_msg_stopped(FS_LANG_ES, path, tmp, bak, worst, sizeof(worst));
    char wrapped[FS_MSG_MAX];
    int w = snprintf(wrapped, sizeof(wrapped), "Luma3DS: %u de %u archivos escritos; se paró en %s", 2u, 3u, worst);
    CHECK(w > 0 && (size_t)w < sizeof(wrapped));
    /* short paths come through whole */
    char msg[FS_MSG_MAX];
    fs_msg_stopped(FS_LANG_EN, "sdmc:/boot.firm", "sdmc:/boot.firm.tmp", "sdmc:/boot.firm.bak", msg, sizeof(msg));
    CHECK_EQ_STR(msg, "STOPPED: sdmc:/boot.firm is MISSING. Rename sdmc:/boot.firm.tmp to sdmc:/boot.firm (GodMode9 or a PC). Old file: sdmc:/boot.firm.bak. Full paths: log.txt.");

    /* the log line carries the three FULL paths, whatever the display shows */
    char logline[1200];
    snprintf(logline, sizeof(logline), fs_msg_stopped_log_fmt(FS_LANG_EN), path, bak, tmp);
    CHECK(strstr(logline, path) != NULL && strstr(logline, bak) != NULL && strstr(logline, tmp) != NULL);
    snprintf(logline, sizeof(logline), fs_msg_stopped_log_fmt(FS_LANG_ES), path, bak, tmp);
    CHECK(strstr(logline, path) != NULL && strstr(logline, bak) != NULL && strstr(logline, tmp) != NULL);

    /* fs_msg_short_path_of: a "suffix" longer than 8 bytes is not a suffix: plain shortening of the whole path */
    {
        char base[256], longer[300], got[FS_MSG_PATH_MAX + 8], want[FS_MSG_PATH_MAX + 8];
        long_path(base, 'p', "/GodMode9.firm");
        snprintf(longer, sizeof(longer), "%s.suffix-way-too-long", base);
        fs_msg_short_path_of(base, longer, got, sizeof(got));
        fs_msg_short_path(longer, want, sizeof(want));
        CHECK_EQ_STR(got, want);
        CHECK(strlen(got) < sizeof(got) && strstr(got, "too-long") != NULL);
        /* a path that does not start with the base: plain shortening of the path, never base + rest */
        char other[256];
        long_path(other, 'q', "/Other.firm");
        fs_msg_short_path_of(base, other, got, sizeof(got));
        fs_msg_short_path(other, want, sizeof(want));
        CHECK_EQ_STR(got, want);
        CHECK(strstr(got, "Other.firm") != NULL);
    }

    /* a write error is shown as the STOPPED text itself, any other as "<short dest>: why" */
    char wf[FS_MSG_MAX];
    fs_msg_write_failed(path, msg, wf, sizeof(wf));
    CHECK_EQ_STR(wf, msg);
    fs_msg_stopped(FS_LANG_ES, path, tmp, bak, msg, sizeof(msg));
    fs_msg_write_failed(path, msg, wf, sizeof(wf));
    CHECK_EQ_STR(wf, msg);
    fs_msg_write_failed(path, "Could not write x (errno 28). Is the SD card full or locked?", wf, sizeof(wf));
    CHECK(strstr(wf, "...") != NULL && strstr(wf, ": Could not write x") != NULL && strlen(wf) < 160);
    fs_msg_write_failed("sdmc:/a.firm", "boom", wf, sizeof(wf));
    CHECK_EQ_STR(wf, "sdmc:/a.firm: boom");

    /* a multibyte character is never cut in half: 2-byte "é" runs, cut points at every offset */
    char u[256];
    memcpy(u, "sdmc:/", 6);
    for (size_t i = 6; i + 2 < 250; i += 2) {
        memcpy(u + i, "\xC3\xA9", 2);
    }
    u[250] = '\0';
    for (size_t extra = 0; extra < 2; extra++) { /* both parities of the cut */
        char v[256];
        v[0] = 'x';
        memcpy(v + 1, u + extra, 249 - extra);
        v[250 - extra] = '\0';
        char o[FS_MSG_PATH_MAX];
        fs_msg_short_path(v, o, sizeof(o));
        for (const unsigned char *c = (const unsigned char *)o; *c; c++) {
            if (*c >= 0xC0) {
                CHECK((c[1] & 0xC0) == 0x80); /* a lead byte is followed by its continuation */
            }
            if (*c >= 0x80 && *c < 0xC0) {
                CHECK(c > (const unsigned char *)o && c[-1] >= 0x80); /* a continuation follows a multibyte byte */
            }
        }
    }
    /* a buffer too small for start, end and dots gets just the dots, never an overrun */
    char tiny[8];
    fs_msg_short_path(path, tiny, sizeof(tiny));
    CHECK_EQ_STR(tiny, "...");
    char two[2];
    fs_msg_short_path(path, two, sizeof(two));
    CHECK_EQ_STR(two, ".");
    fs_msg_short_path(path, two, 0);

    /* when the long copy is shown: errors over the line length, once per message (sequence number), even if the text repeats */
    CHECK(fs_msg_show_long(true, FS_MSG_LINE_MAX + 1, 5, 4));
    CHECK(!fs_msg_show_long(true, FS_MSG_LINE_MAX + 1, 5, 5)); /* already shown */
    CHECK(fs_msg_show_long(true, FS_MSG_LINE_MAX + 1, 6, 5));  /* the same text said again: a new seq */
    CHECK(!fs_msg_show_long(true, FS_MSG_LINE_MAX, 6, 5));     /* fits the line */
    CHECK(!fs_msg_show_long(false, 300, 6, 5));                /* not an error */
    CHECK(!fs_msg_show_long(true, 0, 6, 5));
    return CHECK_DONE();
}
