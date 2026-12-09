#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/i18n.h"
#include "core/release_plan.h"

/* Entries of the real Luma3DSv13.5.zip, in archive order (listed with Python's zipfile). */
static const fs_archive_entry LUMA_V13_5[] = {
    {"config/", 0u, true},
    {"config/ssl/", 0u, true},
    {"config/ssl/cacert.pem", 200116u, false},
    {"boot.3dsx", 390912u, false},
    {"boot.firm", 307712u, false},
};
/* Entries of the real GodMode9-v2.2.3-20260331144941.zip, in archive order (listed with Python's zipfile). */
static const fs_archive_entry GM9_V2_2_3[] = {
    {"GodMode9.firm", 726528u, false},
    {"GodMode9.firm.sha", 32u, false},
    {"GodMode9_dev.firm", 726528u, false},
    {"GodMode9_dev.firm.sha", 32u, false},
    {"README.md", 35030u, false},
    {"elf/", 0u, true},
    {"elf/arm11.elf", 90628u, false},
    {"elf/arm9_code.elf", 575864u, false},
    {"elf/arm9_data.elf", 268884u, false},
    {"gm9/", 0u, true},
    {"gm9/languages/", 0u, true},
    {"gm9/languages/de.trf", 30812u, false},
    {"gm9/languages/en.trf", 72u, false},
    {"gm9/languages/es.trf", 29416u, false},
    {"gm9/languages/fr.trf", 32724u, false},
    {"gm9/languages/id.trf", 25740u, false},
    {"gm9/languages/it.trf", 28708u, false},
    {"gm9/languages/ja-KANA.trf", 29436u, false},
    {"gm9/languages/ja.frf", 86412u, false},
    {"gm9/languages/ja.trf", 39200u, false},
    {"gm9/languages/ko.frf", 220656u, false},
    {"gm9/languages/ko.trf", 33648u, false},
    {"gm9/languages/nl.trf", 26568u, false},
    {"gm9/languages/no.trf", 28472u, false},
    {"gm9/languages/pl.trf", 28004u, false},
    {"gm9/languages/ro.trf", 26876u, false},
    {"gm9/languages/ru.trf", 30352u, false},
    {"gm9/languages/ry.frf", 86412u, false},
    {"gm9/languages/ry.trf", 8964u, false},
    {"gm9/languages/zh-CN.frf", 220656u, false},
    {"gm9/languages/zh-CN.trf", 25780u, false},
    {"gm9/languages/zh-TW.frf", 220656u, false},
    {"gm9/languages/zh-TW.trf", 25860u, false},
    {"gm9/scripts/", 0u, true},
    {"gm9/scripts/GM9Megascript.gm9", 61814u, false},
    {"gm9/scripts/NANDManager.gm9", 6629u, false},
    {"gm9/support/", 0u, true},
    {"gm9/support/decTitleKeys.bin.here", 0u, false},
    {"gm9/support/seeddb.bin.here", 0u, false},
    {"lua-doc.md", 46845u, false},
    {"ntrboot/", 0u, true},
    {"ntrboot/GodMode9_ntr.firm", 726528u, false},
    {"ntrboot/GodMode9_ntr.firm.sha", 32u, false},
    {"ntrboot/GodMode9_ntr_dev.firm", 726528u, false},
    {"ntrboot/GodMode9_ntr_dev.firm.sha", 32u, false},
    {"sample/", 0u, true},
    {"sample/HelloBranching.gm9", 7508u, false},
    {"sample/HelloScript.gm9", 15493u, false},
    {"sample/HelloScript.lua", 7476u, false},
    {"sample/HelloSpaghetti.gm9", 2851u, false},
};

#define N(a) (sizeof(a) / sizeof((a)[0]))

static fs_release_plan plan;
static char detail[128];

static fs_plan_result build(fs_component c, const fs_archive_entry *e, size_t n, bool b3dsx, bool cacert, bool gm9)
{
    fs_plan_options o = {b3dsx, cacert, gm9};
    memset(&plan, 0xEE, sizeof(plan));
    detail[0] = '\0';
    return fs_release_plan_build(c, e, n, &o, &plan, detail, sizeof(detail));
}

static const fs_plan_item *find(const char *path)
{
    for (size_t i = 0; i < plan.n; i++) {
        if (strcmp(plan.items[i].path, path) == 0) {
            return &plan.items[i];
        }
    }
    return NULL;
}

