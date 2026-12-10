#include <string.h>

#include "check.h"
#include "core/ctrnand_text.h"

static fs_cn_confirm_in conf(void)
{
    fs_cn_confirm_in c;
    memset(&c, 0, sizeof(c));
    c.comp = FS_CN_LUMA;
    c.src = "sdmc:/boot.firm";
    c.dest = "/boot.firm";
    for (int i = 0; i < 32; i++) {
        c.sd_hash[i] = (uint8_t)(0xA0 + i);
        c.ctr_hash[i] = (uint8_t)(0x10 + i);
    }
    c.sd_size = 307712;
    c.ctr_present = true;
    c.battery_percent = 80;
    return c;
}

static bool any_line_has(char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX], int n, const char *needle)
{
    for (int i = 0; i < n; i++) {
        if (strstr(lines[i], needle) != NULL) {
            return true;
        }
    }
    return false;
}

static void test_confirm(void)
{
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    fs_cn_confirm_in c = conf();
    int n = fs_cn_build_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_INT(n, FS_UI_CONFIRM_MAX_LINES);
    CHECK(strstr(title, "Luma3DS") != NULL);
    CHECK(any_line_has(lines, n, "sdmc:/boot.firm"));
    CHECK(any_line_has(lines, n, "nand:/boot.firm"));
    CHECK(any_line_has(lines, n, "a0a1a2a3a4a5a6a7")); /* SD hash, first 16 digits */
    CHECK(!any_line_has(lines, n, "a0a1a2a3a4a5a6a7a8"));
    CHECK(any_line_has(lines, n, "10111213141516"));  /* the CTRNAND hash being replaced */
    CHECK(any_line_has(lines, n, "301 KiB"));
    CHECK(any_line_has(lines, n, "80 %"));
    CHECK(any_line_has(lines, n, "NAND backup"));
    CHECK(any_line_has(lines, n, ".bak"));
    CHECK(!any_line_has(lines, n, "Dry run"));
    for (int i = 0; i < n; i++) {
        CHECK(strlen(lines[i]) > 0 && strlen(lines[i]) < FS_UI_CONFIRM_LINE_MAX - 1);
    }

    /* dry run: says it still writes and deletes a temporary file on CTRNAND */
    c.dry_run = true;
    n = fs_cn_build_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK(any_line_has(lines, n, "Dry run"));
    CHECK(any_line_has(lines, n, "only a temp file, then deleted"));
    for (int i = 0; i < n; i++) {
        CHECK(strlen(lines[i]) <= 46); /* every line stays at the normal font size on the 3DS screen */
    }
    CHECK(!any_line_has(lines, n, ".bak kept"));
    CHECK(any_line_has(lines, n, "CTRNAND"));
    n = fs_cn_build_confirm(FS_LANG_ES, &c, title, sizeof(title), lines);
    for (int i = 0; i < n; i++) {
        CHECK(strlen(lines[i]) <= 52); /* ES: a few accents count as two bytes */
    }
    CHECK(any_line_has(lines, n, "Simulacro"));
    CHECK(any_line_has(lines, n, "temporal"));

    /* missing CTRNAND file, unknown battery, charger */
    c = conf();
    c.ctr_present = false;
    c.battery_percent = -1;
    n = fs_cn_build_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK(any_line_has(lines, n, "missing"));
    CHECK(any_line_has(lines, n, "no backup needed")); /* nothing to back up: no .bak is promised */
    CHECK(!any_line_has(lines, n, ".bak"));
    CHECK(any_line_has(lines, n, "unknown"));
    CHECK(!any_line_has(lines, n, "10111213"));
    c.battery_percent = 15;
    c.charger = true;
    n = fs_cn_build_confirm(FS_LANG_ES, &c, title, sizeof(title), lines);
    CHECK(any_line_has(lines, n, "15 %"));
    CHECK(any_line_has(lines, n, "cargador"));
    CHECK(any_line_has(lines, n, "copia de la NAND"));
    CHECK(any_line_has(lines, n, "no existe"));
    CHECK(any_line_has(lines, n, "no hace falta copia"));

    /* GodMode9 */
    c = conf();
    c.comp = FS_CN_GM9;
    c.src = "sdmc:/luma/payloads/GodMode9.firm";
    c.dest = "/rw/luma/payloads/GodMode9.firm";
    n = fs_cn_build_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK(strstr(title, "GodMode9") != NULL);
    CHECK(any_line_has(lines, n, "nand:/rw/luma/payloads/GodMode9.firm"));
    /* the EN and ES texts differ line by line */
    char t2[64], l2[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    fs_cn_build_confirm(FS_LANG_ES, &c, t2, sizeof(t2), l2);
    CHECK(strcmp(title, t2) != 0);
    CHECK(strcmp(lines[6], l2[6]) != 0);
}

static void test_result(void)
{
    char out[300];
    fs_cn_file_result r[2] = {
        {FS_CN_LUMA, "/boot.firm", FS_CN_O_WRITTEN, NULL, FS_CN_HINT_STRANDED},
        {FS_CN_GM9, "/rw/luma/payloads/GodMode9.firm", FS_CN_O_WRITTEN, NULL, FS_CN_HINT_STRANDED},
    };
    fs_cn_build_result(FS_LANG_EN, r, 2, false, out, sizeof(out));
    CHECK(strstr(out, "2 of 2 written") != NULL);
    CHECK(strstr(out, "Failed") == NULL);

    /* the second fails: 1 of 2, its name and reason */
    r[1].outcome = FS_CN_O_FAILED;
    r[1].detail = "Could not put x in place.";
    fs_cn_build_result(FS_LANG_EN, r, 2, false, out, sizeof(out));
    CHECK(strstr(out, "1 of 2 written") != NULL);
    CHECK(strstr(out, "nand:/rw/luma/payloads/GodMode9.firm") != NULL);
    CHECK(strstr(out, "Could not put x in place.") != NULL);
    fs_cn_build_result(FS_LANG_ES, r, 2, false, out, sizeof(out));
    CHECK(strstr(out, "1 de 2 escritos") != NULL);
    CHECK(strstr(out, "Falló") != NULL);

    /* the first fails: nothing written, the second was not attempted and is named */
    r[0].outcome = FS_CN_O_FAILED;
    r[0].detail = "boom";
    r[1].outcome = FS_CN_O_NOT_RUN;
    r[1].detail = NULL;
    fs_cn_build_result(FS_LANG_EN, r, 2, false, out, sizeof(out));
    CHECK(strstr(out, "0 of 2 written") != NULL);
    CHECK(strstr(out, "nand:/boot.firm") != NULL);
    CHECK(strstr(out, "Not attempted: nand:/rw/luma/payloads/GodMode9.firm") != NULL);
    fs_cn_build_result(FS_LANG_ES, r, 2, false, out, sizeof(out));
    CHECK(strstr(out, "No se intentó: nand:/rw/luma/payloads/GodMode9.firm") != NULL);

    /* a failure without a detail still says it failed */
    r[0].detail = NULL;
    fs_cn_build_result(FS_LANG_EN, r, 1, false, out, sizeof(out));
    CHECK(strstr(out, "0 of 1 written") != NULL);
    CHECK(strstr(out, "Failed: nand:/boot.firm") != NULL);

    /* dry run */
    r[0].outcome = r[1].outcome = FS_CN_O_DRY_OK;
    fs_cn_build_result(FS_LANG_EN, r, 2, true, out, sizeof(out));
    CHECK(strstr(out, "Dry run") != NULL);
    CHECK(strstr(out, "2 of 2 checked") != NULL);
    CHECK(strstr(out, "nothing was replaced") != NULL);
    fs_cn_build_result(FS_LANG_ES, r, 2, true, out, sizeof(out));
    CHECK(strstr(out, "Simulacro") != NULL);
    CHECK(strstr(out, "2 de 2 comprobados") != NULL);

    /* a tiny buffer is cut, never overrun, always terminated */
    char tiny[12];
    fs_cn_build_result(FS_LANG_EN, r, 2, true, tiny, sizeof(tiny));
    CHECK(strlen(tiny) < sizeof(tiny));
}

static void test_restore_outcomes(void)
{
    char out[400];
    fs_cn_file_result r[2] = {
        {FS_CN_LUMA, "/boot.firm", FS_CN_O_FAILED_RESTORED, "Could not put /boot.firm in place.", FS_CN_HINT_STRANDED},
        {FS_CN_GM9, "/rw/luma/payloads/GodMode9.firm", FS_CN_O_NOT_RUN, NULL, FS_CN_HINT_STRANDED},
    };
    fs_cn_build_result(FS_LANG_EN, r, 2, false, out, sizeof(out));
    CHECK(strstr(out, "0 of 2 written") != NULL);
    CHECK(strstr(out, "Failed: nand:/boot.firm") != NULL);
    CHECK(strstr(out, "previous file was restored") != NULL);
    CHECK(strstr(out, "RESTORE FAILED") == NULL);
    CHECK(strstr(out, "Not attempted: nand:/rw/luma/payloads/GodMode9.firm") != NULL);
    fs_cn_build_result(FS_LANG_ES, r, 2, false, out, sizeof(out));
    CHECK(strstr(out, "se restauró el archivo anterior") != NULL);

    /* the loud one: the .bak path and what to do */
    r[0].outcome = FS_CN_O_FAILED_RESTORE_FAILED;
    fs_cn_build_result(FS_LANG_EN, r, 2, false, out, sizeof(out));
    CHECK(strstr(out, "RESTORE FAILED") != NULL);
    CHECK(strstr(out, "nand:/boot.firm.bak") != NULL);
    CHECK(strstr(out, "GodMode9") != NULL);
    CHECK(strstr(out, "1:/boot.firm.bak") != NULL);
    CHECK(strstr(out, "Could not put /boot.firm in place.") != NULL);
    fs_cn_build_result(FS_LANG_ES, r, 2, false, out, sizeof(out));
    CHECK(strstr(out, "NO SE PUDO RESTAURAR") != NULL);
    CHECK(strstr(out, "1:/boot.firm.bak") != NULL);
    CHECK(strstr(out, "renombra") != NULL);
    /* GodMode9 payload: its own .bak */
    fs_cn_file_result g = {FS_CN_GM9, "/rw/luma/payloads/GodMode9.firm", FS_CN_O_FAILED_RESTORE_FAILED, "x", FS_CN_HINT_STRANDED};
    fs_cn_build_result(FS_LANG_EN, &g, 1, false, out, sizeof(out));
    CHECK(strstr(out, "1:/rw/luma/payloads/GodMode9.firm.bak") != NULL);
    /* the log line is just as loud */
    fs_cn_build_log_line(FS_LANG_EN, &g, out, sizeof(out));
    CHECK(strstr(out, "RESTORE FAILED") != NULL && strstr(out, "nand:/rw/luma/payloads/GodMode9.firm.bak") != NULL);
    fs_cn_build_log_line(FS_LANG_ES, &g, out, sizeof(out));
    CHECK(strstr(out, "NO SE PUDO RESTAURAR") != NULL);
    r[0].outcome = FS_CN_O_FAILED_RESTORED;
    fs_cn_build_log_line(FS_LANG_EN, &r[0], out, sizeof(out));
    CHECK(strstr(out, "FAILED") != NULL && strstr(out, "restored") != NULL && strstr(out, "RESTORE FAILED") == NULL);
    fs_cn_build_log_line(FS_LANG_ES, &r[0], out, sizeof(out));
    CHECK(strstr(out, "restaur") != NULL);
    /* neither is counted as written */
    fs_cn_build_result(FS_LANG_EN, &r[0], 1, false, out, sizeof(out));
    CHECK(strstr(out, "0 of 1 written") != NULL);
}

static fs_cn_input force_input(void)
{
    fs_cn_input in;
    memset(&in, 0, sizeof(in));
    in.comp = FS_CN_LUMA;
    in.sd.version = (fs_version_t){13, 5, 0, 2};
    in.sd.version_known = true;
    in.running = (fs_version_t){13, 4, 0, 2};
    in.running_valid = true;
    return in;
}

static void test_force_confirm(void)
{
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    fs_cn_input in = force_input();
    int n = fs_cn_build_force_confirm(FS_LANG_EN, &in, FS_CN_FORCE_RUNNING_OLDER, title, sizeof(title), lines);
    CHECK(n > 0 && n <= FS_UI_CONFIRM_MAX_LINES);
    CHECK(strstr(title, "Force") != NULL);
    CHECK(any_line_has(lines, n, "Reboot and check"));
    CHECK(any_line_has(lines, n, "boots"));
    CHECK(!any_line_has(lines, n, ".i_am_fine")); /* only the bits that are set */
    for (int i = 0; i < n; i++) {
        CHECK(strlen(lines[i]) < FS_UI_CONFIRM_LINE_MAX);
    }

    /* every set bit shows, whichever the combination: the legal ones are one of older/newer/unknown, plus the opt-out */
    static const unsigned masks[] = {
        FS_CN_FORCE_RUNNING_OLDER, FS_CN_FORCE_RUNNING_NEWER, FS_CN_FORCE_VERSION_UNKNOWN, FS_CN_FORCE_OPTOUT,
        FS_CN_FORCE_RUNNING_OLDER | FS_CN_FORCE_OPTOUT, FS_CN_FORCE_RUNNING_NEWER | FS_CN_FORCE_OPTOUT,
        FS_CN_FORCE_VERSION_UNKNOWN | FS_CN_FORCE_OPTOUT,
    };
    for (size_t m = 0; m < sizeof(masks) / sizeof(masks[0]); m++) {
        for (int lang = 0; lang < 2; lang++) {
            in = force_input();
            if (masks[m] & FS_CN_FORCE_RUNNING_NEWER) {
                in.running = (fs_version_t){13, 6, 0, 2};
            }
            n = fs_cn_build_force_confirm((fs_lang)lang, &in, masks[m], title, sizeof(title), lines);
            if (n <= 0 || n > FS_UI_CONFIRM_MAX_LINES) {
                fprintf(stderr, "mask %u lang %d: %d lines\n", masks[m], lang, n);
            }
            CHECK(n > 0 && n <= FS_UI_CONFIRM_MAX_LINES);
            for (unsigned bit = 1; bit <= FS_CN_FORCE_OPTOUT * 4; bit <<= 1) {
                char msg[300];
                fs_cn_force_message(bit, &in.sd.version, &in.running, (fs_lang)lang, msg, sizeof(msg));
                /* a distinctive word of the message: its first four words must be on the screen, in order, when the bit is set */
                char probe[40], joined[FS_UI_CONFIRM_MAX_LINES * FS_UI_CONFIRM_LINE_MAX] = "";
                snprintf(probe, sizeof(probe), "%.20s", msg);
                for (int i = 0; i < n; i++) { /* a probe may straddle a line break */
                    strcat(joined, lines[i]);
                    strcat(joined, " ");
                }
                CHECK_EQ_INT(strstr(joined, probe) != NULL, (masks[m] & bit) != 0);
            }
        }
    }
    /* the newer message names both versions */
    in = force_input();
    in.running = (fs_version_t){13, 3, 2, 3};
    n = fs_cn_build_force_confirm(FS_LANG_EN, &in, FS_CN_FORCE_RUNNING_NEWER, title, sizeof(title), lines);
    CHECK(any_line_has(lines, n, "v13.5") && any_line_has(lines, n, "v13.3.2"));
    /* an empty mask, or a bit that does not exist, has nothing to force: refused (-1), never a blank confirmation */
    CHECK_EQ_INT(fs_cn_build_force_confirm(FS_LANG_EN, &in, 0, title, sizeof(title), lines), -1);
    CHECK_EQ_INT(fs_cn_build_force_confirm(FS_LANG_EN, &in, 16, title, sizeof(title), lines), -1);
    /* all four at once cannot be shown: -1, so the caller stops instead of dropping a reason */
    CHECK_EQ_INT(fs_cn_build_force_confirm(FS_LANG_EN, &in, FS_CN_FORCE_ALL, title, sizeof(title), lines), -1);
    CHECK_EQ_INT(fs_cn_build_force_confirm(FS_LANG_ES, &in, FS_CN_FORCE_ALL, title, sizeof(title), lines), -1);
    /* the Spanish title differs */
    char t2[64];
    fs_cn_build_force_confirm(FS_LANG_EN, &in, FS_CN_FORCE_OPTOUT, title, sizeof(title), lines);
    fs_cn_build_force_confirm(FS_LANG_ES, &in, FS_CN_FORCE_OPTOUT, t2, sizeof(t2), lines);
    CHECK(strcmp(title, t2) != 0);
}

static void test_log_line(void)
{
    char out[300];
    fs_cn_file_result r = {FS_CN_LUMA, "/boot.firm", FS_CN_O_WRITTEN, NULL, FS_CN_HINT_STRANDED};
    fs_cn_build_log_line(FS_LANG_EN, &r, out, sizeof(out));
    CHECK(strstr(out, "nand:/boot.firm") != NULL && strstr(out, "written") != NULL);
    r.outcome = FS_CN_O_FAILED;
    r.detail = "why";
    fs_cn_build_log_line(FS_LANG_EN, &r, out, sizeof(out));
    CHECK(strstr(out, "FAILED") != NULL && strstr(out, "why") != NULL);
    r.outcome = FS_CN_O_NOT_RUN;
    fs_cn_build_log_line(FS_LANG_ES, &r, out, sizeof(out));
    CHECK(strstr(out, "no se intentó") != NULL);
    r.outcome = FS_CN_O_DRY_OK;
    fs_cn_build_log_line(FS_LANG_ES, &r, out, sizeof(out));
    CHECK(strstr(out, "simulacro") != NULL);
}

/* The loud text of a failed restore must reach the screen in full and name the right files: never a .bak that does not
 * exist, always the .tmp when it is the new file's place. fs_cn_wrap loses nothing, and says so (-1) when it cannot. */
static void test_restore_failed_fits_the_screen(void)
{
    static const char *dests[] = {"/boot.firm", "/rw/luma/payloads/GodMode9.firm"};
    for (int lang = 0; lang < 2; lang++) {
        for (size_t d = 0; d < 2; d++) {
            for (int h = FS_CN_HINT_STRANDED; h <= FS_CN_HINT_UNVERIFIED_NO_BAK; h++) {
                fs_cn_file_result r = {FS_CN_LUMA, dests[d], FS_CN_O_FAILED_RESTORE_FAILED, lang ? "el archivo falta en CTRNAND" : "the file is missing from CTRNAND", (fs_cn_hint)h};
                char text[500], lines[16][FS_UI_CONFIRM_LINE_MAX], joined[900] = "", want[500], log[500];
                fs_cn_build_result((fs_lang)lang, &r, 1, false, text, sizeof(text));
                int n = fs_cn_wrap(text, 46, 16, lines);
                CHECK(n >= 1 && n <= 16);
                size_t w = 0;
                for (const char *c = text; *c != '\0'; c++) {
                    if (*c != ' ') {
                        want[w++] = *c;
                    }
                }
                want[w] = '\0';
                for (int i = 0; i < n; i++) {
                    CHECK(strlen(lines[i]) <= 46);
                    for (const char *c = lines[i]; *c != '\0'; c++) {
                        if (*c != ' ') {
                            strncat(joined, c, 1);
                        }
                    }
                }
                CHECK_EQ_STR(joined, want); /* nothing cut */
                CHECK(strstr(text, "1:") != NULL);
                bool no_bak = h == FS_CN_HINT_BAD_AT_DEST_NO_BAK || h == FS_CN_HINT_UNVERIFIED_NO_BAK;
                char bak[100];
                snprintf(bak, sizeof(bak), "%s.bak", dests[d]);
                bool names_bak = strstr(text, bak) != NULL;
                CHECK_EQ_INT(names_bak, !no_bak); /* a .bak that does not exist is never named */
                char tmp[100];
                snprintf(tmp, sizeof(tmp), "%s.tmp", dests[d]);
                CHECK_EQ_INT(strstr(text, tmp) != NULL, h == FS_CN_HINT_STRANDED || h == FS_CN_HINT_RESTORE_STRANDED);
                fs_cn_build_log_line((fs_lang)lang, &r, log, sizeof(log));
                CHECK_EQ_INT(strstr(log, bak) != NULL, !no_bak);
            }
        }
    }
    char lines[4][FS_UI_CONFIRM_LINE_MAX];
    CHECK_EQ_INT(fs_cn_wrap("aaa bbb ccc ddd eee fff ggg", 8, 3, lines), -1); /* needs 4 lines: refused, not cut */
    CHECK_EQ_INT(fs_cn_wrap("a b", 8, 3, lines), 1);
    CHECK_EQ_STR(lines[0], "a b");
    CHECK_EQ_INT(fs_cn_wrap("aaaaaaaaaaaa", 5, 3, lines), 3); /* a long word is cut */
    CHECK_EQ_INT(fs_cn_wrap("x", 0, 3, lines), -1);
    CHECK_EQ_INT(fs_cn_wrap("", 8, 3, lines), 0);
    CHECK_EQ_INT(fs_cn_wrap("\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9", 3, 4, lines), 4); /* never inside a character */
    CHECK_EQ_STR(lines[0], "\xC3\xA9");
}

/* Display only (a notice already in log.txt): text that does not fit ends its last line with "…" instead of showing nothing.
 * A notice of up to FS_MSG_MAX bytes used to vanish from the full view when fs_cn_wrap said -1 (review, 2026-12-10). */
static void test_wrap_clip(void)
{
    char lines[16][FS_UI_CONFIRM_LINE_MAX];
    /* fits: the same as fs_cn_wrap */
    CHECK_EQ_INT(fs_cn_wrap_clip("aaa bbb ccc", 8, 3, lines), 2);
    CHECK_EQ_STR(lines[0], "aaa bbb");
    CHECK_EQ_STR(lines[1], "ccc");
    /* does not fit: the most that fits, then "…" (3 bytes) on the last line */
    const char *ten = "abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij abcdefghij";
    CHECK_EQ_INT(fs_cn_wrap_clip(ten, 21, 3, lines), 3);
    CHECK_EQ_STR(lines[0], "abcdefghij abcdefghij");
    CHECK_EQ_STR(lines[1], "abcdefghij abcdefghij");
    CHECK_EQ_STR(lines[2], "abcdefghij abcdefg\xE2\x80\xA6");
    /* never inside a UTF-8 character: width 11 would take "aaaa ñ" + half an "ñ" + "…" (11 bytes) if cuts were bytes */
    CHECK_EQ_INT(fs_cn_wrap_clip("aaaa \xC3\xB1\xC3\xB1\xC3\xB1 bbbb cccc", 11, 1, lines), 1);
    CHECK_EQ_STR(lines[0], "aaaa \xC3\xB1\xE2\x80\xA6");
    /* nothing can be shown: no lines, no width, a width too narrow even for "…" */
    CHECK_EQ_INT(fs_cn_wrap_clip(ten, 21, 0, lines), 0);
    CHECK_EQ_INT(fs_cn_wrap_clip(ten, 0, 3, lines), 0);
    CHECK_EQ_INT(fs_cn_wrap_clip(ten, 2, 3, lines), 0);
    CHECK_EQ_INT(fs_cn_wrap_clip("", 21, 3, lines), 0);
    /* a notice of FS_MSG_MAX - 1 bytes of long words still shows its first 16 lines */
    char big[768];
    for (size_t i = 0; i < sizeof(big) - 1; i++) {
        big[i] = (i % 40 == 39) ? ' ' : 'x';
    }
    big[sizeof(big) - 1] = '\0';
    CHECK_EQ_INT(fs_cn_wrap(big, 46, 16, lines), -1);
    CHECK_EQ_INT(fs_cn_wrap_clip(big, 46, 16, lines), 16);
    CHECK(strstr(lines[15], "\xE2\x80\xA6") != NULL);
    /* longer than FS_CN_CLIP_MAX: only its first FS_CN_CLIP_MAX bytes are looked at, still clipped, never overrun */
    static char huge[FS_CN_CLIP_MAX + 200];
    for (size_t i = 0; i < sizeof(huge) - 1; i++) {
        huge[i] = (i % 8 == 7) ? ' ' : 'y';
    }
    huge[sizeof(huge) - 1] = '\0';
    /* a clamp that would fall inside a character backs up: "ñ" at bytes FS_CN_CLIP_MAX-1..FS_CN_CLIP_MAX, and 26 lines
     * that hold the whole clamped start: the kept text ends before the "ñ", never with half of it */
    static char wide[1100];
    for (size_t i = 0; i < sizeof(wide) - 1; i++) {
        wide[i] = (i % 10 == 9) ? ' ' : 'z';
    }
    wide[sizeof(wide) - 1] = '\0';
    wide[FS_CN_CLIP_MAX - 1] = (char)0xC3;
    wide[FS_CN_CLIP_MAX] = (char)0xB1;
    char tall[26][FS_UI_CONFIRM_LINE_MAX];
    CHECK_EQ_INT(fs_cn_wrap(wide, 46, 26, tall), -1);
    int nt = fs_cn_wrap_clip(wide, 46, 26, tall);
    CHECK(nt > 0);
    if (nt > 0) {
        size_t ll = strlen(tall[nt - 1]);
        CHECK(ll >= 4 && strcmp(tall[nt - 1] + ll - 3, "\xE2\x80\xA6") == 0);
        CHECK(ll >= 4 && (unsigned char)tall[nt - 1][ll - 4] != 0xC3);
    }
    char one_line[1][FS_UI_CONFIRM_LINE_MAX];
    /* a text that starts with a stray continuation byte: "…" alone is still tried */
    CHECK_EQ_INT(fs_cn_wrap_clip("\xB1zzzzzzzzzzzz", 3, 1, one_line), 1);
    CHECK_EQ_STR(one_line[0], "\xE2\x80\xA6");
    CHECK_EQ_INT(fs_cn_wrap(huge, 46, 16, lines), -1);
    CHECK_EQ_INT(fs_cn_wrap_clip(huge, 46, 16, lines), 16);
    CHECK(strstr(lines[15], "\xE2\x80\xA6") != NULL);
}

static void test_dry_run_detail(void)
{
    fs_cn_file_result r = {FS_CN_GM9, "/rw/luma/payloads/GodMode9.firm", FS_CN_O_DRY_OK, "folder /rw/luma/payloads is missing", FS_CN_HINT_STRANDED};
    char out[400];
    fs_cn_build_result(FS_LANG_EN, &r, 1, true, out, sizeof(out));
    CHECK(strstr(out, "1 of 1 checked") != NULL);
    CHECK(strstr(out, "folder /rw/luma/payloads is missing") != NULL);
    fs_cn_build_log_line(FS_LANG_EN, &r, out, sizeof(out));
    CHECK(strstr(out, "folder /rw/luma/payloads is missing") != NULL);
    r.detail = NULL;
    fs_cn_build_result(FS_LANG_EN, &r, 1, true, out, sizeof(out));
    CHECK(strstr(out, "missing") == NULL);
}

int main(void)
{
    test_wrap_clip();
    test_confirm();
    test_result();
    test_restore_outcomes();
    test_force_confirm();
    test_restore_failed_fits_the_screen();
    test_dry_run_detail();
    test_log_line();
    return CHECK_DONE();
}
