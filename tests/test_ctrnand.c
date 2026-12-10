#include <string.h>

#include "check.h"
#include "core/config.h"
#include "core/ctrnand.h"

#define MB (1024ull * 1024ull)
#define GM9_DEST "/rw/luma/payloads/GodMode9.firm"

static void to_gm9(fs_cn_input *in)
{
    in->comp = FS_CN_GM9;
    strcpy(in->dest, GM9_DEST);
}

/* A scenario in which a Luma sync is offered; every test changes one thing. */
static fs_cn_input base(void)
{
    fs_cn_input in;
    memset(&in, 0, sizeof(in));
    in.comp = FS_CN_LUMA;
    strcpy(in.dest, "/boot.firm");
    in.sync_enabled = true;
    in.sd.present = true;
    memset(in.sd.hash, 0x11, FS_SHA256_SIZE);
    in.sd.size = 300 * 1024;
    in.sd.firm = FS_FIRM_OK;
    in.sd.recognised = true;
    in.sd.version_known = true;
    in.sd.version = (fs_version_t){13, 5, 0, 2};
    in.ctr.read = FS_CN_READ_OK;
    memset(in.ctr.hash, 0x22, FS_SHA256_SIZE);
    in.ctr.size = 290 * 1024;
    in.luma_running = true;
    in.running_valid = true;
    in.running = (fs_version_t){13, 5, 0, 2};
    in.batt = (fs_cn_battery){.percent = 80, .band = -1, .charging_known = true, .charger = false};
    in.min_battery_percent = 20;
    in.free_known = true;
    in.free_bytes = 100 * MB;
    return in;
}

static void expect_refused(const fs_cn_input *in, fs_cn_reason why, const char *what)
{
    fs_cn_decision d = fs_cn_decide(in);
    if (d.action != FS_CN_REFUSED || d.reason != why) {
        fprintf(stderr, "%s: action %d reason %d, wanted refused %d\n", what, d.action, d.reason, why);
    }
    CHECK_EQ_INT(d.action, FS_CN_REFUSED);
    CHECK_EQ_INT(d.reason, why);
    CHECK_EQ_INT(d.force_mask, 0);
}

/* ---- paths ---- */

static void test_dest_check(void)
{
    CHECK_EQ_INT(fs_cn_dest_check(FS_CN_LUMA, "/boot.firm"), FS_PATH_OK);
    CHECK_EQ_INT(fs_cn_dest_check(FS_CN_GM9, "/rw/luma/payloads/GodMode9.firm"), FS_PATH_OK);
    CHECK_EQ_INT(fs_cn_dest_check(FS_CN_GM9, "/rw/luma/payloads/start_GodMode9.FIRM"), FS_PATH_OK);
    /* Luma's file is exactly /boot.firm */
    CHECK_EQ_INT(fs_cn_dest_check(FS_CN_LUMA, "/rw/luma/boot.firm"), FS_PATH_NOT_CTRNAND_ALLOWED);
    CHECK_EQ_INT(fs_cn_dest_check(FS_CN_LUMA, "/rw/luma/payloads/GodMode9.firm"), FS_PATH_NOT_CTRNAND_ALLOWED);
    /* the payload is inside /rw/luma/ and a .firm; /boot.firm is Luma's, never the payload's */
    CHECK_EQ_INT(fs_cn_dest_check(FS_CN_GM9, "/boot.firm"), FS_PATH_NOT_CTRNAND_ALLOWED);
    CHECK_EQ_INT(fs_cn_dest_check(FS_CN_GM9, "/rw/luma/config.bin"), FS_PATH_NOT_CTRNAND_ALLOWED);
    CHECK_EQ_INT(fs_cn_dest_check(FS_CN_GM9, "/rw/luma/payloads/GodMode9.firm.bak"), FS_PATH_NOT_CTRNAND_ALLOWED);
    /* the whitelist rules themselves, per component */
    for (int c = 0; c < 2; c++) {
        fs_cn_comp comp = (fs_cn_comp)c;
        CHECK_EQ_INT(fs_cn_dest_check(comp, NULL), FS_PATH_EMPTY);
        CHECK_EQ_INT(fs_cn_dest_check(comp, ""), FS_PATH_EMPTY);
        CHECK_EQ_INT(fs_cn_dest_check(comp, "/rw/luma/../boot.firm"), FS_PATH_TRAVERSAL);
        CHECK_EQ_INT(fs_cn_dest_check(comp, "/rw/luma/./x.firm"), FS_PATH_TRAVERSAL);
        CHECK_EQ_INT(fs_cn_dest_check(comp, "/rw/luma//x.firm"), FS_PATH_TRAVERSAL);
        CHECK_EQ_INT(fs_cn_dest_check(comp, "/rw/luma/a\\b.firm"), FS_PATH_BAD_CHAR);
        CHECK_EQ_INT(fs_cn_dest_check(comp, "nand:/boot.firm"), FS_PATH_NOT_CTRNAND_ALLOWED);
        CHECK_EQ_INT(fs_cn_dest_check(comp, "1:/boot.firm"), FS_PATH_NOT_CTRNAND_ALLOWED);
        CHECK_EQ_INT(fs_cn_dest_check(comp, "/ro/sys/x.firm"), FS_PATH_NOT_CTRNAND_ALLOWED);
        CHECK_EQ_INT(fs_cn_dest_check(comp, "/RW/LUMA/x.firm"), FS_PATH_NOT_CTRNAND_ALLOWED);
    }
    /* bytes the console's FAT never gets from us: trailing dot or space, ':' in a component, non-ASCII, control, DEL */
    for (int c = 0; c < 2; c++) {
        fs_cn_comp comp = (fs_cn_comp)c;
        CHECK_EQ_INT(fs_cn_dest_check(comp, "/rw/luma/payloads/x.firm."), FS_PATH_BAD_CHAR);
        CHECK_EQ_INT(fs_cn_dest_check(comp, "/rw/luma/payloads/x.firm "), FS_PATH_BAD_CHAR);
        CHECK_EQ_INT(fs_cn_dest_check(comp, "/rw/luma/payloads./x.firm"), FS_PATH_BAD_CHAR);
        CHECK_EQ_INT(fs_cn_dest_check(comp, "/rw/luma/pay:loads/x.firm"), FS_PATH_BAD_CHAR);
        CHECK_EQ_INT(fs_cn_dest_check(comp, "/rw/luma/\xc3\xa9.firm"), FS_PATH_BAD_CHAR);
        CHECK_EQ_INT(fs_cn_dest_check(comp, "/rw/luma/\x80.firm"), FS_PATH_BAD_CHAR);
        CHECK_EQ_INT(fs_cn_dest_check(comp, "/rw/luma/a\x1f.firm"), FS_PATH_BAD_CHAR);
        CHECK_EQ_INT(fs_cn_dest_check(comp, "/rw/luma/a\x7f.firm"), FS_PATH_BAD_CHAR);
        CHECK_EQ_INT(fs_cn_dest_check(comp, "/BOOT.FIRM"), FS_PATH_NOT_CTRNAND_ALLOWED);
        CHECK_EQ_INT(fs_cn_dest_check(comp, "/Boot.firm"), FS_PATH_NOT_CTRNAND_ALLOWED);
    }
    char longp[FS_PATH_MAX + 8];
    memcpy(longp, "/rw/luma/", 9);
    memset(longp + 9, 'a', FS_PATH_MAX - 9 + 4);
    longp[FS_PATH_MAX + 4] = '\0';
    CHECK_EQ_INT(fs_cn_dest_check(FS_CN_GM9, longp), FS_PATH_TOO_LONG);
}

