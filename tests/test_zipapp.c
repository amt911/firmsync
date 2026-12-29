/* core/zipapp.c: a zip's entry list -> what a zip app installs: the one CIA and the files mirrored onto the SD. */
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/zipapp.h"

#define F(name, size) {name, size, false}
#define D(name) {name, 0, true}

static fs_zipapp_list list;

/* Nimbus' cia.2.2.0.zip as v2.2.0 published it (names and sizes; the bytes are never needed here) */
static const fs_archive_entry NIMBUS[] = {
    D("3ds/"),
    D("3ds/nimbus/"),
    D("3ds/nimbus/update/"),
    F("3ds/nimbus/update/0004013000003802.ips", 1500),
    F("3ds/nimbus/update/000400300000BD02.ips", 900),
    F("3ds/nimbus/update/juxt-prod.pem", 1200),
    F("3ds/nimbus/update/nimbus.3gx", 752542),
    F("3ds/nimbus/update/update.txt", 0),
    D("cias/"),
    F("cias/nimbus.cia", 4000000),
};
#define NNIMBUS (sizeof(NIMBUS) / sizeof(NIMBUS[0]))

static void test_nimbus_cia_zip(void)
{
    CHECK_EQ_INT(fs_zipapp_list_build(NIMBUS, NNIMBUS, NULL, &list), FS_ZIPAPP_OK);
    CHECK_EQ_INT(list.cia_index, 9);
    CHECK_EQ_INT(list.nfiles, 5); /* directories and the CIA are not mirrored */
    CHECK_EQ_INT(list.file_index[0], 3);
    CHECK_EQ_STR(list.rel[0], "3ds/nimbus/update/0004013000003802.ips");
    CHECK_EQ_INT(list.file_index[3], 6);
    CHECK_EQ_STR(list.rel[3], "3ds/nimbus/update/nimbus.3gx");
    CHECK_EQ_STR(list.rel[4], "3ds/nimbus/update/update.txt"); /* an empty file is a file */
}

static void test_3dsx_zip_has_no_cia(void)
{
    const fs_archive_entry z[] = {F("3ds/nimbus.3dsx", 900000), F("3ds/nimbus/update/nimbus.3gx", 752542)};
    CHECK_EQ_INT(fs_zipapp_list_build(z, 2, NULL, &list), FS_ZIPAPP_OK);
    CHECK_EQ_INT(list.cia_index, -1);
    CHECK_EQ_INT(list.nfiles, 2);
    CHECK_EQ_STR(list.rel[0], "3ds/nimbus.3dsx"); /* a .3dsx is a mirrored file like any other */
}

static void test_cia_only_zip(void)
{
    const fs_archive_entry z[] = {F("Some.App.CIA", 100)}; /* any case */
    CHECK_EQ_INT(fs_zipapp_list_build(z, 1, NULL, &list), FS_ZIPAPP_OK);
    CHECK_EQ_INT(list.cia_index, 0);
    CHECK_EQ_INT(list.nfiles, 0);
}

static void test_two_cias_are_an_error_that_names_them(void)
{
    const fs_archive_entry z[] = {F("a/ftpd.cia", 10), F("readme.txt", 3), F("a/ftpd-classic.CIA", 10)};
    CHECK_EQ_INT(fs_zipapp_list_build(z, 3, NULL, &list), FS_ZIPAPP_MANY_CIAS);
    CHECK(strstr(list.detail, "a/ftpd.cia") != NULL);
    CHECK(strstr(list.detail, "a/ftpd-classic.CIA") != NULL);
    CHECK_EQ_INT(list.cia_index, -1);
    CHECK_EQ_INT(list.nfiles, 0); /* nothing is planned from a refused zip */
    /* a folder named like a CIA is not one */
    const fs_archive_entry ok[] = {D("old.cia/"), F("old.cia/readme.txt", 3), F("new.cia", 10)};
    CHECK_EQ_INT(fs_zipapp_list_build(ok, 3, NULL, &list), FS_ZIPAPP_OK);
    CHECK_EQ_INT(list.cia_index, 2);
    CHECK_EQ_INT(list.nfiles, 1);
}