static void test_real_luma(void)
{
    CHECK_EQ_INT(build(FS_COMPONENT_LUMA, LUMA_V13_5, N(LUMA_V13_5), true, true, false), FS_PLAN_OK);
    CHECK_EQ_INT(plan.n, 3);
    const fs_plan_item *f = find("boot.firm");
    CHECK(f != NULL && f->kind == FS_KIND_FIRM && f->index == 4);
    f = find("boot.3dsx");
    CHECK(f != NULL && f->kind == FS_KIND_3DSX && f->index == 3);
    f = find("config/ssl/cacert.pem");
    CHECK(f != NULL && f->kind == FS_KIND_PEM && f->index == 2);

    CHECK_EQ_INT(build(FS_COMPONENT_LUMA, LUMA_V13_5, N(LUMA_V13_5), false, false, false), FS_PLAN_OK);
    CHECK_EQ_INT(plan.n, 1);
    CHECK(find("boot.firm") != NULL);
}

static void test_real_gm9(void)
{
    CHECK_EQ_INT(build(FS_COMPONENT_GM9, GM9_V2_2_3, N(GM9_V2_2_3), false, false, true), FS_PLAN_OK);
    CHECK_EQ_INT(plan.n, 2 + 26); /* GodMode9.firm, its .sha, and the 26 files under gm9/ (22 languages, 2 scripts, 2 support) */
    CHECK(find("GodMode9.firm") != NULL && find("GodMode9.firm")->kind == FS_KIND_FIRM);
    CHECK(find("GodMode9.firm.sha") != NULL && find("GodMode9.firm.sha")->kind == FS_KIND_SHA);
    CHECK(find("gm9/scripts/GM9Megascript.gm9") != NULL && find("gm9/scripts/GM9Megascript.gm9")->kind == FS_KIND_FILE);
    CHECK(find("gm9/support/seeddb.bin.here") != NULL); /* empty placeholder files are kept */
    CHECK(find("GodMode9_dev.firm") == NULL);           /* never the dev-unit build */
    CHECK(find("ntrboot/GodMode9_ntr.firm") == NULL);
    CHECK(find("gm9/") == NULL && find("gm9/scripts/") == NULL); /* no directories */
    CHECK(find("sample/HelloScript.gm9") == NULL && find("README.md") == NULL);

    CHECK_EQ_INT(build(FS_COMPONENT_GM9, GM9_V2_2_3, N(GM9_V2_2_3), false, false, false), FS_PLAN_OK);
    CHECK_EQ_INT(plan.n, 2);
}

static void expect(fs_component c, const fs_archive_entry *e, size_t n, fs_plan_result want, const char *needle)
{
    fs_plan_result got = build(c, e, n, true, true, true);
    CHECK_EQ_INT(got, want);
    if (needle != NULL && strstr(detail, needle) == NULL) {
        fprintf(stderr, "  detail \"%s\" lacks \"%s\"\n", detail, needle);
        CHECK(false);
    }
}