static void test_sibling(void)
{
    char out[FS_PATH_MAX + 16];
    CHECK(fs_cn_sibling(FS_CN_LUMA, "/boot.firm", FS_CN_TMP, out, sizeof(out)));
    CHECK_EQ_STR(out, "/boot.firm.tmp");
    CHECK(fs_cn_sibling(FS_CN_LUMA, "/boot.firm", FS_CN_BAK, out, sizeof(out)));
    CHECK_EQ_STR(out, "/boot.firm.bak");
    CHECK(fs_cn_sibling(FS_CN_GM9, "/rw/luma/payloads/GodMode9.firm", FS_CN_BAK_OLD, out, sizeof(out)));
    CHECK_EQ_STR(out, "/rw/luma/payloads/GodMode9.firm.bak.old");
    /* a base that fails the rules gets no sibling */
    CHECK(!fs_cn_sibling(FS_CN_LUMA, "/rw/luma/x.firm", FS_CN_TMP, out, sizeof(out)));
    CHECK(!fs_cn_sibling(FS_CN_GM9, "/rw/luma/../x.firm", FS_CN_TMP, out, sizeof(out)));
    CHECK(!fs_cn_sibling(FS_CN_LUMA, "/boot.firm.bak", FS_CN_BAK, out, sizeof(out)));
    /* no room */
    char small[14];
    CHECK(!fs_cn_sibling(FS_CN_LUMA, "/boot.firm", FS_CN_TMP, small, sizeof(small)));
    /* the sibling must stay under the path cap: a base of FS_PATH_MAX - 1 bytes has no room for ".tmp" */
    char maxp[FS_PATH_MAX];
    memcpy(maxp, "/rw/luma/", 9);
    memset(maxp + 9, 'a', FS_PATH_MAX - 1 - 9 - 5);
    memcpy(maxp + FS_PATH_MAX - 1 - 5, ".firm", 6);
    CHECK_EQ_INT(fs_cn_dest_check(FS_CN_GM9, maxp), FS_PATH_OK);
    CHECK(!fs_cn_sibling(FS_CN_GM9, maxp, FS_CN_TMP, out, sizeof(out)));
}

static void test_parent_dir(void)
{
    char out[FS_PATH_MAX];
    CHECK(fs_cn_parent_dir(FS_CN_GM9, GM9_DEST, out, sizeof(out)));
    CHECK_EQ_STR(out, "/rw/luma/payloads");
    CHECK(fs_cn_parent_dir(FS_CN_GM9, "/rw/luma/x.firm", out, sizeof(out)));
    CHECK_EQ_STR(out, "/rw/luma");
    CHECK(fs_cn_parent_dir(FS_CN_GM9, "/rw/luma/a/b/x.firm", out, sizeof(out)));
    CHECK_EQ_STR(out, "/rw/luma/a/b");
    /* the root needs no directory */
    CHECK(!fs_cn_parent_dir(FS_CN_LUMA, "/boot.firm", out, sizeof(out)));
    /* only for a destination that passes the rules: never /rw, /, or anything above /rw/luma */
    CHECK(!fs_cn_parent_dir(FS_CN_GM9, "/rw/x.firm", out, sizeof(out)));
    CHECK(!fs_cn_parent_dir(FS_CN_GM9, "/rw/luma/../../x.firm", out, sizeof(out)));
    CHECK(!fs_cn_parent_dir(FS_CN_GM9, "/rw/luma/payloads/x.bin", out, sizeof(out)));
    CHECK(!fs_cn_parent_dir(FS_CN_LUMA, GM9_DEST, out, sizeof(out)));
    CHECK(!fs_cn_parent_dir(FS_CN_GM9, "/rw/luma/\xc3\xa9/x.firm", out, sizeof(out)));
    CHECK(!fs_cn_parent_dir(FS_CN_GM9, NULL, out, sizeof(out)));
    /* no room */
    char small[17];
    CHECK(!fs_cn_parent_dir(FS_CN_GM9, GM9_DEST, small, sizeof(small))); /* needs 18 */
    char ok[18];
    CHECK(fs_cn_parent_dir(FS_CN_GM9, GM9_DEST, ok, sizeof(ok)));
    out[0] = 'Z';
    CHECK(!fs_cn_parent_dir(FS_CN_GM9, "/boot.firm", out, sizeof(out)));
    CHECK_EQ_INT(out[0], 'Z'); /* untouched on refusal */
}

static void test_read_class(void)
{
    /* only "not found" is absence; every other code, and a failed read of an opened file, is a failure */
    CHECK_EQ_INT(fs_cn_read_class(true, 0, true), FS_CN_READ_OK);
    CHECK_EQ_INT(fs_cn_read_class(true, 0, false), FS_CN_READ_FAILED);
    CHECK_EQ_INT(fs_cn_read_class(false, 0xC8804478u, false), FS_CN_READ_ABSENT);
    CHECK_EQ_INT(fs_cn_read_class(false, 0xC8804478u, true), FS_CN_READ_ABSENT);
    CHECK_EQ_INT(fs_cn_read_class(false, 0xC8A04478u, false), FS_CN_READ_FAILED);
    CHECK_EQ_INT(fs_cn_read_class(false, 0xC8804479u, false), FS_CN_READ_FAILED);
    CHECK_EQ_INT(fs_cn_read_class(false, 0xD8E06406u, false), FS_CN_READ_FAILED);
    CHECK_EQ_INT(fs_cn_read_class(false, 0, false), FS_CN_READ_FAILED); /* "failed" with a zero code is not absence */
    CHECK_EQ_INT(fs_cn_read_class(false, 0xFFFFFFFFu, false), FS_CN_READ_FAILED);
    CHECK_EQ_INT(FS_CN_RESULT_NOT_FOUND, 0xC8804478u);
}

/* ---- compare ---- */

static void test_compare(void)
{
    fs_cn_input in = base();
    CHECK_EQ_INT(fs_cn_compare(&in), FS_CN_DIFFERS);
    memcpy(in.ctr.hash, in.sd.hash, FS_SHA256_SIZE);
    CHECK_EQ_INT(fs_cn_compare(&in), FS_CN_SAME);
    in.ctr.read = FS_CN_READ_ABSENT;
    CHECK_EQ_INT(fs_cn_compare(&in), FS_CN_MISSING);
    in.ctr.read = FS_CN_READ_FAILED;
    CHECK_EQ_INT(fs_cn_compare(&in), FS_CN_UNREADABLE);
    in.sd.present = false;
    CHECK_EQ_INT(fs_cn_compare(&in), FS_CN_NO_SD);
    CHECK(strlen(fs_cn_cmp_label(FS_CN_SAME, FS_LANG_EN)) > 0);
    for (int c = 0; c <= FS_CN_NO_SD; c++) {
        CHECK(strcmp(fs_cn_cmp_label((fs_cn_cmp)c, FS_LANG_EN), fs_cn_cmp_label((fs_cn_cmp)c, FS_LANG_ES)) != 0);
    }
}

