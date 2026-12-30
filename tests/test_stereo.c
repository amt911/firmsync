#include <stdio.h>

#include "check.h"
#include "core/stereo.h"

static void test_ok(void)
{
    /* Old 3DS, Old 3DS XL, New 3DS, Old 2DS, New 3DS XL, New 2DS XL */
    static const bool want[6] = {true, true, true, false, true, false};
    for (int m = 0; m < 6; m++)
        CHECK(fs_stereo_ok(true, m) == want[m]);
    CHECK(!fs_stereo_ok(true, 6));
    CHECK(!fs_stereo_ok(true, -1));
    CHECK(!fs_stereo_ok(false, 0));
}

static void test_next(void)
{
    CHECK(!fs_stereo_next(false, 0.0f));
    CHECK(!fs_stereo_next(false, 0.05f));
    CHECK(fs_stereo_next(false, 0.07f));
    CHECK(fs_stereo_next(true, 0.05f)); /* between the two: it stays as it was */
    CHECK(!fs_stereo_next(true, 0.02f));
    CHECK(!fs_stereo_next(true, 0.0f));
    CHECK(fs_stereo_next(true, 1.0f));
}

static void test_dx(void)
{
    /* out of the screen: the left eye's image goes right, the right eye's goes left */
    CHECK(fs_stereo_dx(6, 1.0f, FS_EYE_LEFT) == 3.0f);
    CHECK(fs_stereo_dx(6, 1.0f, FS_EYE_RIGHT) == -3.0f);
    /* an odd parallax: whole pixels, and the difference is right */
    CHECK(fs_stereo_dx(6, 0.5f, FS_EYE_LEFT) == 2.0f);
    CHECK(fs_stereo_dx(6, 0.5f, FS_EYE_RIGHT) == -1.0f);
    CHECK(fs_stereo_dx(2, 0.5f, FS_EYE_LEFT) == 1.0f);
    CHECK(fs_stereo_dx(2, 0.5f, FS_EYE_RIGHT) == 0.0f);
    CHECK(fs_stereo_dx(-4, 1.0f, FS_EYE_LEFT) == -2.0f);
    CHECK(fs_stereo_dx(-4, 1.0f, FS_EYE_RIGHT) == 2.0f);
    CHECK(fs_stereo_dx(0, 1.0f, FS_EYE_LEFT) == 0.0f);
    CHECK(fs_stereo_dx(6, 0.0f, FS_EYE_RIGHT) == 0.0f);
    /* a slider value out of range never gives more than the full depth, nor a reversed one */
    CHECK(fs_stereo_dx(6, 2.0f, FS_EYE_LEFT) == 3.0f);
    CHECK(fs_stereo_dx(6, -1.0f, FS_EYE_LEFT) == 0.0f);
}

static void test_follow(void)
{
    CHECK(fs_stereo_follow(0.0f, 1.0f, 125) == 0.5f); /* the whole way takes 250 ms */
    CHECK(fs_stereo_follow(0.5f, 1.0f, 125) == 1.0f);
    CHECK(fs_stereo_follow(0.9f, 1.0f, 125) == 1.0f); /* never past the slider */
    CHECK(fs_stereo_follow(1.0f, 0.0f, 125) == 0.5f);
    CHECK(fs_stereo_follow(0.2f, 0.0f, 5000) == 0.0f);
    CHECK(fs_stereo_follow(0.25f, 0.25f, 16) == 0.25f);
    CHECK(fs_stereo_follow(0.25f, 1.0f, 0) == 0.25f);
}

static void test_step(void)
{
    float d = 0.7f;
    CHECK(!fs_stereo_step(false, &d, 0.05f, 16)); /* off: the slider alone decides, and nothing is deep */
    CHECK(d == 0.0f);
    CHECK(fs_stereo_step(false, &d, 1.0f, 5000)); /* it turns on flat, however long the last frame took */
    CHECK(d == 0.0f);
    CHECK(fs_stereo_step(true, &d, 1.0f, 125));
    CHECK(d == 0.5f);
    CHECK(fs_stereo_step(true, &d, 0.0f, 50)); /* slider down: still on while there is depth to take away */
    CHECK(d > 0.29f && d < 0.31f);
    CHECK(!fs_stereo_step(true, &d, 0.0f, 250));
    CHECK(d == 0.0f);
}

static void test_row_lift(void)
{
    CHECK(fs_stereo_row_lift(76, 76, 38) == 1.0f);
    CHECK(fs_stereo_row_lift(57, 38, 38) == 0.5f); /* half-way: both rows are half out */
    CHECK(fs_stereo_row_lift(57, 76, 38) == 0.5f);
    CHECK(fs_stereo_row_lift(76, 38, 38) == 0.0f);
    CHECK(fs_stereo_row_lift(76, 114, 38) == 0.0f);
    CHECK(fs_stereo_row_lift(0, 380, 38) == 0.0f);
}

int main(void)
{
    test_ok();
    test_next();
    test_dx();
    test_follow();
    test_step();
    test_row_lift();
    return CHECK_DONE();
}