static void test_refusals(void)
{
    static const fs_archive_entry slip[] = {{"boot.firm", 10, false}, {"../../3ds/evil.3dsx", 10, false}};
    expect(FS_COMPONENT_LUMA, slip, N(slip), FS_PLAN_UNSAFE_ENTRY, "../../3ds/evil.3dsx");
    static const fs_archive_entry absolute[] = {{"boot.firm", 10, false}, {"/boot.firm", 10, false}};
    expect(FS_COMPONENT_LUMA, absolute, N(absolute), FS_PLAN_UNSAFE_ENTRY, "/boot.firm");
    static const fs_archive_entry backslash[] = {{"GodMode9.firm", 10, false}, {"gm9\\scripts\\x.gm9", 10, false}};
    expect(FS_COMPONENT_GM9, backslash, N(backslash), FS_PLAN_UNSAFE_ENTRY, "x.gm9");
    static const fs_archive_entry drive[] = {{"C:/x", 1, false}};
    expect(FS_COMPONENT_GM9, drive, N(drive), FS_PLAN_UNSAFE_ENTRY, "C:/x");
    static const fs_archive_entry dot_dir[] = {{"gm9/../", 0, true}};
    expect(FS_COMPONENT_GM9, dot_dir, N(dot_dir), FS_PLAN_UNSAFE_ENTRY, "gm9/../");

    static const fs_archive_entry dup[] = {{"boot.firm", 10, false}, {"boot.firm", 20, false}};
    expect(FS_COMPONENT_LUMA, dup, N(dup), FS_PLAN_DUPLICATE, "boot.firm");
    static const fs_archive_entry dup_case[] = {{"boot.firm", 10, false}, {"BOOT.FIRM", 20, false}};
    expect(FS_COMPONENT_LUMA, dup_case, N(dup_case), FS_PLAN_DUPLICATE, "BOOT.FIRM");
    static const fs_archive_entry dup_case_rev[] = {{"BOOT.FIRM", 10, false}, {"boot.firm", 20, false}};
    expect(FS_COMPONENT_LUMA, dup_case_rev, N(dup_case_rev), FS_PLAN_DUPLICATE, "boot.firm");

    static const fs_archive_entry big_file[] = {{"boot.firm", FS_ARCHIVE_MAX_FILE + 1, false}};
    expect(FS_COMPONENT_LUMA, big_file, N(big_file), FS_PLAN_TOO_BIG, "boot.firm");
    static const fs_archive_entry big_total[] = {
        {"boot.firm", 10, false}, {"a", FS_ARCHIVE_MAX_FILE, false}, {"b", FS_ARCHIVE_MAX_FILE, false}, {"c", 1, false}};
    expect(FS_COMPONENT_LUMA, big_total, N(big_total), FS_PLAN_TOO_BIG, NULL);

    static const fs_archive_entry no_firm[] = {{"boot.3dsx", 10, false}};
    expect(FS_COMPONENT_LUMA, no_firm, N(no_firm), FS_PLAN_MISSING, "boot.firm");
    static const fs_archive_entry no_sha[] = {{"GodMode9.firm", 10, false}, {"gm9/x", 1, false}};
    expect(FS_COMPONENT_GM9, no_sha, N(no_sha), FS_PLAN_MISSING, "GodMode9.firm.sha");
    static const fs_archive_entry no_gm9[] = {{"GodMode9.firm", 10, false}, {"GodMode9.firm.sha", 32, false}};
    expect(FS_COMPONENT_GM9, no_gm9, N(no_gm9), FS_PLAN_MISSING, "gm9/");
    /* boot.firm as a directory is not the file */
    static const fs_archive_entry dir_firm[] = {{"boot.firm/", 0, true}};
    expect(FS_COMPONENT_LUMA, dir_firm, N(dir_firm), FS_PLAN_MISSING, "boot.firm");
    /* wanted extras must be there too */
    static const fs_archive_entry no_extras[] = {{"boot.firm", 10, false}};
    expect(FS_COMPONENT_LUMA, no_extras, N(no_extras), FS_PLAN_MISSING, "boot.3dsx");

    /* Too many entries */
    fs_archive_entry *many = calloc(FS_ARCHIVE_MAX_ENTRIES + 1, sizeof(*many));
    CHECK(many != NULL);
    if (many) {
        for (size_t i = 0; i <= FS_ARCHIVE_MAX_ENTRIES; i++) {
            many[i] = (fs_archive_entry){"x", 1, false};
        }
        expect(FS_COMPONENT_LUMA, many, FS_ARCHIVE_MAX_ENTRIES + 1, FS_PLAN_TOO_MANY, NULL);
        free(many);
    }
    /* More kept files than the plan holds */
    static char names[FS_PLAN_MAX + 2][16];
    fs_archive_entry kept[FS_PLAN_MAX + 3];
    kept[0] = (fs_archive_entry){"GodMode9.firm", 10, false};
    kept[1] = (fs_archive_entry){"GodMode9.firm.sha", 32, false};
    for (size_t i = 0; i < FS_PLAN_MAX + 1; i++) {
        snprintf(names[i], sizeof(names[i]), "gm9/f%zu", i);
        kept[i + 2] = (fs_archive_entry){names[i], 1, false};
    }
    expect(FS_COMPONENT_GM9, kept, FS_PLAN_MAX + 3, FS_PLAN_TOO_MANY, NULL);
}

static void test_messages(void)
{
    for (int l = FS_LANG_EN; l <= FS_LANG_ES; l++) {
        const char *unknown = fs_plan_result_message((fs_plan_result)99, (fs_lang)l);
        CHECK(unknown != NULL && unknown[0] != '\0');
        for (int r = FS_PLAN_OK; r <= FS_PLAN_MISSING; r++) {
            const char *m = fs_plan_result_message((fs_plan_result)r, (fs_lang)l);
            CHECK(m != NULL && m[0] != '\0');
            CHECK(strcmp(m, unknown) != 0);
            CHECK(strcmp(m, fs_plan_result_message((fs_plan_result)r, (fs_lang)(1 - l))) != 0); /* really translated */
            for (int q = FS_PLAN_OK; q < r; q++) {
                CHECK(strcmp(m, fs_plan_result_message((fs_plan_result)q, (fs_lang)l)) != 0);
            }
        }
    }
    CHECK_EQ_STR(fs_plan_result_message(FS_PLAN_UNSAFE_ENTRY, FS_LANG_EN),
                 "The downloaded archive contains a dangerous path: it is discarded entirely.");
}

int main(void)
{
    test_real_luma();
    test_real_gm9();
    test_refusals();
    test_messages();
    return CHECK_DONE();
}
