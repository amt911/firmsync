#include <string.h>

#include "check.h"
#include "core/udb_icons.h"

#define BASE "https://db.universal-team.net/unistore/"
#define N44 "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa" /* 44 characters; + ".t3x" = 48 */
#define PARSE(js, info) fs_udb_info_parse(FS_LANG_EN, (js), strlen(js), &(info), err, sizeof err)

static char err[200];

static void test_info(void)
{
    fs_udb_info in;
    const char *real = "{\"author\":\"x\",\"revision\":6953,\"title\":\"Universal-DB\",\"version\":3,"
                       "\"sheetURL\":[\"" BASE "universal-db-0.t3x\",\"" BASE "universal-db-1.t3x\"]}";
    CHECK(PARSE(real, in));
    CHECK_EQ_INT(in.revision, 6953);
    CHECK_EQ_INT(in.n, 2);
    CHECK_EQ_STR("universal-db-0.t3x", in.sheets[0].name);
    CHECK_EQ_STR("universal-db-1.t3x", in.sheets[1].name);

    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":[\"https://evil.example/unistore/a.t3x\"]}", in));
    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":[\"http://db.universal-team.net/unistore/a.t3x\"]}", in));
    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":[\"https://db.universal-team.net/other/a.t3x\"]}", in));
    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":[\"" BASE "a/b.t3x\"]}", in));
    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":[\"" BASE "..t3x\"]}", in));
    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":[\"" BASE "a..b.t3x\"]}", in));
    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":[\"" BASE "a.png\"]}", in));
    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":[\"" BASE "a b.t3x\"]}", in));
    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":[\"" BASE "a.t3x?x=1\"]}", in));
    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":[\"" BASE "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.t3x\"]}", in));
    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":[\"" BASE "a.t3x\",\"" BASE "b.t3x\",\"" BASE "c.t3x\",\"" BASE
                 "d.t3x\",\"" BASE "e.t3x\"]}", in));
    CHECK(PARSE("{\"revision\":1,\"sheetURL\":[\"" BASE "a.t3x\",\"" BASE "b.t3x\",\"" BASE "c.t3x\",\"" BASE
                "d.t3x\"]}", in));
    CHECK_EQ_INT(in.n, 4);
    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":[\"" BASE "a.t3x\",\"" BASE "a.t3x\"]}", in));
    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":[\"https://db.universal-team.net.evil/unistore/a.t3x\"]}", in));
    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":[\"HTTPS://DB.UNIVERSAL-TEAM.NET/unistore/a.t3x\"]}", in));
    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":[\"https://db.universal-team.net/unistore/../x.t3x\"]}", in));
    /* the name length boundary: 48 characters pass, 49 do not */
    CHECK(PARSE("{\"revision\":1,\"sheetURL\":[\"" BASE N44 ".t3x\"]}", in));
    CHECK_EQ_INT(strlen(in.sheets[0].name), 48);
    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":[\"" BASE N44 "a.t3x\"]}", in));
    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":[\"" BASE "a.t3\"]}", in));
    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":[\"" BASE "t3x\"]}", in));
    CHECK(!PARSE("{\"revision\":2147483648,\"sheetURL\":[\"" BASE "a.t3x\"]}", in));
    CHECK(PARSE("{\"revision\":2147483647,\"sheetURL\":[\"" BASE "a.t3x\"]}", in));
    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":[]}", in));
    /* messages in both languages */
    CHECK(!fs_udb_info_parse(FS_LANG_ES, "{\"revision\":1}", 14, &in, err, sizeof err));
    CHECK_EQ_STR(err, "sheetURL falta o no es una lista");
    CHECK(!PARSE("{\"revision\":1}", in));
    CHECK_EQ_STR(err, "sheetURL is missing or not an array");
    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":[5]}", in));
    CHECK(!PARSE("{\"sheetURL\":[\"" BASE "a.t3x\"]}", in));
    CHECK(!PARSE("{\"revision\":1.5,\"sheetURL\":[\"" BASE "a.t3x\"]}", in));
    CHECK(!PARSE("{\"revision\":\"7\",\"sheetURL\":[\"" BASE "a.t3x\"]}", in));
    CHECK(!PARSE("{\"revision\":-1,\"sheetURL\":[\"" BASE "a.t3x\"]}", in));
    CHECK(!PARSE("{\"revision\":1e30,\"sheetURL\":[\"" BASE "a.t3x\"]}", in));
    CHECK(!PARSE("{\"revision\":1,\"sheetURL\":\"" BASE "a.t3x\"}", in));
    CHECK(!PARSE("{\"revision\":1}", in));
    CHECK(!PARSE("[1]", in));
    CHECK(!PARSE("{not json", in));
    CHECK(!fs_udb_info_parse(FS_LANG_EN, NULL, 0, &in, err, sizeof err));
    CHECK(fs_udb_info_parse(FS_LANG_EN, real, strlen(real), &in, NULL, 0));
}