static void test_cia_size_cap(void)
{
    const fs_archive_entry big[] = {F("a.cia", FS_ZIPAPP_MAX_CIA + 1)};
    CHECK_EQ_INT(fs_zipapp_list_build(big, 1, NULL, &list), FS_ZIPAPP_CIA_TOO_BIG);
    CHECK(strstr(list.detail, "a.cia") != NULL);
    const fs_archive_entry edge[] = {F("a.cia", FS_ZIPAPP_MAX_CIA)};
    CHECK_EQ_INT(fs_zipapp_list_build(edge, 1, NULL, &list), FS_ZIPAPP_OK);
}

static void test_unsafe_entries_are_refused_never_cleaned(void)
{
    const char *bad[] = {"../evil.txt", "a/../../evil.txt", "/abs.txt", "a/./b.txt", "a\\b.txt", "c:evil.txt", "sdmc:/x", "a//b.txt",
                         "a/b.txt.", "a/b ", "a/b*.txt", "a/b?.txt", ""};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        const fs_archive_entry z[] = {F("fine.txt", 1), F(bad[i], 1)};
        fs_zipapp_result r = fs_zipapp_list_build(z, 2, NULL, &list);
        if (r != FS_ZIPAPP_UNSAFE_ENTRY) {
            fprintf(stderr, "not refused: \"%s\"\n", bad[i]);
        }
        CHECK_EQ_INT(r, FS_ZIPAPP_UNSAFE_ENTRY);
        CHECK(strstr(list.detail, bad[i]) != NULL || bad[i][0] == '\0');
        CHECK_EQ_INT(list.nfiles, 0);
        CHECK_EQ_INT(list.cia_index, -1);
    }
    /* a directory entry is checked too, and so is the CIA's own name */
    const fs_archive_entry d[] = {D("../x/")};
    CHECK_EQ_INT(fs_zipapp_list_build(d, 1, NULL, &list), FS_ZIPAPP_UNSAFE_ENTRY);
    const fs_archive_entry c[] = {F("../x.cia", 5)};
    CHECK_EQ_INT(fs_zipapp_list_build(c, 1, NULL, &list), FS_ZIPAPP_UNSAFE_ENTRY);
    /* a file entry with a trailing slash is not a file */
    const fs_archive_entry s[] = {F("a/b/", 5)};
    CHECK_EQ_INT(fs_zipapp_list_build(s, 1, NULL, &list), FS_ZIPAPP_UNSAFE_ENTRY);
}

static void test_duplicates_and_clashes(void)
{
    const fs_archive_entry dup[] = {F("a/x.txt", 1), F("A/X.TXT", 1)}; /* FAT: one name */
    CHECK_EQ_INT(fs_zipapp_list_build(dup, 2, NULL, &list), FS_ZIPAPP_DUPLICATE);
    CHECK(strstr(list.detail, "A/X.TXT") != NULL);
    const fs_archive_entry clash[] = {F("a/x", 1), F("a/x/y.txt", 1)}; /* a file where a folder is needed */
    CHECK_EQ_INT(fs_zipapp_list_build(clash, 2, NULL, &list), FS_ZIPAPP_CLASH);
    const fs_archive_entry clash2[] = {F("A/x/y.txt", 1), F("a/X", 1)};
    CHECK_EQ_INT(fs_zipapp_list_build(clash2, 2, NULL, &list), FS_ZIPAPP_CLASH);
    const fs_archive_entry fine[] = {D("a/x/"), F("a/x/y.txt", 1), F("a/xy", 1)}; /* a longer name is not a folder */
    CHECK_EQ_INT(fs_zipapp_list_build(fine, 3, NULL, &list), FS_ZIPAPP_OK);
    const fs_archive_entry dirfile[] = {D("a/x/"), F("a/x", 1)}; /* a folder entry and a file of one name */
    CHECK_EQ_INT(fs_zipapp_list_build(dirfile, 2, NULL, &list), FS_ZIPAPP_DUPLICATE);
}