/* Y on the Firmware page: lit whenever CTRNAND is out of step with the SD, even when the copy is refused, so pressing it can
 * say why (the user saw "differs" on a real console with Y grey and no reason, 2026-12-10). Never lit when there is nothing to
 * sync or nothing on the SD. */
static void test_sync_button(void)
{
    CHECK(fs_cn_sync_button(FS_CN_DIFFERS));
    CHECK(fs_cn_sync_button(FS_CN_MISSING));
    CHECK(fs_cn_sync_button(FS_CN_UNREADABLE));
    CHECK(!fs_cn_sync_button(FS_CN_SAME));
    CHECK(!fs_cn_sync_button(FS_CN_NO_SD));
    /* the real console case: GodMode9 differs, the copy is refused (here: battery), Y is still lit */
    fs_cn_input in = base();
    in.batt = (fs_cn_battery){.percent = 5, .band = 1, .charging_known = true, .charger = false};
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_REFUSED);
    CHECK(fs_cn_sync_button(fs_cn_compare(&in)));
}

/* The wiring of Y and of the "nothing to copy" notice, kept pure so a test sees it (review of the 2026-12-10 fix). */
static fs_cn_state st(bool checked, fs_cn_comp comp, const char *dest, fs_cn_cmp cmp, fs_cn_action action, fs_cn_reason reason)
{
    fs_cn_state s = {checked, comp, dest, cmp, {action, reason, 0}};
    return s;
}

static void test_any_button(void)
{
    fs_cn_state s[2] = {st(true, FS_CN_LUMA, "/boot.firm", FS_CN_SAME, FS_CN_NOOP, FS_CN_R_NONE),
                        st(true, FS_CN_GM9, "/rw/luma/payloads/GodMode9.firm", FS_CN_SAME, FS_CN_NOOP, FS_CN_R_NONE)};
    CHECK(!fs_cn_any_button(s, 2));
    s[1].cmp = FS_CN_DIFFERS; /* the second file alone lights Y */
    s[1].dec.action = FS_CN_REFUSED;
    CHECK(fs_cn_any_button(s, 2));
    CHECK(!fs_cn_any_button(s, 1)); /* n is honoured */
    s[1].checked = false;           /* a file that was not checked (sync off) never lights Y */
    CHECK(!fs_cn_any_button(s, 2));
    CHECK(!fs_cn_any_button(s, 0));
}

static void test_explain(void)
{
    const char *bat = fs_cn_reason_message(FS_CN_R_BATTERY_LOW, FS_CN_GM9, FS_LANG_EN);
    char out[400], want[400];
    fs_cn_state s[2] = {st(true, FS_CN_LUMA, "/boot.firm", FS_CN_SAME, FS_CN_NOOP, FS_CN_R_NONE),
                        st(true, FS_CN_GM9, "/rw/luma/payloads/GodMode9.firm", FS_CN_DIFFERS, FS_CN_REFUSED, FS_CN_R_BATTERY_LOW)};
    /* every checked file, the real console case: Luma the same, GodMode9 refused -> an error notice with both lines */
    CHECK(fs_cn_explain(FS_LANG_EN, s, 2, false, out, sizeof(out)));
    snprintf(want, sizeof(want), "nand:/boot.firm: already the same as the SD nand:/rw/luma/payloads/GodMode9.firm: %s", bat);
    CHECK_EQ_STR(out, want);
    /* nothing refused: not an error */
    s[1] = st(true, FS_CN_GM9, "/rw/luma/payloads/GodMode9.firm", FS_CN_SAME, FS_CN_NOOP, FS_CN_R_NONE);
    CHECK(!fs_cn_explain(FS_LANG_EN, s, 2, false, out, sizeof(out)));
    CHECK_EQ_STR(out, "nand:/boot.firm: already the same as the SD nand:/rw/luma/payloads/GodMode9.firm: already the same as the SD");
    /* only the refused files that lit Y: Luma offered (written by the sync), GodMode9 refused -> only GodMode9's reason */
    s[0] = st(true, FS_CN_LUMA, "/boot.firm", FS_CN_DIFFERS, FS_CN_OFFER, FS_CN_R_NONE);
    s[1] = st(true, FS_CN_GM9, "/rw/luma/payloads/GodMode9.firm", FS_CN_MISSING, FS_CN_REFUSED, FS_CN_R_BATTERY_LOW);
    CHECK(fs_cn_explain(FS_LANG_EN, s, 2, true, out, sizeof(out)));
    snprintf(want, sizeof(want), "nand:/rw/luma/payloads/GodMode9.firm: %s", bat);
    CHECK_EQ_STR(out, want);
    /* a refusal that did not light Y (nothing on the SD) is not repeated after a sync */
    s[1] = st(true, FS_CN_GM9, "/rw/luma/payloads/GodMode9.firm", FS_CN_NO_SD, FS_CN_REFUSED, FS_CN_R_NO_SD_FILE);
    CHECK(!fs_cn_explain(FS_LANG_EN, s, 2, true, out, sizeof(out)));
    CHECK_EQ_STR(out, "");
    /* unchecked files are skipped; none at all -> empty, not an error */
    s[0].checked = false;
    s[1].checked = false;
    CHECK(!fs_cn_explain(FS_LANG_EN, s, 2, false, out, sizeof(out)));
    CHECK_EQ_STR(out, "");
    /* a short buffer: cut, always terminated (ASan sees any overrun); the flag still says a refusal was there */
    s[1] = st(true, FS_CN_GM9, "/rw/luma/payloads/GodMode9.firm", FS_CN_DIFFERS, FS_CN_REFUSED, FS_CN_R_BATTERY_LOW);
    char small[12];
    CHECK(fs_cn_explain(FS_LANG_EN, s, 2, false, small, sizeof(small)));
    CHECK_EQ_STR(small, "nand:/rw/lu");
    s[0] = st(true, FS_CN_LUMA, "/boot.firm", FS_CN_SAME, FS_CN_NOOP, FS_CN_R_NONE);
    CHECK(fs_cn_explain(FS_LANG_EN, s, 2, false, small, sizeof(small))); /* full before the refused file: flag still set */
    CHECK_EQ_STR(small, "nand:/boot.");
    CHECK(!fs_cn_explain(FS_LANG_EN, s, 2, false, small, 0)); /* cap 0: nothing written, nothing read */
    /* a cut never splits a UTF-8 character ("í" of "Batería" at bytes 43-44), and nothing is appended after a cut */
    s[0].checked = false;
    s[1] = st(true, FS_CN_GM9, "/rw/luma/payloads/GodMode9.firm", FS_CN_DIFFERS, FS_CN_REFUSED, FS_CN_R_BATTERY_LOW);
    fs_cn_state cut2[2] = {s[1], st(true, FS_CN_LUMA, "/boot.firm", FS_CN_SAME, FS_CN_NOOP, FS_CN_R_NONE)};
    char mid[45];
    CHECK(fs_cn_explain(FS_LANG_ES, cut2, 2, false, mid, sizeof(mid)));
    CHECK_EQ_STR(mid, "nand:/rw/luma/payloads/GodMode9.firm: Bater");
    /* 3- and 4-byte characters cut after 2 or 3 of their bytes go whole; one that ends exactly at the cut stays */
    fs_cn_state one[1] = {st(true, FS_CN_GM9, "/a\xE2\x82\xAC", FS_CN_DIFFERS, FS_CN_REFUSED, FS_CN_R_BATTERY_LOW)};
    char c10[10], c11[11];
    CHECK(fs_cn_explain(FS_LANG_EN, one, 1, false, c10, sizeof(c10)));
    CHECK_EQ_STR(c10, "nand:/a");
    CHECK(fs_cn_explain(FS_LANG_EN, one, 1, false, c11, sizeof(c11)));
    CHECK_EQ_STR(c11, "nand:/a\xE2\x82\xAC");
    one[0].dest = "/a\xF0\x9D\x84\x9E";
    CHECK(fs_cn_explain(FS_LANG_EN, one, 1, false, c11, sizeof(c11)));
    CHECK_EQ_STR(c11, "nand:/a");
    /* the buffer fills on an earlier file, a later one is refused: still an error */
    fs_cn_state three[3] = {st(true, FS_CN_LUMA, "/boot.firm", FS_CN_SAME, FS_CN_NOOP, FS_CN_R_NONE),
                            st(true, FS_CN_LUMA, "/boot.firm", FS_CN_SAME, FS_CN_NOOP, FS_CN_R_NONE),
                            st(true, FS_CN_GM9, "/rw/luma/payloads/GodMode9.firm", FS_CN_DIFFERS, FS_CN_REFUSED, FS_CN_R_BATTERY_LOW)};
    CHECK(fs_cn_explain(FS_LANG_EN, three, 3, false, small, sizeof(small)));
    CHECK_EQ_STR(small, "nand:/boot.");
}

