#include <string.h>

#include "check.h"
#include "core/i18n.h"
#include "core/ratelimit.h"
#include "core/source.h"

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

/* The real headers of each site (docs/RESEARCH.md § Apps: fuentes). */
static void test_per_source_headers(void)
{
    fs_rate_info i;
    const char *github = "HTTP/2 403 \r\ndate: Wed, 09 Dec 2026 20:09:17 GMT\r\nx-ratelimit-limit: 60\r\n"
                         "x-ratelimit-remaining: 0\r\nx-ratelimit-reset: 1796847000\r\n";
    CHECK(fs_rate_limit_read(github, FS_SRC_GITHUB, &i));
    CHECK_EQ_INT(i.remaining, 0);
    CHECK_EQ_INT(i.wait_s, 43);
    CHECK(!i.retry_after);
    CHECK(fs_rate_info_limited(403, &i));
    CHECK(!fs_rate_info_limited(404, &i));

    const char *gitlab = "HTTP/2 200 \r\ndate: Wed, 09 Dec 2026 20:09:17 GMT\r\nratelimit-limit: 500\r\n"
                         "ratelimit-name: throttle_unauthenticated_api\r\nratelimit-observed: 1\r\n"
                         "ratelimit-remaining: 499\r\nratelimit-reset: 1796847000\r\n";
    CHECK(fs_rate_limit_read(gitlab, FS_SRC_GITLAB, &i));
    CHECK_EQ_INT(i.remaining, 499);
    CHECK_EQ_INT(i.wait_s, 43);
    CHECK(!fs_rate_info_limited(403, &i)); /* 499 left: a 403 is not the limit */
    CHECK(fs_rate_info_limited(429, &i));
    CHECK(!fs_rate_limit_read(gitlab, FS_SRC_GITHUB, &i)); /* GitLab's headers are not GitHub's */

    const char *codeberg = "HTTP/2 200\r\nratelimit-policy: \"baseline\";q=2000;w=600\r\n"
                           "ratelimit: \"baseline\";r=1999;t=600\r\n";
    CHECK(fs_rate_limit_read(codeberg, FS_SRC_CODEBERG, &i));
    CHECK_EQ_INT(i.remaining, 1999);
    CHECK_EQ_INT(i.wait_s, 600);
    CHECK(!fs_rate_info_limited(403, &i));
    const char *cb_out = "HTTP/2 429\r\nratelimit: \"baseline\";r=0;t=87\r\nretry-after: 87\r\n";
    CHECK(fs_rate_limit_read(cb_out, FS_SRC_CODEBERG, &i));
    CHECK_EQ_INT(i.remaining, 0);
    CHECK_EQ_INT(i.wait_s, 87);
    CHECK(i.retry_after);
    CHECK(fs_rate_info_limited(429, &i));
    CHECK(fs_rate_info_limited(403, &i)); /* exhausted, whatever the status the site picked */
    CHECK(fs_rate_limit_read("HTTP/2 200\r\nratelimit: \"baseline\";r=7\r\n", FS_SRC_CODEBERG, &i)); /* no t= */
    CHECK_EQ_INT(i.remaining, 7);
    CHECK_EQ_INT(i.wait_s, -1);
    CHECK(!fs_rate_limit_read("HTTP/2 200\r\nratelimit: nonsense\r\n", FS_SRC_CODEBERG, &i));
    CHECK(!fs_rate_limit_read("HTTP/2 200\r\nratelimit: \"baseline\";r=x;t=1\r\n", FS_SRC_CODEBERG, &i));
    CHECK(!fs_rate_limit_read("HTTP/2 200\r\n", FS_SRC_CODEBERG, &i));
    CHECK(!fs_rate_limit_read(NULL, FS_SRC_CODEBERG, &i));
    /* Universal-DB is a static file: no limit headers are read, whatever is there */
    CHECK(!fs_rate_limit_read(gitlab, FS_SRC_UDB, &i));
    /* without a Date header the wait is unknown */
    CHECK(fs_rate_limit_read("HTTP/2 403\r\nx-ratelimit-remaining: 0\r\nx-ratelimit-reset: 1796847000\r\n", FS_SRC_GITHUB, &i));
    CHECK_EQ_INT(i.wait_s, -1);
    /* a plain 403 with limit left, or no headers at all, is not "limited" */
    CHECK(fs_rate_limit_read("HTTP/2 403\r\nx-ratelimit-remaining: 12\r\n", FS_SRC_GITHUB, &i));
    CHECK(!fs_rate_info_limited(403, &i));
    CHECK(fs_rate_limit_read("HTTP/2 403\r\nx-ratelimit-remaining: 12\r\nretry-after: 5\r\n", FS_SRC_GITHUB, &i));
    CHECK(fs_rate_info_limited(403, &i));
}