static void test_limits(void)
{
    /* 480 files fit, a 481st does not */
    static fs_archive_entry many[FS_ZIPAPP_MAX_FILES + 1];
    static char names[FS_ZIPAPP_MAX_FILES + 1][16];
    for (size_t i = 0; i <= FS_ZIPAPP_MAX_FILES; i++) {
        snprintf(names[i], sizeof(names[i]), "d/f%03zu", i);
        many[i] = (fs_archive_entry){names[i], 10, false};
    }
    CHECK_EQ_INT(fs_zipapp_list_build(many, FS_ZIPAPP_MAX_FILES, NULL, &list), FS_ZIPAPP_OK);
    CHECK_EQ_INT(list.nfiles, FS_ZIPAPP_MAX_FILES);
    CHECK_EQ_INT(fs_zipapp_list_build(many, FS_ZIPAPP_MAX_FILES + 1, NULL, &list), FS_ZIPAPP_TOO_MANY);
    /* the CIA is not one of the 480 */
    many[0] = (fs_archive_entry){"x.cia", 10, false};
    CHECK_EQ_INT(fs_zipapp_list_build(many, FS_ZIPAPP_MAX_FILES + 1, NULL, &list), FS_ZIPAPP_OK);
    /* 8 MiB per file, 32 MiB per app */
    const fs_archive_entry one[] = {F("a", FS_ZIPAPP_MAX_FILE_BYTES)};
    CHECK_EQ_INT(fs_zipapp_list_build(one, 1, NULL, &list), FS_ZIPAPP_OK);
    const fs_archive_entry over[] = {F("a", FS_ZIPAPP_MAX_FILE_BYTES + 1)};
    CHECK_EQ_INT(fs_zipapp_list_build(over, 1, NULL, &list), FS_ZIPAPP_TOO_BIG);
    CHECK(strstr(list.detail, "a") != NULL);
    const fs_archive_entry four[] = {F("a", FS_ZIPAPP_MAX_FILE_BYTES), F("b", FS_ZIPAPP_MAX_FILE_BYTES), F("c", FS_ZIPAPP_MAX_FILE_BYTES),
                                     F("d", FS_ZIPAPP_MAX_FILE_BYTES)};
    CHECK_EQ_INT(fs_zipapp_list_build(four, 4, NULL, &list), FS_ZIPAPP_OK); /* exactly 32 MiB */
    const fs_archive_entry five[] = {F("a", FS_ZIPAPP_MAX_FILE_BYTES), F("b", FS_ZIPAPP_MAX_FILE_BYTES), F("c", FS_ZIPAPP_MAX_FILE_BYTES),
                                     F("d", FS_ZIPAPP_MAX_FILE_BYTES), F("e", 1)};
    CHECK_EQ_INT(fs_zipapp_list_build(five, 5, NULL, &list), FS_ZIPAPP_TOO_BIG);
    /* the CIA does not count towards the 32 MiB of files */
    const fs_archive_entry withcia[] = {F("a", FS_ZIPAPP_MAX_FILE_BYTES), F("b", FS_ZIPAPP_MAX_FILE_BYTES), F("c", FS_ZIPAPP_MAX_FILE_BYTES),
                                        F("d", FS_ZIPAPP_MAX_FILE_BYTES), F("x.cia", FS_ZIPAPP_MAX_CIA)};
    CHECK_EQ_INT(fs_zipapp_list_build(withcia, 5, NULL, &list), FS_ZIPAPP_OK);
    CHECK_EQ_INT(FS_ZIPAPP_MAX_FILES, 480);
    CHECK_EQ_INT(FS_ZIPAPP_MAX_FILE_BYTES, 8388608);
    CHECK_EQ_INT(FS_ZIPAPP_MAX_BYTES, 33554432);
    /* more entries than a zip may list is the lister's refusal; here too */
    CHECK_EQ_INT(fs_zipapp_list_build(many, FS_ARCHIVE_MAX_ENTRIES + 1, NULL, &list), FS_ZIPAPP_TOO_MANY);
}

static void test_empty_and_dirs_only(void)
{
    CHECK_EQ_INT(fs_zipapp_list_build(NIMBUS, 0, NULL, &list), FS_ZIPAPP_NOTHING);
    const fs_archive_entry d[] = {D("a/"), D("a/b/")};
    CHECK_EQ_INT(fs_zipapp_list_build(d, 2, NULL, &list), FS_ZIPAPP_NOTHING);
}