/* ---- decision: one test per rule ---- */

static void test_offer_and_noop(void)
{
    fs_cn_input in = base();
    fs_cn_decision d = fs_cn_decide(&in);
    CHECK_EQ_INT(d.action, FS_CN_OFFER);
    CHECK_EQ_INT(d.force_mask, 0);

    /* same hash: no-op, even when the battery is flat or the space is unknown (nothing is written) */
    in = base();
    memcpy(in.ctr.hash, in.sd.hash, FS_SHA256_SIZE);
    in.batt.percent = 1;
    in.free_known = false;
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_NOOP);

    /* a missing CTRNAND file (read OK, absent) is offered */
    in = base();
    in.ctr.read = FS_CN_READ_ABSENT;
    in.ctr.size = 0;
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_OFFER);
}

static void test_read_only_first(void)
{
    fs_cn_input in = base();
    in.ctr.read = FS_CN_READ_FAILED;
    expect_refused(&in, FS_CN_R_CTR_UNREADABLE, "read failed");
    /* a failed read hides a stale hash that happens to be equal: still refused, not a no-op */
    memcpy(in.ctr.hash, in.sd.hash, FS_SHA256_SIZE);
    expect_refused(&in, FS_CN_R_CTR_UNREADABLE, "read failed, equal stale hash");
    in = base();
    to_gm9(&in);
    in.ctr.read = FS_CN_READ_FAILED;
    expect_refused(&in, FS_CN_R_CTR_UNREADABLE, "gm9 read failed");
}

static void test_luma_not_detected(void)
{
    fs_cn_input in = base();
    in.luma_running = false;
    expect_refused(&in, FS_CN_R_NO_LUMA, "no luma");
    to_gm9(&in);
    expect_refused(&in, FS_CN_R_NO_LUMA, "no luma, gm9");
    in = base();
    in.luma_running = false;
    in.ctr.read = FS_CN_READ_ABSENT;
    expect_refused(&in, FS_CN_R_NO_LUMA, "no luma, absent");
}

static void test_running_older(void)
{
    fs_cn_input in = base();
    in.running = (fs_version_t){13, 4, 0, 2};
    fs_cn_decision d = fs_cn_decide(&in);
    CHECK_EQ_INT(d.action, FS_CN_NEEDS_FORCE);
    CHECK_EQ_INT(d.force_mask, FS_CN_FORCE_RUNNING_OLDER);
    /* patch level counts */
    in = base();
    in.sd.version = (fs_version_t){13, 3, 2, 3};
    in.running = (fs_version_t){13, 3, 1, 3};
    CHECK_EQ_INT(fs_cn_decide(&in).force_mask, FS_CN_FORCE_RUNNING_OLDER);
    in.running = (fs_version_t){13, 3, 2, 3};
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_OFFER);
    /* the rule is Luma's: a GodMode9 payload does not wait for a Luma reboot */
    in = base();
    to_gm9(&in);
    in.sd.version = (fs_version_t){2, 2, 3, 3};
    in.running = (fs_version_t){13, 4, 0, 2};
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_OFFER);
}

static void test_running_newer_and_unknown(void)
{
    /* the SD file is not the one that booted: Luma came from CTRNAND, or the file changed after the boot */
    fs_cn_input in = base();
    in.running = (fs_version_t){13, 6, 0, 2};
    fs_cn_decision d = fs_cn_decide(&in);
    CHECK_EQ_INT(d.action, FS_CN_NEEDS_FORCE);
    CHECK_EQ_INT(d.force_mask, FS_CN_FORCE_RUNNING_NEWER);
    in.running = (fs_version_t){14, 0, 0, 2};
    CHECK_EQ_INT(fs_cn_decide(&in).force_mask, FS_CN_FORCE_RUNNING_NEWER);
    in.running = (fs_version_t){13, 5, 1, 3}; /* patch level counts */
    CHECK_EQ_INT(fs_cn_decide(&in).force_mask, FS_CN_FORCE_RUNNING_NEWER);
    /* a plain offer needs running == SD */
    in.running = in.sd.version;
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_OFFER);
    /* newer plus the opt-out file: both reasons */
    in.running = (fs_version_t){13, 6, 0, 2};
    in.optout = true;
    CHECK_EQ_INT(fs_cn_decide(&in).force_mask, FS_CN_FORCE_RUNNING_NEWER | FS_CN_FORCE_OPTOUT);

    /* a version that cannot be compared: never a plain offer */
    in = base();
    in.sd.version_known = false;
    d = fs_cn_decide(&in);
    CHECK_EQ_INT(d.action, FS_CN_NEEDS_FORCE);
    CHECK_EQ_INT(d.force_mask, FS_CN_FORCE_VERSION_UNKNOWN);
    in = base();
    in.running_valid = false;
    d = fs_cn_decide(&in);
    CHECK_EQ_INT(d.action, FS_CN_NEEDS_FORCE);
    CHECK_EQ_INT(d.force_mask, FS_CN_FORCE_VERSION_UNKNOWN);
    /* unknown excludes older/newer (nothing to compare) and keeps the opt-out reason */
    in.sd.version_known = false;
    in.optout = true;
    CHECK_EQ_INT(fs_cn_decide(&in).force_mask, FS_CN_FORCE_VERSION_UNKNOWN | FS_CN_FORCE_OPTOUT);
    /* a GodMode9 payload has no running-version rule at all */
    in = base();
    to_gm9(&in);
    in.sd.version_known = false;
    in.running_valid = false;
    in.running = (fs_version_t){99, 0, 0, 2};
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_OFFER);
}