static fs_udb_sheets_rec sample(void)
{
    fs_udb_sheets_rec r;
    memset(&r, 0, sizeof r);
    r.revision = 6953;
    r.n = 2;
    strcpy(r.sheets[0].name, "universal-db-0.t3x");
    strcpy(r.sheets[1].name, "universal-db-1.t3x");
    for (int i = 0; i < 32; i++) {
        r.sheets[0].sha256[i] = (uint8_t)i;
        r.sheets[1].sha256[i] = (uint8_t)(255 - i);
    }
    r.sheets[0].size = 1048576;
    r.sheets[1].size = 70000;
    return r;
}

#define H64 "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f"
#define REC(sha, name, extra) \
    "{\"revision\":3,\"sheets\":[{\"name\":\"" name "\",\"sha256\":\"" sha "\",\"size\":10" extra "}]}"
#define READ(js, r) fs_udb_sheets_read(FS_LANG_EN, (js), strlen(js), &(r), err, sizeof err)

static void test_record(void)
{
    fs_udb_sheets_rec a = sample(), b;
    char buf[1024];
    int n = fs_udb_sheets_write(&a, buf, sizeof buf);
    CHECK(n > 0);
    CHECK_EQ_INT(n, (int)strlen(buf));
    CHECK(fs_udb_sheets_read(FS_LANG_EN, buf, (size_t)n, &b, err, sizeof err));
    CHECK_EQ_INT(b.revision, 6953);
    CHECK_EQ_INT(b.n, 2);
    CHECK_EQ_STR("universal-db-1.t3x", b.sheets[1].name);
    CHECK(memcmp(a.sheets[0].sha256, b.sheets[0].sha256, 32) == 0);
    CHECK(memcmp(a.sheets[1].sha256, b.sheets[1].sha256, 32) == 0);
    CHECK_EQ_INT((int)b.sheets[0].size, 1048576);
    CHECK_EQ_INT((int)b.sheets[1].size, 70000);
    CHECK(strstr(buf, "\"" H64 "\"") != NULL); /* hand-written hex of sheet 0 */
    CHECK_EQ_INT(fs_udb_sheets_write(&a, buf, (size_t)n), -1); /* no room for the NUL */
    CHECK(fs_udb_sheets_write(&a, buf, (size_t)n + 1) == n);
    CHECK_EQ_INT(fs_udb_sheets_write(&a, buf, 10), -1);
    CHECK_EQ_INT(fs_udb_sheets_write(&a, buf, 0), -1);

    /* write refuses a record that breaks the rules */
    fs_udb_sheets_rec bad = sample();
    bad.n = -1;
    CHECK_EQ_INT(fs_udb_sheets_write(&bad, buf, sizeof buf), -1);
    bad.n = FS_UDB_SHEETS_MAX + 1;
    CHECK_EQ_INT(fs_udb_sheets_write(&bad, buf, sizeof buf), -1);
    bad = sample();
    strcpy(bad.sheets[1].name, "a/b.t3x");
    CHECK_EQ_INT(fs_udb_sheets_write(&bad, buf, sizeof buf), -1);
    bad = sample();
    bad.sheets[0].size = FS_UDB_SHEET_BYTES_MAX + 1;
    CHECK_EQ_INT(fs_udb_sheets_write(&bad, buf, sizeof buf), -1);

    /* a maximal record fits FS_UDB_SHEETS_JSON_MAX */
    fs_udb_sheets_rec mx;
    memset(&mx, 0, sizeof mx);
    mx.revision = 2147483647;
    mx.n = FS_UDB_SHEETS_MAX;
    for (int i = 0; i < FS_UDB_SHEETS_MAX; i++) {
        memset(mx.sheets[i].name, 'a' + i, 44);
        strcpy(mx.sheets[i].name + 44, ".t3x");
        memset(mx.sheets[i].sha256, 0xf0 + i, 32);
        mx.sheets[i].size = FS_UDB_SHEET_BYTES_MAX;
    }
    char mbuf[FS_UDB_SHEETS_JSON_MAX];
    int mn = fs_udb_sheets_write(&mx, mbuf, sizeof mbuf);
    CHECK_EQ_INT(mn, 638);
    CHECK(fs_udb_sheets_read(FS_LANG_EN, mbuf, (size_t)mn, &b, err, sizeof err));
    CHECK_EQ_INT(b.n, 4);
    CHECK_EQ_INT(b.revision, 2147483647);
    CHECK_EQ_STR(b.sheets[3].name, mx.sheets[3].name);
    CHECK(memcmp(b.sheets[3].sha256, mx.sheets[3].sha256, 32) == 0);

    fs_udb_sheets_rec e;
    memset(&e, 0, sizeof e);
    e.revision = 0;
    n = fs_udb_sheets_write(&e, buf, sizeof buf);
    CHECK(n > 0 && READ(buf, b) && b.n == 0);

    CHECK(READ(REC(H64, "a.t3x", ""), b));
    CHECK_EQ_INT(b.revision, 3);
    CHECK_EQ_INT((int)b.sheets[0].size, 10);
    CHECK(!READ(REC(H64, "a.t3x", ",\"size\":11"), b));   /* repeated key */
    CHECK(!READ(REC(H64, "a.t3x", ",\"extra\":1"), b));   /* unknown key */
    CHECK(!READ(REC(H64, "a.t3x", ",\"name\":\"b.t3x\""), b));
    CHECK(!READ(REC("00", "a.t3x", ""), b));              /* SHA-256 of the wrong length */
    CHECK(!READ(REC(H64 "00", "a.t3x", ""), b));
    CHECK(!READ(REC(H64, "a/b.t3x", ""), b));
    CHECK(!READ(REC(H64, "..t3x", ""), b));
    CHECK(!READ(REC(H64, "a.png", ""), b));
    CHECK(!READ("{\"revision\":3,\"revision\":4,\"sheets\":[]}", b));
    CHECK(!READ("{\"revision\":3,\"sheets\":[],\"x\":1}", b));
    CHECK(!READ("{\"revision\":3}", b));
    CHECK(!READ("{\"sheets\":[]}", b));
    CHECK(!READ("{\"revision\":3,\"sheets\":{}}", b));
    CHECK(!READ("{\"revision\":3,\"sheets\":[5]}", b));
    CHECK(!READ("{\"revision\":3,\"sheets\":[{\"name\":\"a.t3x\",\"sha256\":\"" H64 "\"}]}", b)); /* no size */
    CHECK(!READ("{\"revision\":3,\"sheets\":[{\"sha256\":\"" H64 "\",\"size\":1}]}", b));         /* no name */
    CHECK(!READ("{\"revision\":3,\"sheets\":[{\"name\":\"a.t3x\",\"size\":1}]}", b));             /* no sha */
    CHECK(!READ("{\"revision\":3.5,\"sheets\":[]}", b));
    CHECK(!READ("{\"revision\":-3,\"sheets\":[]}", b));
    CHECK(!READ("{\"revision\":3,\"sheets\":[{\"name\":\"a.t3x\",\"sha256\":\"" H64 "\",\"size\":-1}]}", b));
    CHECK(!READ("{\"revision\":3,\"sheets\":[{\"name\":\"a.t3x\",\"sha256\":\"" H64 "\",\"size\":4194305}]}", b));
    CHECK(READ("{\"revision\":3,\"sheets\":[{\"name\":\"a.t3x\",\"sha256\":\"" H64 "\",\"size\":4194304}]}", b));
    CHECK(!READ("{\"revision\":3,\"sheets\":[{\"name\":\"a.t3x\",\"sha256\":\"" H64 "\",\"size\":1.5}]}", b));
    CHECK(!READ("{\"revision\":3,\"sheets\":[{\"name\":5,\"sha256\":\"" H64 "\",\"size\":1}]}", b));
    CHECK(!READ("{\"revision\":3,\"sheets\":[{\"name\":\"a.t3x\",\"sha256\":5,\"size\":1}]}", b));
    CHECK(!READ("{\"revision\":3,\"sheets\":[{\"name\":\"a.t3x\",\"sha256\":\"" H64 "\",\"size\":\"1\"}]}", b));
    CHECK(!READ(
        "{\"revision\":3,\"sheets\":[" 
        "{\"name\":\"a.t3x\",\"sha256\":\"" H64 "\",\"size\":1},{\"name\":\"b.t3x\",\"sha256\":\"" H64 "\",\"size\":1},"
        "{\"name\":\"c.t3x\",\"sha256\":\"" H64 "\",\"size\":1},{\"name\":\"d.t3x\",\"sha256\":\"" H64 "\",\"size\":1},"
        "{\"name\":\"e.t3x\",\"sha256\":\"" H64 "\",\"size\":1}]}", b));
    CHECK(!READ("{\"revision\":3,\"sheets\":[{\"name\":\"a.t3x\",\"sha256\":\"" H64 "\",\"size\":1},"
                "{\"name\":\"a.t3x\",\"sha256\":\"" H64 "\",\"size\":1}]}", b));
    CHECK(!READ(REC(H64, "a.t3x", "") " junk", b));      /* trailing text */
    CHECK(READ(REC(H64, "a.t3x", "") " \n", b));         /* trailing white space is fine */
    CHECK(READ(REC(H64, N44 ".t3x", ""), b));
    CHECK(!READ(REC(H64, N44 "a.t3x", ""), b));
    CHECK(!READ(REC(H64, "a.t3", ""), b));
    CHECK(!READ("{\"revision\":2147483648,\"sheets\":[]}", b));
    CHECK(!READ("{\"revision\":3,\"sheets\":[{\"name\":\"a.t3x\",\"name\":\"a.t3x\",\"sha256\":\"" H64 "\",\"size\":1}]}", b));
    CHECK(!READ("{\"revision\":3,\"sheets\":[{\"name\":\"a.t3x\",\"sha256\":\"" H64 "\",\"sha256\":\"" H64 "\",\"size\":1}]}", b));
    CHECK(!fs_udb_sheets_read(FS_LANG_ES, "[]", 2, &b, err, sizeof err));
    CHECK_EQ_STR(err, "no es un objeto JSON");
    CHECK(!READ("[]", b));
    CHECK_EQ_STR(err, "not a JSON object");
    CHECK(!READ("{bad", b));
    CHECK(!fs_udb_sheets_read(FS_LANG_EN, NULL, 0, &b, err, sizeof err));
}

