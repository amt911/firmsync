/* The zip app's confirmation and the picker's texts (core/ui_view.c, core/ui_text.c): EN and ES, line by line. */
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/ui_text.h"
#include "core/ui_view.h"

static char title[48];
static char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];

static fs_ui_zip_confirm nimbus(void)
{
    static const uint8_t sha[FS_SHA256_SIZE] = {0xab, 0xcd, 0xef, 0x01, [28] = 0x12, 0x34, 0x56, 0x78};
    fs_ui_zip_confirm c;
    memset(&c, 0, sizeof(c));
    c.update = false;
    c.name = "Nimbus";
    c.tag = "2.2.0";
    c.site = "GitHub";
    c.integrity = FS_UI_INTEGRITY_SHA256;
    c.sha256 = sha;
    c.has_cia = true;
    c.title_id = 0x0004000000123400ull;
    c.title_version = 0x0401; /* 1.0.1 */
    c.cia_size = 3 * 1024 * 1024 + 300 * 1024;
    c.nwrite = 4;
    c.nreplace = 1;
    c.nconflict = 2;
    c.nidentical = 3;
    c.first_dest = "sdmc:/3ds/nimbus/update/nimbus.3gx";
    c.conflict_names[0] = "juxt-prod.pem";
    c.conflict_names[1] = "nimbus.3gx";
    c.nconflict_names = 2;
    return c;
}

static void test_en(void)
{
    fs_ui_zip_confirm c = nimbus();
    int n = fs_ui_build_zip_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(title, "Install Nimbus?");
    CHECK_EQ_INT(n, 6);
    CHECK_EQ_STR(lines[0], "Nimbus 2.2.0");
    CHECK_EQ_STR(lines[1], "CIA: title 0004000000123400, version 1.0.1; 3.2 MiB; contents match the TMD");
    CHECK_EQ_STR(lines[2], "Files: 10 (new: 4, replaced with .bak: 1, as .new: 2, identical: 3)");
    CHECK_EQ_STR(lines[3], "Into sdmc:/3ds/nimbus/update/nimbus.3gx and others; hashes in the log");
    CHECK_EQ_STR(lines[4], ".new: juxt-prod.pem, nimbus.3gx");
    CHECK_EQ_STR(lines[5], "zip: SHA-256 from GitHub: abcdef01…12345678");
}