static void test_bad_dest(void)
{
    fs_cn_input in = base();
    strcpy(in.dest, "/rw/luma/boot.firm"); /* not Luma's file */
    expect_refused(&in, FS_CN_R_BAD_DEST, "luma dest");
    strcpy(in.dest, "/boot.firm.bak");
    expect_refused(&in, FS_CN_R_BAD_DEST, "bak dest");
    in.dest[0] = '\0';
    expect_refused(&in, FS_CN_R_BAD_DEST, "empty dest");
    in = base();
    to_gm9(&in);
    strcpy(in.dest, "/boot.firm");
    expect_refused(&in, FS_CN_R_BAD_DEST, "gm9 dest");
    strcpy(in.dest, "/rw/luma/../boot.firm");
    expect_refused(&in, FS_CN_R_BAD_DEST, "gm9 traversal");
    /* a bad destination beats even a no-op */
    memcpy(in.ctr.hash, in.sd.hash, FS_SHA256_SIZE);
    expect_refused(&in, FS_CN_R_BAD_DEST, "bad dest, equal hash");
}

static void test_optout(void)
{
    fs_cn_input in = base();
    in.optout = true;
    fs_cn_decision d = fs_cn_decide(&in);
    CHECK_EQ_INT(d.action, FS_CN_NEEDS_FORCE);
    CHECK_EQ_INT(d.force_mask, FS_CN_FORCE_OPTOUT);
    /* both reasons together */
    in.running = (fs_version_t){13, 4, 0, 2};
    d = fs_cn_decide(&in);
    CHECK_EQ_INT(d.action, FS_CN_NEEDS_FORCE);
    CHECK_EQ_INT(d.force_mask, FS_CN_FORCE_OPTOUT | FS_CN_FORCE_RUNNING_OLDER);
    /* the opt-out file is about Luma's own CTRNAND copy */
    in = base();
    to_gm9(&in);
    in.optout = true;
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_OFFER);
    /* the opt-out does not make equal files differ */
    in = base();
    in.optout = true;
    memcpy(in.ctr.hash, in.sd.hash, FS_SHA256_SIZE);
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_NOOP);
}

static void test_never_forceable(void)
{
    /* each of these, even with the force reasons present, stays refused with force_mask 0 */
    fs_cn_input in = base();
    in.optout = true;
    in.running = (fs_version_t){13, 4, 0, 2};
    in.sd.firm = FS_FIRM_ERR_SECTION_HASH;
    expect_refused(&in, FS_CN_R_SD_NOT_FIRM, "bad section hash");
    in.sd.firm = FS_FIRM_ERR_BOOT9STRAP;
    expect_refused(&in, FS_CN_R_SD_NOT_FIRM, "boot9strap");
    in.sd.firm = FS_FIRM_ERR_MAGIC;
    expect_refused(&in, FS_CN_R_SD_NOT_FIRM, "magic");
    /* an invalid FIRM with the same hash as CTRNAND is still refused, not a no-op */
    memcpy(in.ctr.hash, in.sd.hash, FS_SHA256_SIZE);
    expect_refused(&in, FS_CN_R_SD_NOT_FIRM, "invalid, equal hash");

    in = base();
    in.optout = true;
    in.running = (fs_version_t){13, 4, 0, 2};
    in.sd.recognised = false;
    expect_refused(&in, FS_CN_R_NOT_RECOGNISED, "not luma");
    to_gm9(&in);
    expect_refused(&in, FS_CN_R_NOT_RECOGNISED, "not gm9");

    in = base();
    in.sd.present = false;
    expect_refused(&in, FS_CN_R_NO_SD_FILE, "no sd file");

    in = base();
    in.sync_enabled = false;
    expect_refused(&in, FS_CN_R_DISABLED, "switch off");
}

static void test_battery(void)
{
    fs_cn_input in = base();
    in.batt.percent = 19; /* below 20, no charger */
    expect_refused(&in, FS_CN_R_BATTERY_LOW, "19 %");
    in.batt.percent = 20; /* at the limit: allowed */
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_OFFER);
    in.batt.percent = 5;
    in.batt.charger = true; /* low but charging */
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_OFFER);
    /* the charger state unknown counts as no charger */
    in.batt.charging_known = false;
    expect_refused(&in, FS_CN_R_BATTERY_LOW, "low, charger unknown");
    /* MCU read failed: the PTM band must be >= 4 */
    in = base();
    in.batt = (fs_cn_battery){.percent = -1, .band = 4, .charging_known = true, .charger = false};
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_OFFER);
    in.batt.band = 3;
    expect_refused(&in, FS_CN_R_BATTERY_LOW, "band 3");
    in.batt.charger = true; /* the charger exempts here too */
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_OFFER);
    /* the band counts by its lower bound: 4 = 31-60 %, 5 = 61-100 % */
    in = base();
    in.batt = (fs_cn_battery){.percent = -1, .band = 4, .charging_known = true, .charger = false};
    in.min_battery_percent = 31;
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_OFFER);
    in.min_battery_percent = 32;
    expect_refused(&in, FS_CN_R_BATTERY_LOW, "band 4, min 32");
    in.min_battery_percent = 50;
    expect_refused(&in, FS_CN_R_BATTERY_LOW, "band 4, min 50");
    in.batt.band = 5;
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_OFFER);
    in.min_battery_percent = 61;
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_OFFER);
    in.min_battery_percent = 62;
    expect_refused(&in, FS_CN_R_BATTERY_LOW, "band 5, min 62");
    in.batt.charger = true; /* the charger exempts the level */
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_OFFER);
    in.batt.charging_known = false;
    expect_refused(&in, FS_CN_R_BATTERY_LOW, "band 5, min 62, charger unknown");
    in = base();
    in.batt = (fs_cn_battery){.percent = -1, .band = 3, .charging_known = true, .charger = false};
    in.min_battery_percent = 0; /* bands below 4 never pass on their own, whatever the minimum */
    expect_refused(&in, FS_CN_R_BATTERY_LOW, "band 3, min 0");
    in.batt.band = 0;
    expect_refused(&in, FS_CN_R_BATTERY_LOW, "band 0, min 0");
    /* nothing known at all: refused, charger or not */
    in.batt = (fs_cn_battery){.percent = -1, .band = -1, .charging_known = true, .charger = true};
    expect_refused(&in, FS_CN_R_BATTERY_UNKNOWN, "unknown, charger");
    in.batt.charger = false;
    expect_refused(&in, FS_CN_R_BATTERY_UNKNOWN, "unknown");
    /* out-of-range readings are not trusted */
    in.batt = (fs_cn_battery){.percent = 101, .band = -1, .charging_known = true, .charger = false};
    expect_refused(&in, FS_CN_R_BATTERY_UNKNOWN, "101 %");
    in.batt = (fs_cn_battery){.percent = -7, .band = -1, .charging_known = true, .charger = false};
    in.min_battery_percent = -100;
    expect_refused(&in, FS_CN_R_BATTERY_UNKNOWN, "-7 %");
    in.min_battery_percent = 20;
    in.batt = (fs_cn_battery){.percent = -1, .band = 6, .charging_known = true, .charger = false};
    expect_refused(&in, FS_CN_R_BATTERY_UNKNOWN, "band 6");
    /* a configured minimum of 0 never refuses a known reading */
    in = base();
    in.min_battery_percent = 0;
    in.batt.percent = 0;
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_OFFER);
    CHECK_EQ_INT(fs_cn_battery_check(&in.batt, 0), FS_CN_R_NONE);
}

