#include <string.h>

#include "check.h"
#include "core/i18n.h"
#include "core/paths.h"

#define SD(p, want) check_one("sd", fs_path_check_sd(p), want, p)
#define NAND(p, want) check_one("ctrnand", fs_path_check_ctrnand(p), want, p)
#define REL(p, want) check_one("relative", fs_path_check_relative(p), want, p)

static void check_one(const char *kind, fs_path_result got, fs_path_result want, const char *path)
{
    if (got != want) {
        fprintf(stderr, "  %s \"%s\": expected %d, got %d\n", kind, path ? path : "(null)", (int)want,
                (int)got);
    }
    CHECK_EQ_INT(got, want);
}

static void test_sd(void)
{
    SD("sdmc:/boot.firm", FS_PATH_OK);
    SD("sdmc:/luma/payloads/x_GodMode9.firm", FS_PATH_OK);
    SD("sdmc:/gm9", FS_PATH_OK);
    SD("sdmc:/config/ssl/cacert.pem", FS_PATH_OK);

    SD(NULL, FS_PATH_EMPTY);
    SD("", FS_PATH_EMPTY);
    SD("/boot.firm", FS_PATH_NOT_SD);
    SD("SDMC:/boot.firm", FS_PATH_NOT_SD);
    SD("sdmc:boot.firm", FS_PATH_NOT_SD);
    SD("sdmc:", FS_PATH_NOT_SD);
    SD("sdmc:/", FS_PATH_NOT_FILE);
    SD("sdmc:/gm9/", FS_PATH_NOT_FILE);
    SD("sdmc://boot.firm", FS_PATH_TRAVERSAL);
    SD("sdmc:/luma//boot.firm", FS_PATH_TRAVERSAL);
    SD("sdmc:/luma/../boot.firm", FS_PATH_TRAVERSAL);
    SD("sdmc:/..", FS_PATH_TRAVERSAL);
    SD("sdmc:/./boot.firm", FS_PATH_TRAVERSAL);
    SD("sdmc:/a\\b", FS_PATH_BAD_CHAR);
    SD("sdmc:/a:b", FS_PATH_BAD_CHAR);
    SD("sdmc:/a\tb", FS_PATH_BAD_CHAR);
    SD("sdmc:/a\x7f", FS_PATH_BAD_CHAR);
    SD("sdmc:/..firm", FS_PATH_OK); /* a name that merely starts with dots is fine */
    SD("sdmc:/Nintendo 3DS/x", FS_PATH_OK); /* spaces are fine */
    SD("sdmc:/-", FS_PATH_OK);
    SD("sdmc:/a.", FS_PATH_BAD_CHAR); /* FAT drops a trailing dot: it would alias "sdmc:/a" */
    SD("sdmc:/.a", FS_PATH_OK);
    SD("sdmc:/-.", FS_PATH_BAD_CHAR);
    SD("sdmc:/.-", FS_PATH_OK);
    SD("sdmc:/x", FS_PATH_OK);

    /* FAT: names cannot hold " * < > ? | and lose trailing dots and spaces. */
    SD("sdmc:/boot.firm.", FS_PATH_BAD_CHAR);
    SD("sdmc:/boot.firm ", FS_PATH_BAD_CHAR);
    SD("sdmc:/dir./x", FS_PATH_BAD_CHAR);
    SD("sdmc:/dir /x", FS_PATH_BAD_CHAR);
    SD("sdmc:/a*b", FS_PATH_BAD_CHAR);
    SD("sdmc:/a?b", FS_PATH_BAD_CHAR);
    SD("sdmc:/a\"b", FS_PATH_BAD_CHAR);
    SD("sdmc:/a<b", FS_PATH_BAD_CHAR);
    SD("sdmc:/a>b", FS_PATH_BAD_CHAR);
    SD("sdmc:/a|b", FS_PATH_BAD_CHAR);
    SD("sdmc:/ a", FS_PATH_OK); /* a leading space is kept by FAT */

    char longp[FS_PATH_MAX + 1];
    memcpy(longp, "sdmc:/", 6);
    memset(longp + 6, 'a', FS_PATH_MAX - 6);
    longp[FS_PATH_MAX] = '\0'; /* strlen == FS_PATH_MAX: no room for the NUL */
    SD(longp, FS_PATH_TOO_LONG);
    longp[FS_PATH_MAX - 1] = '\0'; /* strlen == FS_PATH_MAX - 1: fits */
    SD(longp, FS_PATH_OK);
    memset(longp + 6, 'a', FS_PATH_MAX - 6);
    longp[6] = (char)0xC3; /* UTF-8 bytes count as length too (char is signed on x86) */
    longp[7] = (char)0xA9;
    longp[FS_PATH_MAX] = '\0';
    SD(longp, FS_PATH_TOO_LONG);
}

