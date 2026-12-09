#include <string.h>

#include "check.h"
#include "core/i18n.h"
#include "core/ratelimit.h"

static void check_date(const char *s, bool ok, int64_t expected)
{
    int64_t e = -12345;
    bool got = fs_http_parse_date(s, &e);
    if (got != ok) {
        fprintf(stderr, "  date \"%s\": expected %s\n", s, ok ? "ok" : "rejected");
    }
    CHECK_EQ_INT(got, ok);
    if (ok && got) {
        CHECK_EQ_INT(e, expected);
    }
}

static void test_dates(void)
{
    /* Expected values from `date -u -d ... +%s`. */
    check_date("Thu, 01 Jan 1970 00:00:00 GMT", true, 0);
    check_date("Wed, 09 Dec 2026 10:43:46 GMT", true, 1796813026);
    check_date("Tue, 29 Feb 2028 12:00:00 GMT", true, 1835438400);
    check_date("Wed, 01 Mar 2000 00:00:59 GMT", true, 951868859);
    check_date("Thu, 31 Dec 2099 23:59:59 GMT", true, 4102444799);
    check_date("Wed, 09 Dec 2026 10:43:46 UTC", false, 0);
    check_date("Wed, 09 Foo 2026 10:43:46 GMT", false, 0);
    check_date("Wed, 32 Dec 2026 10:43:46 GMT", false, 0);
    check_date("Wed, 00 Dec 2026 10:43:46 GMT", false, 0);
    check_date("Wed, 30 Feb 2026 10:43:46 GMT", false, 0);
    check_date("Wed, 29 Feb 2026 10:43:46 GMT", false, 0); /* 2026 is not a leap year */
    check_date("Wed, 09 Dec 2026 24:00:00 GMT", false, 0);
    check_date("Wed, 09 Dec 2026 10:60:00 GMT", false, 0);
    check_date("Wed, 09 Dec 1969 10:43:46 GMT", false, 0);
    check_date("Wed, 09 Dec 2026 10:43:46 GMTX", false, 0);
    check_date("09 Dec 2026 10:43:46 GMT", false, 0);
    check_date("", false, 0);
    int64_t e;
    CHECK(!fs_http_parse_date(NULL, &e));
}

static void test_headers(void)
{
    static const char block[] =
        "HTTP/2 403\r\n"
        "date: Wed, 09 Dec 2026 10:43:46 GMT\r\n"
        "X-RateLimit-Remaining:   0  \r\n"
        "x-ratelimit-reset: 1796814431\r\n"
        "x-ratelimit-resource: core\r\n\r\n";
    char v[64];
    CHECK(fs_http_header(block, "X-RateLimit-Reset", v, sizeof(v)));
    CHECK_EQ_STR(v, "1796814431");
    CHECK(fs_http_header(block, "x-ratelimit-remaining", v, sizeof(v)));
    CHECK_EQ_STR(v, "0");
    CHECK(fs_http_header(block, "Date", v, sizeof(v)));
    CHECK_EQ_STR(v, "Wed, 09 Dec 2026 10:43:46 GMT");
    CHECK(!fs_http_header(block, "X-RateLimit", v, sizeof(v)));         /* prefix only */
    CHECK(!fs_http_header(block, "resource", v, sizeof(v)));            /* suffix only */
    CHECK(!fs_http_header(block, "x-ratelimit-reset", v, 5));            /* too long */
    CHECK(!fs_http_header("", "date", v, sizeof(v)));
    CHECK(fs_http_header("Date: x\n", "date", v, sizeof(v)));            /* bare LF */
    CHECK_EQ_STR(v, "x");
}

static void test_wait_and_message(void)
{
    CHECK_EQ_INT(fs_rate_limit_wait(1796814431, 1796813026), 1405);
    CHECK_EQ_INT(fs_rate_limit_wait(100, 200), 0);

    char m[160];
    fs_rate_limit_message(1405, 11, 50, FS_LANG_ES, m, sizeof(m)); /* 1405 s -> 24 min (rounded up) */
    CHECK_EQ_STR(m, "Límite de consultas a GitHub alcanzado. Vuelve a intentarlo en 24 min (hacia las 12:14).");
    fs_rate_limit_message(1405, -1, -1, FS_LANG_ES, m, sizeof(m));
    CHECK_EQ_STR(m, "Límite de consultas a GitHub alcanzado. Vuelve a intentarlo en 24 min.");
    fs_rate_limit_message(30, 11, 50, FS_LANG_ES, m, sizeof(m));
    CHECK_EQ_STR(m, "Límite de consultas a GitHub alcanzado. Vuelve a intentarlo en menos de un minuto.");
    fs_rate_limit_message(60, 23, 59, FS_LANG_ES, m, sizeof(m)); /* exactly one minute, crossing midnight */
    CHECK_EQ_STR(m, "Límite de consultas a GitHub alcanzado. Vuelve a intentarlo en 1 min (hacia las 00:00).");
    fs_rate_limit_message(3600, 9, 5, FS_LANG_ES, m, sizeof(m));
    CHECK_EQ_STR(m, "Límite de consultas a GitHub alcanzado. Vuelve a intentarlo en 60 min (hacia las 10:05).");
    fs_rate_limit_message(1405, 11, 50, FS_LANG_EN, m, sizeof(m));
    CHECK_EQ_STR(m, "GitHub request limit reached. Try again in 24 min (around 12:14).");
    fs_rate_limit_message(1405, -1, -1, FS_LANG_EN, m, sizeof(m));
    CHECK_EQ_STR(m, "GitHub request limit reached. Try again in 24 min.");
    fs_rate_limit_message(30, 11, 50, FS_LANG_EN, m, sizeof(m));
    CHECK_EQ_STR(m, "GitHub request limit reached. Try again in less than a minute.");
}

static void test_is_rate_limited(void)
{
    CHECK(fs_rate_limit_hit(429, NULL, false));
    CHECK(fs_rate_limit_hit(429, "5", false));
    CHECK(fs_rate_limit_hit(403, "0", false));
    CHECK(fs_rate_limit_hit(403, NULL, true));  /* Retry-After on a 403 */
    CHECK(fs_rate_limit_hit(403, "12", true));
    CHECK(!fs_rate_limit_hit(403, NULL, false)); /* a plain forbidden: not a limit */
    CHECK(!fs_rate_limit_hit(403, "12", false));
    CHECK(!fs_rate_limit_hit(403, "", false));
    CHECK(!fs_rate_limit_hit(404, "0", true));
    CHECK(!fs_rate_limit_hit(200, "0", true));
    CHECK(!fs_rate_limit_hit(500, "0", false));
}

int main(void)
{
    test_dates();
    test_headers();
    test_wait_and_message();
    test_is_rate_limited();
    return CHECK_DONE();
}