static void test_space(void)
{
    fs_cn_input in = base();
    /* need = sd size + current CTRNAND size + 1 MiB */
    uint64_t need = in.sd.size + in.ctr.size + FS_CN_SPACE_MARGIN;
    in.free_bytes = need;
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_OFFER);
    in.free_bytes = need - 1;
    expect_refused(&in, FS_CN_R_SPACE_LOW, "one byte short");
    /* absent CTRNAND file: no backup to make */
    in.ctr.read = FS_CN_READ_ABSENT;
    in.free_bytes = in.sd.size + FS_CN_SPACE_MARGIN;
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_OFFER);
    in.free_bytes--;
    expect_refused(&in, FS_CN_R_SPACE_LOW, "absent, one byte short");
    in = base();
    in.free_known = false;
    expect_refused(&in, FS_CN_R_SPACE_UNKNOWN, "unknown");
    /* a huge size must not wrap around */
    in = base();
    in.sd.size = UINT64_MAX - 10;
    in.free_bytes = UINT64_MAX;
    expect_refused(&in, FS_CN_R_SPACE_LOW, "overflow");
}

static void test_precedence(void)
{
    /* the SD file's own faults come before everything about CTRNAND */
    fs_cn_input in = base();
    in.sd.firm = FS_FIRM_ERR_SIZE;
    in.ctr.read = FS_CN_READ_FAILED;
    in.luma_running = false;
    in.batt.percent = 1;
    expect_refused(&in, FS_CN_R_SD_NOT_FIRM, "sd first");
    /* unreadable before Luma-not-detected before battery before space */
    in = base();
    in.ctr.read = FS_CN_READ_FAILED;
    in.luma_running = false;
    expect_refused(&in, FS_CN_R_CTR_UNREADABLE, "read before luma");
    in = base();
    in.luma_running = false;
    in.batt.percent = 1;
    expect_refused(&in, FS_CN_R_NO_LUMA, "luma before battery");
    in = base();
    in.batt.percent = 1;
    in.free_known = false;
    expect_refused(&in, FS_CN_R_BATTERY_LOW, "battery before space");
    /* a refusal beats a force: low battery with the opt-out file */
    in = base();
    in.optout = true;
    in.batt.percent = 1;
    expect_refused(&in, FS_CN_R_BATTERY_LOW, "refusal beats force");
}

/* ---- write-time re-check ---- */

static void test_recheck(void)
{
    fs_cn_input planned = base();
    fs_cn_input now = planned;
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, false), FS_CN_RECHECK_OK);

    now = planned;
    now.ctr.hash[0] ^= 1; /* the CTRNAND file changed after the confirmation */
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, false), FS_CN_RECHECK_CTR_CHANGED);
    now = planned;
    now.ctr.size++;
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, false), FS_CN_RECHECK_CTR_CHANGED);
    now = planned;
    now.ctr.read = FS_CN_READ_ABSENT;
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, false), FS_CN_RECHECK_CTR_CHANGED);
    now = planned;
    now.ctr.read = FS_CN_READ_FAILED;
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, false), FS_CN_RECHECK_CTR_CHANGED);

    now = planned;
    now.sd.hash[3] ^= 1; /* the SD file changed */
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, false), FS_CN_RECHECK_SD_CHANGED);
    now = planned;
    now.sd.present = false;
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, false), FS_CN_RECHECK_SD_CHANGED);
    now = planned;
    now.sd.size++; /* same hash, another length: not the file that was confirmed */
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, false), FS_CN_RECHECK_SD_CHANGED);

    /* the component or the destination is not what was confirmed */
    now = planned;
    to_gm9(&now);
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, true), FS_CN_RECHECK_DEST_CHANGED);
    now = planned;
    now.comp = FS_CN_GM9; /* the component alone, same path */
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, true), FS_CN_RECHECK_DEST_CHANGED);
    now = planned;
    strcpy(now.dest, "/rw/luma/boot.firm"); /* same comp, another path (it would also fail the rules) */
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, true), FS_CN_RECHECK_DEST_CHANGED);
    fs_cn_input g1 = base(), g2;
    to_gm9(&g1);
    g2 = g1;
    strcpy(g2.dest, "/rw/luma/payloads/start_GodMode9.firm"); /* both legal for GodMode9, but not the same file */
    CHECK_EQ_INT(fs_cn_recheck(&g1, &g2, true), FS_CN_RECHECK_DEST_CHANGED);
    g2 = g1;
    CHECK_EQ_INT(fs_cn_recheck(&g1, &g2, true), FS_CN_RECHECK_OK);

    /* battery dropped, space shrank, Luma vanished: the decision now refuses */
    now = planned;
    now.batt.percent = 3;
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, false), FS_CN_RECHECK_NOT_ALLOWED);
    now = planned;
    now.free_bytes = 0;
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, false), FS_CN_RECHECK_NOT_ALLOWED);
    now = planned;
    now.luma_running = false;
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, false), FS_CN_RECHECK_NOT_ALLOWED);

    /* CTRNAND became equal meanwhile: nothing to write */
    now = planned;
    memcpy(now.ctr.hash, planned.sd.hash, FS_SHA256_SIZE);
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, false), FS_CN_RECHECK_CTR_CHANGED);

    /* a forced sync: allowed only with the second confirmation, and only for the reasons the user saw */
    planned = base();
    planned.running = (fs_version_t){13, 4, 0, 2};
    now = planned;
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, false), FS_CN_RECHECK_NOT_ALLOWED);
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, true), FS_CN_RECHECK_OK);
    now.optout = true; /* a new reason appeared */
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, true), FS_CN_RECHECK_NOT_ALLOWED);
    /* a forced confirmation never lifts a refusal */
    now = planned;
    now.batt.percent = 3;
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, true), FS_CN_RECHECK_NOT_ALLOWED);
    now = planned;
    now.sd.firm = FS_FIRM_ERR_BOOT9STRAP;
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, true), FS_CN_RECHECK_NOT_ALLOWED);
    /* a plan that was a refusal or a no-op can never be written */
    planned = base();
    planned.batt.percent = 3;
    now = planned;
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, true), FS_CN_RECHECK_NOT_ALLOWED);
    /* a plan that was refused stays unwritable even when the conditions recover meanwhile */
    now = planned;
    now.batt.percent = 80;
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, true), FS_CN_RECHECK_NOT_ALLOWED);
    planned = base();
    memcpy(planned.ctr.hash, planned.sd.hash, FS_SHA256_SIZE); /* a no-op plan */
    now = planned;
    now.ctr.hash[0] ^= 1;
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, false), FS_CN_RECHECK_NOT_ALLOWED);
    /* a force the user did not need is harmless */
    planned = base();
    now = planned;
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, true), FS_CN_RECHECK_OK);
    /* the SD file's hash changed to a valid, different file: still SD_CHANGED, not allowed */
    planned = base();
    now = planned;
    memset(now.sd.hash, 0x33, FS_SHA256_SIZE);
    CHECK_EQ_INT(fs_cn_recheck(&planned, &now, true), FS_CN_RECHECK_SD_CHANGED);
}

