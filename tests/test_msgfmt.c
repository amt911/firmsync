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

    /* the STOPPED text with 255-byte paths: the instruction and the old file are still there, in 384 bytes */
    char path[256], tmp[260], bak[260];
    long_path(path, 'p', "/GodMode9.firm");
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    snprintf(bak, sizeof(bak), "%s.bak", path);
    for (int lang = 0; lang < 2; lang++) {
        char msg[384];
        fs_msg_stopped((fs_lang)lang, path, tmp, bak, msg, sizeof(msg));
        CHECK(strlen(msg) < sizeof(msg) - 1); /* nothing was cut by the buffer */
        CHECK(strstr(msg, lang == 0 ? "MISSING" : "FALTA") != NULL);
        CHECK(strstr(msg, lang == 0 ? "Rename" : "Renombra") != NULL);
        CHECK(strstr(msg, lang == 0 ? "GodMode9 or a PC" : "GodMode9 o un PC") != NULL);
        CHECK(strstr(msg, lang == 0 ? "Old file:" : "Archivo viejo:") != NULL);
        CHECK(msg[strlen(msg) - 1] == '.');
        CHECK(strstr(msg, "GodMode9.firm.bak.") != NULL); /* the end of the old file's name survived */
    }
    /* short paths come through whole */
    char msg[384];
    fs_msg_stopped(FS_LANG_EN, "sdmc:/boot.firm", "sdmc:/boot.firm.tmp", "sdmc:/boot.firm.bak", msg, sizeof(msg));
    CHECK_EQ_STR(msg, "STOPPED: sdmc:/boot.firm is MISSING. Rename sdmc:/boot.firm.tmp to sdmc:/boot.firm (GodMode9 or a PC). Old file: sdmc:/boot.firm.bak.");
    /* when the long copy is shown: errors over the line length, once per message (sequence number), even if the text repeats */
    CHECK(fs_msg_show_long(true, FS_MSG_LINE_MAX + 1, 5, 4));
    CHECK(!fs_msg_show_long(true, FS_MSG_LINE_MAX + 1, 5, 5)); /* already shown */
    CHECK(fs_msg_show_long(true, FS_MSG_LINE_MAX + 1, 6, 5));  /* the same text said again: a new seq */
    CHECK(!fs_msg_show_long(true, FS_MSG_LINE_MAX, 6, 5));     /* fits the line */
    CHECK(!fs_msg_show_long(false, 300, 6, 5));                /* not an error */
    CHECK(!fs_msg_show_long(true, 0, 6, 5));
    return CHECK_DONE();
}
