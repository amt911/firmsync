#include "check.h"
#include "core/anim.h"
#include "core/ui_layout.h"

#include <stdint.h>

static void test_ease(void)
{
    CHECK(fs_anim_ease_out(0.0f) == 0.0f);
    CHECK(fs_anim_ease_out(1.0f) == 1.0f);
    CHECK(fs_anim_ease_out(0.5f) == 0.875f);
    CHECK(fs_anim_ease_out(0.25f) == 0.578125f);
    CHECK(fs_anim_ease_out(-1.0f) == 0.0f);
    CHECK(fs_anim_ease_out(2.0f) == 1.0f);
}

static void test_tween_basic(void)
{
    fs_tween tw;
    fs_tween_jump(&tw, 10.0f);
    fs_tween_to(&tw, 30.0f, 1000, 100);
    CHECK(fs_tween_value(&tw, 1000) == 10.0f);
    CHECK(fs_tween_value(&tw, 1050) == 27.5f);
    CHECK(fs_tween_value(&tw, 1100) == 30.0f);
    CHECK(fs_tween_value(&tw, 5000) == 30.0f);
    CHECK(!fs_tween_done(&tw, 1050));
    CHECK(fs_tween_done(&tw, 1100));
}

static void test_tween_retarget(void)
{
    fs_tween tw;
    fs_tween_jump(&tw, 0.0f);
    fs_tween_to(&tw, 100.0f, 0, 100);
    fs_tween_to(&tw, 200.0f, 50, 100);
    CHECK(fs_tween_value(&tw, 50) == 87.5f);
    CHECK(fs_tween_value(&tw, 150) == 200.0f);
    fs_tween_to(&tw, 200.0f, 60, 100); /* same target: no restart */
    CHECK(fs_tween_value(&tw, 150) == 200.0f);
}

static void test_tween_clock(void)
{
    fs_tween tw;
    fs_tween_jump(&tw, 0.0f);
    fs_tween_to(&tw, 50.0f, 1000, 100);
    CHECK(fs_tween_value(&tw, 999) == 50.0f);
    CHECK(fs_tween_value(&tw, UINT64_MAX) == 50.0f);
    fs_tween_jump(&tw, 0.0f);
    fs_tween_to(&tw, 50.0f, 1000, 0);
    CHECK(fs_tween_value(&tw, 1000) == 50.0f);
    CHECK(fs_tween_done(&tw, 1000));
}

static void test_mix(void)
{
    CHECK(fs_anim_mix(0x00000000u, 0xFFFFFFFFu, 0.5f) == 0x80808080u);
    CHECK(fs_anim_mix(0x10203040u, 0x20406080u, 0.0f) == 0x10203040u);
    CHECK(fs_anim_mix(0x10203040u, 0x20406080u, 1.0f) == 0x20406080u);
    CHECK(fs_anim_mix(0x10203040u, 0x20406080u, 7.0f) == 0x20406080u);
    CHECK(fs_anim_mix(0x10203040u, 0x20406080u, -3.0f) == 0x10203040u);
    CHECK(fs_anim_mix(0x10203040u, 0x20406080u, 0.25f) == 0x14283C50u);
}

static void test_follow(void)
{
    CHECK(fs_anim_follow(0.0f, 1000.0f, 150) == 1000.0f);
    CHECK(fs_anim_follow(0.0f, 1000.0f, 75) == 500.0f);
    CHECK(fs_anim_follow(0.0f, 1000.0f, 0) == 0.0f);
    CHECK(fs_anim_follow(900.0f, 100.0f, 16) == 100.0f);
    CHECK(fs_anim_follow(0.0f, 1500.0f, 150) == 1000.0f);
    CHECK(fs_anim_follow(999.5f, 1000.0f, 1) == 1000.0f);
    CHECK(fs_anim_follow(0.0f, -1.0f, 16) == 0.0f);
}

static void test_pulse(void)
{
    CHECK(fs_anim_pulse(0) == 0.0f);
    CHECK(fs_anim_pulse(300) == 0.5f);
    CHECK(fs_anim_pulse(600) == 1.0f);
    CHECK(fs_anim_pulse(900) == 0.5f);
    CHECK(fs_anim_pulse(1200) == 0.0f);
}

static void test_startup(void)
{
    CHECK(fs_anim_startup(0, 0) == 0.0f);
    CHECK(fs_anim_startup(90, 0) == 0.875f);
    CHECK(fs_anim_startup(180, 0) == 1.0f);
    CHECK(fs_anim_startup(60, 1) == 0.0f);
    CHECK(fs_anim_startup(150, 1) == 0.875f);
    CHECK(fs_anim_startup(300, 2) == 1.0f);
    CHECK(fs_anim_startup(0, 2) == 0.0f);
}

static void test_dialog_inside_guard(void)
{
    CHECK(FS_ANIM_DIALOG_MS < FS_UI_CONFIRM_ARM_FRAMES * 1000 / 60);
}

int main(void)
{
    test_ease();
    test_tween_basic();
    test_tween_retarget();
    test_tween_clock();
    test_mix();
    test_follow();
    test_pulse();
    test_startup();
    test_dialog_inside_guard();
    return CHECK_DONE();
}