static void test_retry_after_and_policies(void)
{
    fs_rate_info i;
    /* a 429 with only Retry-After: its seconds are the wait, for every site */
    CHECK(fs_rate_limit_read("HTTP/2 429\r\nretry-after: 42\r\n", FS_SRC_GITLAB, &i));
    CHECK_EQ_INT(i.wait_s, 42);
    CHECK_EQ_INT(i.remaining, -1);
    CHECK(fs_rate_info_limited(429, &i));
    CHECK(fs_rate_limit_read("HTTP/2 429\r\nretry-after: 7\r\n", FS_SRC_CODEBERG, &i));
    CHECK_EQ_INT(i.wait_s, 7);
    CHECK(fs_rate_limit_read("HTTP/2 429\r\nretry-after: 90\r\n", FS_SRC_GITHUB, &i));
    CHECK_EQ_INT(i.wait_s, 90);
    /* Retry-After beats the reset header (GitHub's secondary limits) */
    CHECK(fs_rate_limit_read("HTTP/2 403\r\ndate: Wed, 09 Dec 2026 20:09:17 GMT\r\nx-ratelimit-remaining: 5\r\n"
                             "x-ratelimit-reset: 1796847000\r\nretry-after: 60\r\n", FS_SRC_GITHUB, &i));
    CHECK_EQ_INT(i.wait_s, 60);
    /* not seconds (an HTTP date), or no site: nothing to read */
    CHECK(!fs_rate_limit_read("HTTP/2 429\r\nretry-after: Wed, 09 Dec 2026 20:09:17 GMT\r\n", FS_SRC_GITLAB, &i));
    CHECK_EQ_INT(i.wait_s, -1);
    CHECK(!fs_rate_limit_read("HTTP/2 429\r\nretry-after: 5\r\n", FS_SRC_UDB, &i));
    /* several policies: the one named by ratelimit-policy... */
    const char *two = "HTTP/2 200\r\nratelimit-policy: \"baseline\";q=2000;w=600\r\n"
                      "ratelimit: \"burst\";r=3;t=10, \"baseline\";r=1999;t=600\r\n";
    CHECK(fs_rate_limit_read(two, FS_SRC_CODEBERG, &i));
    CHECK_EQ_INT(i.remaining, 1999);
    CHECK_EQ_INT(i.wait_s, 600);
    /* ...the other order gives the same answer */
    const char *rev = "HTTP/2 200\r\nratelimit-policy: \"baseline\";q=2000;w=600\r\n"
                      "ratelimit: \"baseline\";r=1999;t=600, \"burst\";r=3;t=10\r\n";
    CHECK(fs_rate_limit_read(rev, FS_SRC_CODEBERG, &i));
    CHECK_EQ_INT(i.remaining, 1999);
    CHECK_EQ_INT(i.wait_s, 600);
    /* no policy header, or none matching: the fewest left */
    CHECK(fs_rate_limit_read("HTTP/2 200\r\nratelimit: \"baseline\";r=1999;t=600, \"burst\";r=3;t=10\r\n", FS_SRC_CODEBERG, &i));
    CHECK_EQ_INT(i.remaining, 3);
    CHECK_EQ_INT(i.wait_s, 10);
    CHECK(fs_rate_limit_read("HTTP/2 200\r\nratelimit-policy: \"other\";q=1\r\n"
                             "ratelimit: \"a\";r=50;t=5, \"b\";r=20;t=9\r\n", FS_SRC_CODEBERG, &i));
    CHECK_EQ_INT(i.remaining, 20);
    CHECK_EQ_INT(i.wait_s, 9);
    /* a policy that lists no r= is skipped */
    CHECK(fs_rate_limit_read("HTTP/2 200\r\nratelimit: \"x\";t=5, \"b\";r=20;t=9\r\n", FS_SRC_CODEBERG, &i));
    CHECK_EQ_INT(i.remaining, 20);
}

static void test_message_site(void)
{
    char m[200];
    fs_rate_limit_message_for("GitLab", 1405, -1, -1, FS_LANG_EN, m, sizeof(m));
    CHECK_EQ_STR(m, "GitLab request limit reached. Try again in 24 min.");
    fs_rate_limit_message_for("Codeberg", 30, -1, -1, FS_LANG_ES, m, sizeof(m));
    CHECK_EQ_STR(m, "Límite de consultas a Codeberg alcanzado. Vuelve a intentarlo en menos de un minuto.");
}

int main(void)
{
    test_dates();
    test_headers();
    test_wait_and_message();
    test_is_rate_limited();
    test_per_source_headers();
    test_message_site();
    test_retry_after_and_policies();
    return CHECK_DONE();
}