static void test_es(void)
{
    fs_ui_zip_confirm c = nimbus();
    int n = fs_ui_build_zip_confirm(FS_LANG_ES, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(title, "¿Instalar Nimbus?");
    CHECK_EQ_INT(n, 6);
    CHECK_EQ_STR(lines[1], "CIA: título 0004000000123400, versión 1.0.1; 3.2 MiB; contenido acorde al TMD");
    CHECK_EQ_STR(lines[2], "Archivos: 10 (nuevos: 4, reemplazados con .bak: 1, como .new: 2, idénticos: 3)");
    CHECK_EQ_STR(lines[3], "En sdmc:/3ds/nimbus/update/nimbus.3gx y otros; hashes en el log");
    CHECK_EQ_STR(lines[4], ".new: juxt-prod.pem, nimbus.3gx");
    CHECK_EQ_STR(lines[5], "zip: SHA-256 de GitHub: abcdef01…12345678");
}

static void test_shapes(void)
{
    fs_ui_zip_confirm c = nimbus();
    /* an update, no conflicts, one file, no CIA, a note for an app FirmSync knows */
    c.update = true;
    c.has_cia = false;
    c.nwrite = 0;
    c.nreplace = 1;
    c.nconflict = 0;
    c.nidentical = 0;
    c.nconflict_names = 0;
    c.integrity = FS_UI_INTEGRITY_SIZE;
    c.note = "Needs the Plugin Loader on (Rosalina menu).";
    c.first_dest = "sdmc:/3ds/nimbus.3dsx";
    int n = fs_ui_build_zip_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(title, "Update Nimbus?");
    CHECK_EQ_INT(n, 5);
    CHECK_EQ_STR(lines[1], "Files: 1 (replaced with .bak: 1)");
    CHECK_EQ_STR(lines[2], "Into sdmc:/3ds/nimbus.3dsx; hashes in the log");
    CHECK_EQ_STR(lines[3], "zip: GitHub: size only, no checksum");
    CHECK_EQ_STR(lines[4], "Needs the Plugin Loader on (Rosalina menu).");
    /* a zip with a CIA and nothing else: no files line, no destination */
    memset(&c, 0, sizeof(c));
    c.name = "X";
    c.tag = "1";
    c.site = "GitHub";
    c.integrity = FS_UI_INTEGRITY_TLS;
    c.has_cia = true;
    c.title_id = 0x0004000000000001ull;
    c.title_version = 0;
    c.cia_size = 100;
    n = fs_ui_build_zip_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_INT(n, 3);
    CHECK_EQ_STR(lines[1], "CIA: title 0004000000000001, version 0.0.0; 0 KiB; contents match the TMD");
    CHECK_EQ_STR(lines[2], "zip: GitHub: no size or checksum, TLS only");
    /* nothing to write at all (everything identical, no CIA): a one-line statement */
    memset(&c, 0, sizeof(c));
    c.name = "X";
    c.tag = "1";
    c.site = "GitHub";
    c.integrity = FS_UI_INTEGRITY_TLS;
    c.nidentical = 5;
    n = fs_ui_build_zip_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK(n >= 2);
    CHECK_EQ_STR(lines[1], "Files: 5 (identical: 5)");
    /* no line ever exceeds its buffer, whatever is passed */
    c.first_dest = "sdmc:/aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    c.nwrite = 1;
    n = fs_ui_build_zip_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    for (int i = 0; i < n; i++) {
        CHECK(strlen(lines[i]) < FS_UI_CONFIRM_LINE_MAX);
    }
}

static void test_picker_texts(void)
{
    char buf[128];
    fs_ui_build_pick_title(FS_LANG_EN, "ftpd", buf, sizeof(buf));
    CHECK_EQ_STR(buf, "Which files of ftpd?");
    fs_ui_build_pick_title(FS_LANG_ES, "ftpd", buf, sizeof(buf));
    CHECK_EQ_STR(buf, "¿Qué archivos de ftpd?");
    fs_ui_build_pick_row(FS_LANG_EN, "ftpd-classic.cia", 1900544, true, true, buf, sizeof(buf));
    CHECK_EQ_STR(buf, "[x] ftpd-classic.cia  1.8 MiB");
    fs_ui_build_pick_row(FS_LANG_EN, "ftpd.3dsx", 300000, true, false, buf, sizeof(buf));
    CHECK_EQ_STR(buf, "[ ] ftpd.3dsx  292 KiB");
    fs_ui_build_pick_row(FS_LANG_EN, "x.zip", 0, false, false, buf, sizeof(buf));
    CHECK_EQ_STR(buf, "[ ] x.zip");
    fs_ui_build_pick_row(FS_LANG_ES, "x.zip", 0, false, true, buf, sizeof(buf));
    CHECK_EQ_STR(buf, "[x] x.zip");
    char small[10];
    fs_ui_build_pick_row(FS_LANG_EN, "a-very-long-name.cia", 5, true, true, small, sizeof(small));
    CHECK(strlen(small) < sizeof(small));
    fs_ui_build_pick_marked(FS_LANG_EN, 2, buf, sizeof(buf));
    CHECK_EQ_STR(buf, "2 marked");
    fs_ui_build_pick_marked(FS_LANG_ES, 0, buf, sizeof(buf));
    CHECK_EQ_STR(buf, "0 marcados");
    fs_ui_build_pick_marked(FS_LANG_EN, 1, buf, sizeof(buf));
    CHECK_EQ_STR(buf, "1 marked");
    fs_ui_build_pick_marked(FS_LANG_ES, 1, buf, sizeof(buf));
    CHECK_EQ_STR(buf, "1 marcado");
    fs_ui_build_pick_more(FS_LANG_EN, buf, sizeof(buf));
    CHECK(strstr(buf, "apps.ini") != NULL);
    fs_ui_build_pick_more(FS_LANG_ES, buf, sizeof(buf));
    CHECK(strstr(buf, "apps.ini") != NULL);
    /* fixed labels exist in both languages and fit 64 bytes */
    const int ids[] = {FS_STR_PICK_OK, FS_STR_PICK_HINT, FS_STR_PICK_BAR};
    for (size_t i = 0; i < sizeof(ids) / sizeof(ids[0]); i++) {
        const char *en = fs_ui_text(0, ids[i]), *es = fs_ui_text(1, ids[i]);
        CHECK(en[0] != '\0' && es[0] != '\0' && strlen(en) < 64 && strlen(es) < 64);
        CHECK(strcmp(en, es) != 0 || ids[i] == FS_STR_PICK_OK);
    }
}

int main(void)
{
    test_en();
    test_es();
    test_shapes();
    test_picker_texts();
    return CHECK_DONE();
}