static void test_current(void)
{
    fs_udb_sheets_rec have = sample();
    fs_udb_info latest;
    memset(&latest, 0, sizeof latest);
    latest.revision = 6953;
    latest.n = 2;
    strcpy(latest.sheets[0].name, "universal-db-0.t3x");
    strcpy(latest.sheets[1].name, "universal-db-1.t3x");
    CHECK(fs_udb_sheets_current(&have, &latest));
    latest.revision = 6954;
    CHECK(!fs_udb_sheets_current(&have, &latest));
    latest.revision = 6953;
    strcpy(latest.sheets[1].name, "universal-db-2.t3x");
    CHECK(!fs_udb_sheets_current(&have, &latest));
    strcpy(latest.sheets[1].name, "universal-db-1.t3x");
    latest.n = 1;
    CHECK(!fs_udb_sheets_current(&have, &latest));
    latest.n = 2;
    strcpy(latest.sheets[0].name, "universal-db-1.t3x");
    strcpy(latest.sheets[1].name, "universal-db-0.t3x");
    CHECK(!fs_udb_sheets_current(&have, &latest));
}

static void test_locate(void)
{
    const int counts[2] = {400, 65};
    int s = -9, i = -9;
    CHECK(fs_udb_icon_locate(0, counts, 2, &s, &i) && s == 0 && i == 0);
    CHECK(fs_udb_icon_locate(399, counts, 2, &s, &i) && s == 0 && i == 399);
    CHECK(fs_udb_icon_locate(400, counts, 2, &s, &i) && s == 1 && i == 0);
    CHECK(fs_udb_icon_locate(464, counts, 2, &s, &i) && s == 1 && i == 64);
    CHECK(!fs_udb_icon_locate(465, counts, 2, &s, &i));
    CHECK(!fs_udb_icon_locate(-1, counts, 2, &s, &i));
    CHECK(!fs_udb_icon_locate(0, counts, 0, &s, &i));
    const int zeros[2] = {0, 0};
    CHECK(!fs_udb_icon_locate(0, zeros, 2, &s, &i));
    const int negative[3] = {-5, 3, 2};
    CHECK(fs_udb_icon_locate(0, negative, 3, &s, &i) && s == 1 && i == 0);
    CHECK(!fs_udb_icon_locate(5, negative, 3, &s, &i));
    CHECK(!fs_udb_icon_locate(-2, counts, 2, &s, &i));
    CHECK(!fs_udb_icon_locate(0, NULL, 2, &s, &i));
    CHECK(fs_udb_icon_locate(5, counts, 2, &s, &i) && s == 0 && i == 5);
    const int with_empty[3] = {2, 0, 3};
    CHECK(fs_udb_icon_locate(2, with_empty, 3, &s, &i) && s == 2 && i == 0);
}