/* ---- messages: every one exists in both languages and differs ---- */

static void test_messages(void)
{
    for (int r = FS_CN_R_BAD_DEST; r <= FS_CN_R_SPACE_UNKNOWN; r++) {
        for (int c = 0; c < 2; c++) {
            const char *en = fs_cn_reason_message((fs_cn_reason)r, (fs_cn_comp)c, FS_LANG_EN);
            const char *es = fs_cn_reason_message((fs_cn_reason)r, (fs_cn_comp)c, FS_LANG_ES);
            CHECK(en && es && strlen(en) > 0 && strlen(es) > 0 && strcmp(en, es) != 0);
        }
    }
    char en[300], es[300];
    fs_version_t sd = {13, 5, 0, 2}, run = {13, 4, 0, 2}, run3 = {13, 3, 2, 3};
    fs_cn_force_message(FS_CN_FORCE_RUNNING_OLDER, &sd, &run, FS_LANG_EN, en, sizeof(en));
    fs_cn_force_message(FS_CN_FORCE_RUNNING_OLDER, &sd, &run, FS_LANG_ES, es, sizeof(es));
    CHECK(strstr(en, "Reboot and check that the new Luma boots") != NULL);
    CHECK(strstr(es, "Reinicia") != NULL);
    fs_cn_force_message(FS_CN_FORCE_RUNNING_NEWER, &sd, &run3, FS_LANG_EN, en, sizeof(en));
    fs_cn_force_message(FS_CN_FORCE_RUNNING_NEWER, &sd, &run3, FS_LANG_ES, es, sizeof(es));
    CHECK_EQ_STR(en, "The SD Luma (v13.5) is not the one running (v13.3.2): copying it would put an unproven Luma on CTRNAND.");
    CHECK(strstr(es, "v13.5") != NULL && strstr(es, "v13.3.2") != NULL && strstr(es, "sin probar") != NULL);
    fs_cn_force_message(FS_CN_FORCE_OPTOUT, &sd, &run, FS_LANG_EN, en, sizeof(en));
    fs_cn_force_message(FS_CN_FORCE_OPTOUT, &sd, &run, FS_LANG_ES, es, sizeof(es));
    CHECK(strstr(en, ".i_am_fine_with_outdated_luma_on_nand") != NULL);
    CHECK(strcmp(en, es) != 0);
    fs_cn_force_message(FS_CN_FORCE_VERSION_UNKNOWN, &sd, &run, FS_LANG_EN, en, sizeof(en));
    fs_cn_force_message(FS_CN_FORCE_VERSION_UNKNOWN, &sd, &run, FS_LANG_ES, es, sizeof(es));
    CHECK(strlen(en) > 20 && strcmp(en, es) != 0);
    /* a tiny buffer is cut, terminated */
    char tiny[8];
    fs_cn_force_message(FS_CN_FORCE_RUNNING_NEWER, &sd, &run3, FS_LANG_EN, tiny, sizeof(tiny));
    CHECK_EQ_INT(strlen(tiny), 7);
    /* the Spanish texts carry their accents (CP437 has them all but A I O U capitals) */
    CHECK(strstr(fs_cn_recheck_message(FS_CN_RECHECK_SD_CHANGED, FS_LANG_ES), "no se escribió nada") != NULL);
    CHECK(strstr(fs_cn_recheck_message(FS_CN_RECHECK_CTR_CHANGED, FS_LANG_ES), "no se escribió nada") != NULL);
    CHECK(strstr(fs_cn_recheck_message(FS_CN_RECHECK_DEST_CHANGED, FS_LANG_ES), "no se escribió nada") != NULL);
    CHECK(strstr(fs_cn_recheck_message(FS_CN_RECHECK_NOT_ALLOWED, FS_LANG_ES), "no se escribió nada") != NULL);
    CHECK(strstr(fs_cn_reason_message(FS_CN_R_BATTERY_LOW, FS_CN_LUMA, FS_LANG_ES), "Batería") != NULL);
    for (int r = FS_CN_RECHECK_SD_CHANGED; r <= FS_CN_RECHECK_DEST_CHANGED; r++) {
        CHECK(strcmp(fs_cn_recheck_message((fs_cn_recheck_result)r, FS_LANG_EN), fs_cn_recheck_message((fs_cn_recheck_result)r, FS_LANG_ES)) != 0);
    }
}

static void test_free_with_tmp_and_postcheck(void)
{
    /* the .tmp already uses `size` bytes: counted again by the decision, it would refuse a sync that fits */
    fs_cn_input in = base();
    in.sd.size = 1000;
    in.ctr.read = FS_CN_READ_OK;
    in.ctr.size = 900;
    uint64_t need = 1000 + 900 + FS_CN_SPACE_MARGIN;
    in.free_known = true;
    in.free_bytes = need - 1000 - 1; /* the free space after the .tmp was written, a byte short */
    CHECK_EQ_INT(fs_cn_decide(&in).reason, FS_CN_R_SPACE_LOW);
    in.free_bytes = fs_cn_free_with_tmp(in.free_bytes, in.sd.size);
    CHECK_EQ_INT(fs_cn_decide(&in).reason, FS_CN_R_SPACE_LOW); /* still a byte short */
    in.free_bytes = fs_cn_free_with_tmp(need - 1000, in.sd.size);
    CHECK(fs_cn_decide(&in).action != FS_CN_REFUSED); /* exactly enough once the .tmp is added back */
    in.free_bytes = need - 1000; /* without the add-back: refused (the bug this fixes) */
    CHECK_EQ_INT(fs_cn_decide(&in).reason, FS_CN_R_SPACE_LOW);
    CHECK(fs_cn_free_with_tmp(UINT64_MAX - 1, 5) == UINT64_MAX); /* saturates */
    CHECK(fs_cn_free_with_tmp(7, 5) == 12);

    CHECK_EQ_INT(fs_cn_postcheck(true, true, true), FS_CN_POST_OK);
    CHECK_EQ_INT(fs_cn_postcheck(true, true, false), FS_CN_POST_OK);
    CHECK_EQ_INT(fs_cn_postcheck(true, false, true), FS_CN_POST_RESTORE);
    CHECK_EQ_INT(fs_cn_postcheck(true, false, false), FS_CN_POST_REMOVE_NEW);
    CHECK_EQ_INT(fs_cn_postcheck(false, false, true), FS_CN_POST_UNKNOWN);
    CHECK_EQ_INT(fs_cn_postcheck(false, true, false), FS_CN_POST_UNKNOWN); /* a failed read never counts as equal */
}

