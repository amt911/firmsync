#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/textcache.h"

static fs_textcache c;

static void test_miss_then_hit(void)
{
    fs_tc_clear(&c);
    CHECK_EQ_INT(fs_tc_find(&c, "Luma3DS", 11, true, false, 0), -1);
    CHECK_EQ_INT(fs_tc_add(&c, "Luma3DS", 11, true, false, 0, 7, 100), 0);
    CHECK_EQ_INT(fs_tc_find(&c, "Luma3DS", 11, true, false, 0), 0);
    CHECK_EQ_INT(fs_tc_add(&c, "GodMode9", 11, true, false, 0, 8, 100), 1);
    CHECK_EQ_INT(fs_tc_find(&c, "GodMode9", 11, true, false, 0), 1);
    CHECK_EQ_INT(fs_tc_find(&c, "Luma3DS", 11, true, false, 0), 0);
    CHECK_EQ_INT(c.glyphs, 15);
}

static void test_each_key_alone_makes_another_entry(void)
{
    fs_tc_clear(&c);
    CHECK_EQ_INT(fs_tc_add(&c, "abc", 11, false, false, 50, 3, 100), 0);
    CHECK_EQ_INT(fs_tc_find(&c, "abd", 11, false, false, 50), -1);
    CHECK_EQ_INT(fs_tc_find(&c, "abc", 9, false, false, 50), -1);
    CHECK_EQ_INT(fs_tc_find(&c, "abc", 11, true, false, 50), -1);
    CHECK_EQ_INT(fs_tc_find(&c, "abc", 11, false, false, 51), -1);
    CHECK_EQ_INT(fs_tc_find(&c, "abc", 11, false, true, 50), -1); /* the other screen's font set */
    CHECK_EQ_INT(fs_tc_find(&c, "abc", 11, false, false, 50), 0);
}

static void test_same_hash_is_not_the_same_string(void)
{
    CHECK_EQ_INT(fs_tc_hash("costarring"), fs_tc_hash("liquid")); /* a known pair of 32-bit FNV-1a */
    fs_tc_clear(&c);
    CHECK_EQ_INT(fs_tc_add(&c, "costarring", 11, false, false, 0, 10, 100), 0);
    CHECK_EQ_INT(fs_tc_find(&c, "liquid", 11, false, false, 0), -1);
    CHECK_EQ_INT(fs_tc_add(&c, "liquid", 11, false, false, 0, 6, 100), 1);
    CHECK_EQ_INT(fs_tc_find(&c, "liquid", 11, false, false, 0), 1);
    CHECK_EQ_INT(fs_tc_find(&c, "costarring", 11, false, false, 0), 0);
}

static void test_slots_run_out(void)
{
    char s[16];
    fs_tc_clear(&c);
    for (int i = 0; i < 160; i++) {
        snprintf(s, sizeof(s), "row %d", i);
        CHECK_EQ_INT(fs_tc_add(&c, s, 11, false, false, 0, 1, 1000), i);
    }
    CHECK(!c.full);
    CHECK_EQ_INT(fs_tc_add(&c, "one more", 11, false, false, 0, 1, 1000), -1);
    CHECK(c.full);
    CHECK_EQ_INT(fs_tc_find(&c, "row 159", 11, false, false, 0), 159);
    fs_tc_clear(&c);
    CHECK(!c.full);
    CHECK_EQ_INT(c.glyphs, 0);
    CHECK_EQ_INT(fs_tc_find(&c, "row 0", 11, false, false, 0), -1);
    CHECK_EQ_INT(fs_tc_add(&c, "one more", 11, false, false, 0, 1, 1000), 0);
}

static void test_glyphs_run_out(void)
{
    fs_tc_clear(&c);
    CHECK_EQ_INT(fs_tc_add(&c, "a", 11, false, false, 0, 60, 100), 0);
    CHECK_EQ_INT(fs_tc_add(&c, "b", 11, false, false, 0, 40, 100), 1); /* exactly full */
    CHECK(!c.full);
    CHECK_EQ_INT(fs_tc_add(&c, "c", 11, false, false, 0, 1, 100), -1);
    CHECK(c.full);
    CHECK_EQ_INT(fs_tc_find(&c, "c", 11, false, false, 0), -1);
    CHECK_EQ_INT(c.glyphs, 100);
}

static void test_long_strings(void)
{
    char s[193];
    memset(s, 'x', sizeof(s));
    s[191] = '\0';
    fs_tc_clear(&c);
    CHECK_EQ_INT(fs_tc_add(&c, s, 11, false, false, 0, 191, 1000), 0);
    CHECK_EQ_INT(fs_tc_find(&c, s, 11, false, false, 0), 0);
    CHECK_EQ_STR(c.slot[0].s, s);
    s[191] = 'x';
    s[192] = '\0'; /* 192 bytes: one too many */
    CHECK_EQ_INT(fs_tc_add(&c, s, 11, false, false, 0, 192, 1000), -1);
    CHECK(!c.full); /* clearing would not help it */
    CHECK_EQ_INT(fs_tc_find(&c, s, 11, false, false, 0), -1);
}

int main(void)
{
    test_miss_then_hit();
    test_each_key_alone_makes_another_entry();
    test_same_hash_is_not_the_same_string();
    test_slots_run_out();
    test_glyphs_run_out();
    test_long_strings();
    return CHECK_DONE();
}