static void test_color(void)
{
    uint32_t c = 7;
    CHECK(fs_udb_parse_color("#2b7fff", &c) && c == 0x2b7fff);
    CHECK(fs_udb_parse_color("#2B7FFF", &c) && c == 0x2b7fff);
    CHECK(fs_udb_parse_color("#000000", &c) && c == 0);
    CHECK(fs_udb_parse_color("#ffffff", &c) && c == 0xffffff);
    c = 7;
    CHECK(!fs_udb_parse_color("2b7fff", &c));
    CHECK(!fs_udb_parse_color("#2b7ff", &c));
    CHECK(!fs_udb_parse_color("x2b7fff", &c)); /* seven characters, but no # */
    CHECK(!fs_udb_parse_color("#2b7fff0", &c));
    CHECK(!fs_udb_parse_color("#2b7fgg", &c));
    CHECK(!fs_udb_parse_color("#+b7fff", &c));
    CHECK(!fs_udb_parse_color("", &c));
    CHECK(!fs_udb_parse_color("#2b7fffx", &c));
    CHECK(!fs_udb_parse_color("#2b7fg0", &c));
    CHECK(!fs_udb_parse_color("#2b7f 0", &c));
    uint32_t c2 = 0;
    CHECK(fs_udb_parse_color("#0aF9fA", &c2) && c2 == 0x0af9fa);
    CHECK(!fs_udb_parse_color(NULL, &c));
    CHECK(c == 7);
}

int main(void)
{
    test_info();
    test_record();
    test_current();
    test_locate();
    test_color();
    return CHECK_DONE();
}
