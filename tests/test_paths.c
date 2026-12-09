#include <string.h>

#include "check.h"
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

    char longp[FS_PATH_MAX + 1];
    memcpy(longp, "sdmc:/", 6);
    memset(longp + 6, 'a', FS_PATH_MAX - 6);
    longp[FS_PATH_MAX] = '\0'; /* strlen == FS_PATH_MAX: no room for the NUL */
    SD(longp, FS_PATH_TOO_LONG);
    longp[FS_PATH_MAX - 1] = '\0'; /* strlen == FS_PATH_MAX - 1: fits */
    SD(longp, FS_PATH_OK);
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
}

static void test_relative(void)
{
    REL("scripts/GM9Megascript.gm9", FS_PATH_OK);
    REL("languages/ja.frf", FS_PATH_OK);
    REL("scripts/\xe3\x82\xb2\xe3\x83\xbc\xe3\x83\xa0.gm9", FS_PATH_OK); /* scripts/ゲーム.gm9 */
    REL("README.md", FS_PATH_OK);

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

    for (int r = FS_PATH_OK; r <= FS_PATH_NOT_FILE; r++) {
        const char *m = fs_path_result_message((fs_path_result)r);
        CHECK(m != NULL && m[0] != '\0');
    }
    CHECK(strcmp(fs_path_result_message(FS_PATH_TRAVERSAL), fs_path_result_message(FS_PATH_NOT_SD)) != 0);
}

int main(void)
{
    test_sd();
    test_ctrnand();
    test_relative();
    test_suffix_and_messages();
    return CHECK_DONE();
}