static void test_ctrnand(void)
{
    NAND("/boot.firm", FS_PATH_OK);
    NAND("/rw/luma/payloads/GodMode9.firm", FS_PATH_OK);
    NAND("/rw/luma/x.firm", FS_PATH_OK);

    NAND(NULL, FS_PATH_EMPTY);
    NAND("", FS_PATH_EMPTY);
    NAND("/boot.firm.bak", FS_PATH_NOT_CTRNAND_ALLOWED);
    NAND("/boot.firm/", FS_PATH_NOT_FILE);
    NAND("/rw/luma/", FS_PATH_NOT_FILE);
    NAND("/rw/luma", FS_PATH_NOT_CTRNAND_ALLOWED);
    NAND("/RW/luma/x.firm", FS_PATH_NOT_CTRNAND_ALLOWED);
    NAND("/Boot.firm", FS_PATH_NOT_CTRNAND_ALLOWED);
    NAND("/rw/luma/../sys/x", FS_PATH_TRAVERSAL);
    NAND("/rw/luma/./x.firm", FS_PATH_TRAVERSAL);
    NAND("/rw/luma//x.firm", FS_PATH_TRAVERSAL);
    NAND("/ro/sys/HWCAL0.dat", FS_PATH_NOT_CTRNAND_ALLOWED);
    NAND("/title/x", FS_PATH_NOT_CTRNAND_ALLOWED);
    NAND("/rw/sys/SecureInfo_A", FS_PATH_NOT_CTRNAND_ALLOWED);
    NAND("/rw/lumaX/x.firm", FS_PATH_NOT_CTRNAND_ALLOWED);
    NAND("rw/luma/x.firm", FS_PATH_NOT_CTRNAND_ALLOWED);
    NAND("1:/boot.firm", FS_PATH_NOT_CTRNAND_ALLOWED);
    NAND("nand:/boot.firm", FS_PATH_NOT_CTRNAND_ALLOWED);
    NAND("/rw/luma/a:b", FS_PATH_BAD_CHAR);
    NAND("/rw/luma/a\\b", FS_PATH_BAD_CHAR);
    NAND("/rw/luma/a\nb", FS_PATH_BAD_CHAR);
    NAND("//rw/luma/x.firm", FS_PATH_TRAVERSAL);
    NAND("//boot.firm", FS_PATH_TRAVERSAL);
    NAND(".//x", FS_PATH_NOT_CTRNAND_ALLOWED);
    NAND("/rw/luma/x.firm.", FS_PATH_BAD_CHAR);
    NAND("/boot.firm ", FS_PATH_BAD_CHAR);
    NAND("/rw/luma/a*.firm", FS_PATH_BAD_CHAR);
    NAND("/rw/luma/\xc3\xa9.firm", FS_PATH_BAD_CHAR); /* UTF-8 is fine on the SD, never on CTRNAND */
    NAND("/rw/luma/a\x80.firm", FS_PATH_BAD_CHAR);
    NAND("/rw/luma/a\xff.firm", FS_PATH_BAD_CHAR);
    NAND("/rw/luma/a\x7f.firm", FS_PATH_BAD_CHAR);
    NAND("/rw/luma/a\x01.firm", FS_PATH_BAD_CHAR);
    NAND("/rw/luma/x:y.firm", FS_PATH_BAD_CHAR);
    NAND("/rw/luma/a .firm", FS_PATH_OK); /* an inner space is a legal FAT name */
    NAND("/rw/luma/payloads /x.firm", FS_PATH_BAD_CHAR);
    NAND("/BOOT.FIRM", FS_PATH_NOT_CTRNAND_ALLOWED);
}

static void test_relative(void)
{
    REL("scripts/GM9Megascript.gm9", FS_PATH_OK);
    REL("languages/ja.frf", FS_PATH_OK);
    REL("scripts/\xe3\x82\xb2\xe3\x83\xbc\xe3\x83\xa0.gm9", FS_PATH_OK); /* scripts/ゲーム.gm9 */
    REL("README.md", FS_PATH_OK);
    REL("-x", FS_PATH_OK);
    REL("scripts/x.gm9.", FS_PATH_BAD_CHAR);
    REL("scripts /x.gm9", FS_PATH_BAD_CHAR);
    REL("a|b", FS_PATH_BAD_CHAR);
    REL(".hidden", FS_PATH_OK);
    REL("\xc3\xa9.gm9", FS_PATH_OK); /* é.gm9: a UTF-8 first byte is not "empty" */

    REL(NULL, FS_PATH_EMPTY);
    REL("", FS_PATH_EMPTY);
    REL("/etc/x", FS_PATH_TRAVERSAL);
    REL("../x", FS_PATH_TRAVERSAL);
    REL("a/../b", FS_PATH_TRAVERSAL);
    REL("a/..", FS_PATH_TRAVERSAL);
    REL("./a", FS_PATH_TRAVERSAL);
    REL("a//b", FS_PATH_TRAVERSAL);
    REL("a/", FS_PATH_NOT_FILE);
    REL("a\\b", FS_PATH_BAD_CHAR);
    REL("c:x", FS_PATH_BAD_CHAR);
    REL("a\x01", FS_PATH_BAD_CHAR);
}

