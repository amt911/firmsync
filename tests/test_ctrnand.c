#include <string.h>

#include "check.h"
#include "core/ctrnand.h"

#define MB (1024ull * 1024ull)

/* A scenario in which a Luma sync is offered; every test changes one thing. */
static fs_cn_input base(void)
{
    fs_cn_input in;
    memset(&in, 0, sizeof(in));
    in.comp = FS_CN_LUMA;
    in.sync_enabled = true;
    in.sd.present = true;
    memset(in.sd.hash, 0x11, FS_SHA256_SIZE);
    in.sd.size = 300 * 1024;
    in.sd.firm = FS_FIRM_OK;
    in.sd.recognised = true;
    in.sd.version = (fs_version_t){13, 5, 0, 2};
    in.ctr.read = FS_CN_READ_OK;
    memset(in.ctr.hash, 0x22, FS_SHA256_SIZE);
    in.ctr.size = 290 * 1024;
    in.luma_running = true;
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

    /* running newer than the SD file: fine */
    in = base();
    in.running = (fs_version_t){13, 6, 0, 2};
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
    in.comp = FS_CN_GM9;
    in.ctr.read = FS_CN_READ_FAILED;
    expect_refused(&in, FS_CN_R_CTR_UNREADABLE, "gm9 read failed");
}

static void test_luma_not_detected(void)
{
    fs_cn_input in = base();
    in.luma_running = false;
    expect_refused(&in, FS_CN_R_NO_LUMA, "no luma");
    in.comp = FS_CN_GM9;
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
    in.comp = FS_CN_GM9;
    in.sd.version = (fs_version_t){2, 2, 3, 3};
    in.running = (fs_version_t){13, 4, 0, 2};
    CHECK_EQ_INT(fs_cn_decide(&in).action, FS_CN_OFFER);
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
    in.comp = FS_CN_GM9;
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
    in.comp = FS_CN_GM9;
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
    /* nothing known at all: refused, charger or not */
    in.batt = (fs_cn_battery){.percent = -1, .band = -1, .charging_known = true, .charger = true};
    expect_refused(&in, FS_CN_R_BATTERY_UNKNOWN, "unknown, charger");
    in.batt.charger = false;
    expect_refused(&in, FS_CN_R_BATTERY_UNKNOWN, "unknown");
    /* out-of-range readings are not trusted */
    in.batt = (fs_cn_battery){.percent = 101, .band = -1, .charging_known = true, .charger = false};
    expect_refused(&in, FS_CN_R_BATTERY_UNKNOWN, "101 %");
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
    for (int r = FS_CN_R_DISABLED; r <= FS_CN_R_SPACE_UNKNOWN; r++) {
        for (int c = 0; c < 2; c++) {
            const char *en = fs_cn_reason_message((fs_cn_reason)r, (fs_cn_comp)c, FS_LANG_EN);
            const char *es = fs_cn_reason_message((fs_cn_reason)r, (fs_cn_comp)c, FS_LANG_ES);
            CHECK(en && es && strlen(en) > 0 && strlen(es) > 0 && strcmp(en, es) != 0);
        }
    }
    CHECK(strstr(fs_cn_force_message(FS_CN_FORCE_RUNNING_OLDER, FS_LANG_EN), "Reboot and check that the new Luma boots") != NULL);
    CHECK(strstr(fs_cn_force_message(FS_CN_FORCE_RUNNING_OLDER, FS_LANG_ES), "Reinicia") != NULL);
    CHECK(strstr(fs_cn_force_message(FS_CN_FORCE_OPTOUT, FS_LANG_EN), ".i_am_fine_with_outdated_luma_on_nand") != NULL);
    CHECK(strcmp(fs_cn_force_message(FS_CN_FORCE_OPTOUT, FS_LANG_EN), fs_cn_force_message(FS_CN_FORCE_OPTOUT, FS_LANG_ES)) != 0);
    for (int r = FS_CN_RECHECK_SD_CHANGED; r <= FS_CN_RECHECK_NOT_ALLOWED; r++) {
        CHECK(strcmp(fs_cn_recheck_message((fs_cn_recheck_result)r, FS_LANG_EN), fs_cn_recheck_message((fs_cn_recheck_result)r, FS_LANG_ES)) != 0);
    }
}

int main(void)
{
    test_dest_check();
    test_sibling();
    test_compare();
    test_offer_and_noop();
    test_read_only_first();
    test_luma_not_detected();
    test_running_older();
    test_optout();
    test_never_forceable();
    test_battery();
    test_space();
    test_precedence();
    test_recheck();
    test_messages();
    return CHECK_DONE();
}