/* Configurable CTRNAND paths: a custom payload name from config.ini is accepted, reaches the decision, the siblings and the
 * parent folder, and everything outside the whitelist is refused at load and again by fs_cn_dest_check. */
static void test_configured_ctrnand_paths(void)
{
    static const char *names[] = {"/rw/luma/payloads/GodMode9.firm", "/rw/luma/payloads/start_GodMode9.firm",
                                  "/rw/luma/payloads/x_GodMode9.firm", "/rw/luma/payloads/up.firm"};
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        char text[200];
        snprintf(text, sizeof(text), "[godmode9]\nctrnand_payload_path = %s\n", names[i]);
        fs_config_t c;
        fs_config_error_t e;
        CHECK(fs_config_parse(text, strlen(text), FS_LANG_EN, &c, &e));
        CHECK_EQ_STR(c.gm9.ctrnand_payload_path, names[i]);
        fs_cn_input in = base();
        in.comp = FS_CN_GM9;
        fs_cn_config_paths cp = fs_cn_paths_from_config(&c, FS_CN_GM9); /* what src/app_ctrnand.c reads */
        CHECK_EQ_STR(cp.dest, names[i]);
        CHECK_EQ_STR(cp.sd_src, "sdmc:/luma/payloads/GodMode9.firm");
        CHECK(cp.sync_enabled);
        snprintf(in.dest, sizeof(in.dest), "%s", cp.dest);
        in.ctr.read = FS_CN_READ_ABSENT;
        CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_OFFER);
        char sib[FS_PATH_MAX], dir[FS_PATH_MAX];
        CHECK(fs_cn_sibling(FS_CN_GM9, in.dest, FS_CN_TMP, sib, sizeof(sib)));
        char want[FS_PATH_MAX];
        snprintf(want, sizeof(want), "%s.tmp", names[i]);
        CHECK_EQ_STR(sib, want);
        CHECK(fs_cn_sibling(FS_CN_GM9, in.dest, FS_CN_BAK, sib, sizeof(sib)));
        snprintf(want, sizeof(want), "%s.bak", names[i]);
        CHECK_EQ_STR(sib, want);
        CHECK(fs_cn_parent_dir(FS_CN_GM9, in.dest, dir, sizeof(dir)));
        CHECK_EQ_STR(dir, "/rw/luma/payloads");
        /* the confirmed path must be the one written: another one is a changed destination */
        fs_cn_input other = in;
        snprintf(other.dest, sizeof(other.dest), "%s", names[(i + 1) % 4]);
        CHECK_EQ_INT(fs_cn_recheck(&in, &other, false), FS_CN_RECHECK_DEST_CHANGED);
    }
    /* refused at load and by the whitelist itself */
    static const char *bad_gm9[] = {"/boot.firm", "/rw/luma/payloads/GodMode9.bin", "/rw/other/GodMode9.firm", "/rw/luma/../boot.firm",
                                    "/rw/lumax/GodMode9.firm", "/title/00040138/GodMode9.firm"};
    for (size_t i = 0; i < sizeof(bad_gm9) / sizeof(bad_gm9[0]); i++) {
        char text[200];
        snprintf(text, sizeof(text), "[godmode9]\nctrnand_payload_path = %s\n", bad_gm9[i]);
        fs_config_t c;
        fs_config_error_t e;
        CHECK(!fs_config_parse(text, strlen(text), FS_LANG_EN, &c, &e));
        CHECK(fs_cn_dest_check(FS_CN_GM9, bad_gm9[i]) != FS_PATH_OK);
    }
    /* the Luma side: SD source and CTRNAND destination come from their own keys */
    fs_config_t c;
    fs_config_error_t e;
    const char *custom = "[luma]\nsd_path = sdmc:/backup/Luma.firm\nctrnand_sync = false\n";
    CHECK(fs_config_parse(custom, strlen(custom), FS_LANG_EN, &c, &e));
    fs_cn_config_paths lp = fs_cn_paths_from_config(&c, FS_CN_LUMA);
    CHECK_EQ_STR(lp.sd_src, "sdmc:/backup/Luma.firm");
    CHECK_EQ_STR(lp.dest, "/boot.firm");
    CHECK(!lp.sync_enabled);
    /* Luma's file can only be /boot.firm, whatever the config says */
    const char *moved = "[luma]\nctrnand_path = /rw/luma/boot.firm\n";
    CHECK(!fs_config_parse(moved, strlen(moved), FS_LANG_EN, &c, &e));
    CHECK(strstr(e.message, "/boot.firm") != NULL);
    CHECK(fs_cn_dest_check(FS_CN_LUMA, "/rw/luma/boot.firm") != FS_PATH_OK);
    /* a payload is never allowed at Luma's file, and Luma's name never under /rw/luma */
    CHECK(fs_cn_dest_check(FS_CN_GM9, "/boot.firm") != FS_PATH_OK);
}

/* fs_cn_paths_from_config, every field of both components, with the two sync flags different both ways round. */
static void test_paths_from_config_fields(void)
{
    for (int variant = 0; variant < 2; variant++) {
        bool l = variant == 0, g = !l;
        char text[500];
        snprintf(text, sizeof(text),
                 "[luma]\nsd_path = sdmc:/l.firm\nctrnand_sync = %s\n[godmode9]\nsd_payload_path = sdmc:/g.firm\n"
                 "ctrnand_payload_path = /rw/luma/payloads/g.firm\nctrnand_payload_sync = %s\n",
                 l ? "true" : "false", g ? "true" : "false");
        fs_config_t c;
        fs_config_error_t e;
        CHECK(fs_config_parse(text, strlen(text), FS_LANG_EN, &c, &e));
        fs_cn_config_paths lp = fs_cn_paths_from_config(&c, FS_CN_LUMA);
        fs_cn_config_paths gp = fs_cn_paths_from_config(&c, FS_CN_GM9);
        CHECK_EQ_STR(lp.sd_src, "sdmc:/l.firm");
        CHECK_EQ_STR(lp.dest, "/boot.firm");
        CHECK_EQ_INT(lp.sync_enabled, l);
        CHECK_EQ_STR(gp.sd_src, "sdmc:/g.firm");
        CHECK_EQ_STR(gp.dest, "/rw/luma/payloads/g.firm");
        CHECK_EQ_INT(gp.sync_enabled, g);
    }
}

int main(void)
{
    test_dest_check();
    test_sibling();
    test_parent_dir();
    test_read_class();
    test_compare();
    test_sync_button();
    test_any_button();
    test_explain();
    test_offer_and_noop();
    test_read_only_first();
    test_luma_not_detected();
    test_running_older();
    test_running_newer_and_unknown();
    test_bad_dest();
    test_optout();
    test_never_forceable();
    test_battery();
    test_space();
    test_precedence();
    test_recheck();
    test_messages();
    test_free_with_tmp_and_postcheck();
    test_configured_ctrnand_paths();
    test_paths_from_config_fields();
    return CHECK_DONE();
}