static void test_suffix_and_messages(void)
{
    CHECK(fs_path_has_suffix("sdmc:/luma/payloads/GodMode9.firm", ".firm"));
    CHECK(fs_path_has_suffix("sdmc:/BOOT.FIRM", ".firm"));
    CHECK(!fs_path_has_suffix("sdmc:/boot.firm.bak", ".firm"));
    CHECK(!fs_path_has_suffix("irm", ".firm"));
    CHECK(fs_path_has_suffix(".firm", ".firm"));
    CHECK(!fs_path_has_suffix(NULL, ".firm"));
    CHECK(!fs_path_has_suffix("x.firm", NULL));
    CHECK(fs_path_has_suffix("sdmc:/x.A", ".a"));
    CHECK(fs_path_has_suffix("sdmc:/x.Z", ".z"));
    CHECK(!fs_path_has_suffix("sdmc:/xfirm", ".firm")); /* differs only in the first char */
    CHECK(!fs_path_has_suffix("sdmc:/a.firn", ".firm")); /* differs only in the last char, above */
    CHECK(!fs_path_has_suffix("sdmc:/a.firl", ".firm")); /* differs only in the last char, below */
    CHECK(!fs_path_has_suffix("x@", "`")); /* only A-Z are folded: '@' + 32 is '`' */

    /* Every result has its own message in each language, and none is the fallback. */
    for (int l = FS_LANG_EN; l <= FS_LANG_ES; l++) {
        const char *unknown = fs_path_result_message((fs_path_result)99, (fs_lang)l);
        CHECK(unknown != NULL && unknown[0] != '\0');
        for (int r = FS_PATH_OK; r <= FS_PATH_NOT_FILE; r++) {
            const char *m = fs_path_result_message((fs_path_result)r, (fs_lang)l);
            CHECK(m != NULL && m[0] != '\0');
            CHECK(strcmp(m, unknown) != 0);
            CHECK(strcmp(m, fs_path_result_message((fs_path_result)r, (fs_lang)(1 - l))) != 0); /* really translated */
            for (int q = FS_PATH_OK; q < r; q++) {
                CHECK(strcmp(m, fs_path_result_message((fs_path_result)q, (fs_lang)l)) != 0);
            }
        }
    }
    CHECK_EQ_STR(fs_path_result_message(FS_PATH_NOT_SD, FS_LANG_EN), "SD paths must start with sdmc:/");
    CHECK_EQ_STR(fs_path_result_message(FS_PATH_NOT_SD, FS_LANG_ES), "Las rutas de la SD tienen que empezar por sdmc:/");
}

static void test_same_inside(void)
{
    CHECK(fs_path_same("sdmc:/Boot.Firm", "sdmc:/boot.firm"));
    CHECK(!fs_path_same("sdmc:/boot.firm", "sdmc:/boot.firm2"));
    CHECK(!fs_path_same("sdmc:/boot.firm2", "sdmc:/boot.firm"));
    CHECK(fs_path_same("", ""));
    CHECK(fs_path_inside("sdmc:/3ds/FirmSync/tmp/x", "sdmc:/3ds/firmsync"));
    CHECK(!fs_path_inside("sdmc:/3ds/firmsync", "sdmc:/3ds/firmsync")); /* strictly inside */
    CHECK(!fs_path_inside("sdmc:/3ds/firmsync2/x", "sdmc:/3ds/firmsync")); /* a folder that only starts like it */
    CHECK(!fs_path_inside("sdmc:/3ds", "sdmc:/3ds/firmsync"));
    CHECK(!fs_path_inside("sdmc:/3dx/firmsync/x", "sdmc:/3ds/firmsync"));
}

int main(void)
{
    test_sd();
    test_ctrnand();
    test_relative();
    test_suffix_and_messages();
    test_same_inside();
    return CHECK_DONE();
}