static void test_messages(void)
{
    for (int r = FS_ZIPAPP_OK; r <= FS_ZIPAPP_NOTHING; r++) {
        const char *en = fs_zipapp_result_message((fs_zipapp_result)r, FS_LANG_EN), *es = fs_zipapp_result_message((fs_zipapp_result)r, FS_LANG_ES);
        CHECK(en != NULL && es != NULL && en[0] != '\0' && es[0] != '\0');
        if (r != FS_ZIPAPP_OK) {
            CHECK(strcmp(en, es) != 0);
        }
    }
    CHECK(strstr(fs_zipapp_result_message(FS_ZIPAPP_MANY_CIAS, FS_LANG_EN), "one .cia") != NULL);
}

/* ---- the bytes really inflated, whatever the header said ---- */

static void test_byte_budget(void)
{
    fs_byte_budget b;
    /* the header says 10 bytes: exactly 10 arrive */
    fs_budget_init(&b, 10, 100);
    CHECK(fs_budget_take(&b, 4));
    CHECK(fs_budget_take(&b, 6));
    CHECK(fs_budget_complete(&b));
    /* the header lies (10) and 11 bytes come out: refused at the 11th */
    fs_budget_init(&b, 10, 100);
    CHECK(fs_budget_take(&b, 10));
    CHECK(!fs_budget_take(&b, 1));
    CHECK(!fs_budget_complete(&b));
    /* fewer than the header said: not complete */
    fs_budget_init(&b, 10, 100);
    CHECK(fs_budget_take(&b, 9));
    CHECK(!fs_budget_complete(&b));
    /* the cap is under the header's size (a header that claims a lot): the cap wins */
    fs_budget_init(&b, 1000, 16);
    CHECK(fs_budget_take(&b, 16));
    CHECK(!fs_budget_take(&b, 1));
    /* one big block over the limit is refused whole, the count does not move */
    fs_budget_init(&b, 50, 50);
    CHECK(!fs_budget_take(&b, 51));
    CHECK(fs_budget_take(&b, 50));
    /* no overflow on a huge block */
    fs_budget_init(&b, UINT64_MAX, UINT64_MAX);
    CHECK(fs_budget_take(&b, 1));
    CHECK(fs_budget_take(&b, SIZE_MAX / 2)); /* a huge block does not wrap the count */
    b.total = UINT64_MAX - 1;
    b.over = false;
    CHECK(!fs_budget_take(&b, 2));
    fs_budget_init(&b, 0, 0);
    CHECK(fs_budget_complete(&b)); /* an empty entry */
    CHECK(!fs_budget_take(&b, 1));
}

/* ---- a destination another section already wrote ---- */

static void test_dest_owner(void)
{
    static fs_state_t st;
    uint8_t sha[FS_SHA256_SIZE] = {1};
    fs_state_init(&st);
    CHECK(fs_state_set_zip_file(&st, "Nimbus", "sdmc:/3ds/nimbus/a.bin", sha, "v1", ""));
    const char *owner = NULL;
    CHECK(!fs_zipapp_dest_taken(&st, "Nimbus", "sdmc:/3ds/nimbus/a.bin", &owner)); /* its own record */
    CHECK(!fs_zipapp_dest_taken(&st, "nimbus", "sdmc:/3ds/nimbus/a.bin", &owner)); /* names ignore case */
    CHECK(fs_zipapp_dest_taken(&st, "Other", "sdmc:/3ds/nimbus/a.bin", &owner));
    CHECK_EQ_STR(owner, "Nimbus");
    CHECK(fs_zipapp_dest_taken(&st, "Other", "sdmc:/3DS/NIMBUS/A.BIN", &owner)); /* FAT: no case */
    CHECK(!fs_zipapp_dest_taken(&st, "Other", "sdmc:/3ds/nimbus/b.bin", &owner)); /* no record */
    CHECK(!fs_zipapp_dest_taken(NULL, "Other", "sdmc:/3ds/nimbus/a.bin", &owner));
}

int main(void)
{
    test_nimbus_cia_zip();
    test_3dsx_zip_has_no_cia();
    test_cia_only_zip();
    test_two_cias_are_an_error_that_names_them();
    test_cia_size_cap();
    test_unsafe_entries_are_refused_never_cleaned();
    test_duplicates_and_clashes();
    test_limits();
    test_empty_and_dirs_only();
    test_messages();
    test_byte_budget();
    test_dest_owner();
    return CHECK_DONE();
}
