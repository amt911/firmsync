/* Which event gives which menu sound (src/core/ui_sound.c). */
#include "check.h"
#include "core/ui_sound.h"

static void test_actions(void)
{
    static const fs_ui_action moves[] = {FS_UI_ACT_SELECT_UP, FS_UI_ACT_SELECT_DOWN, FS_UI_ACT_PAGE_FIRMWARE, FS_UI_ACT_PAGE_APPS};
    for (int i = 0; i < 4; i++) {
        CHECK_EQ_INT(fs_cue_action(moves[i], true), FS_CUE_MOVE);
        CHECK_EQ_INT(fs_cue_action(moves[i], false), FS_CUE_NONE); /* the end of the list, the page already shown */
    }
    static const fs_ui_action accepts[] = {FS_UI_ACT_CHECK, FS_UI_ACT_UPDATE_LUMA, FS_UI_ACT_SYNC_CTRNAND, FS_UI_ACT_UPDATE_GM9,
                                           FS_UI_ACT_LOG, FS_UI_ACT_TOGGLE_LANG, FS_UI_ACT_TOGGLE_BROWSER, FS_UI_ACT_TOGGLE_SOUND,
                                           FS_UI_ACT_SELF_UPDATE, FS_UI_ACT_REMOVE};
    for (int i = 0; i < 10; i++) {
        CHECK_EQ_INT(fs_cue_action(accepts[i], false), FS_CUE_ACCEPT);
    }
    CHECK_EQ_INT(fs_cue_action(FS_UI_ACT_NONE, true), FS_CUE_NONE);
    CHECK_EQ_INT(fs_cue_action(FS_UI_ACT_EXIT, true), FS_CUE_NONE);
    CHECK_EQ_INT(fs_cue_action(FS_UI_ACT_COUNT, true), FS_CUE_NONE);
}

/* After an action has run: only a move sounds. An install that also moved the selection does not sound a second time. */
static void test_after_an_action(void)
{
    CHECK_EQ_INT(fs_cue_after(FS_UI_ACT_SELECT_UP, true), FS_CUE_MOVE);
    CHECK_EQ_INT(fs_cue_after(FS_UI_ACT_SELECT_DOWN, false), FS_CUE_NONE);
    CHECK_EQ_INT(fs_cue_after(FS_UI_ACT_PAGE_APPS, true), FS_CUE_MOVE);
    CHECK_EQ_INT(fs_cue_after(FS_UI_ACT_UPDATE_GM9, true), FS_CUE_NONE);
    CHECK_EQ_INT(fs_cue_after(FS_UI_ACT_SYNC_CTRNAND, true), FS_CUE_NONE);
    CHECK_EQ_INT(fs_cue_after(FS_UI_ACT_REMOVE, true), FS_CUE_NONE);
    CHECK_EQ_INT(fs_cue_after(FS_UI_ACT_CHECK, true), FS_CUE_NONE);
}

static void test_dialogs(void)
{
    CHECK_EQ_INT(fs_cue_confirm(FS_UI_CONFIRM_YES), FS_CUE_ACCEPT);
    CHECK_EQ_INT(fs_cue_confirm(FS_UI_CONFIRM_NO), FS_CUE_BACK);
    CHECK_EQ_INT(fs_cue_confirm(FS_UI_CONFIRM_NONE), FS_CUE_NONE);
    CHECK_EQ_INT(fs_cue_confirm(FS_UI_CONFIRM_NOTES), FS_CUE_ACCEPT);
    CHECK_EQ_INT(fs_cue_choice(FS_UI_CHOICE_FIRST), FS_CUE_ACCEPT);
    CHECK_EQ_INT(fs_cue_choice(FS_UI_CHOICE_SECOND), FS_CUE_ACCEPT);
    CHECK_EQ_INT(fs_cue_choice(FS_UI_CHOICE_LATER), FS_CUE_BACK);
    CHECK_EQ_INT(fs_cue_choice(FS_UI_CHOICE_NONE), FS_CUE_NONE);
}

static void test_moves_do_not_pile_up(void)
{
    fs_cue_gate g = {0, 0};
    CHECK_EQ_INT(fs_cue_pass(&g, FS_CUE_MOVE, 1000), FS_CUE_MOVE);
    CHECK_EQ_INT(fs_cue_pass(&g, FS_CUE_MOVE, 1079), FS_CUE_NONE);
    CHECK_EQ_INT(fs_cue_pass(&g, FS_CUE_ACCEPT, 1079), FS_CUE_ACCEPT);
    CHECK_EQ_INT(fs_cue_pass(&g, FS_CUE_MOVE, 1080), FS_CUE_MOVE); /* counted from the last move that sounded */
    CHECK_EQ_INT(fs_cue_pass(&g, FS_CUE_BACK, 1081), FS_CUE_BACK);
    CHECK_EQ_INT(fs_cue_pass(&g, FS_CUE_ERROR, 1081), FS_CUE_ERROR);
    CHECK_EQ_INT(fs_cue_pass(&g, FS_CUE_NONE, 5000), FS_CUE_NONE);
    CHECK_EQ_INT(fs_cue_pass(&g, FS_CUE_MOVE, 500), FS_CUE_MOVE); /* the clock went back */
    fs_cue_gate fresh = {0, 0};
    CHECK_EQ_INT(fs_cue_pass(&fresh, FS_CUE_MOVE, 10), FS_CUE_MOVE); /* the first move always sounds */
}

static void test_an_error_sounds_once(void)
{
    fs_cue_gate g = {0, 0};
    CHECK(!fs_cue_new_error(&g, false, 6));
    CHECK(fs_cue_new_error(&g, true, 7));
    CHECK(!fs_cue_new_error(&g, true, 7));
    CHECK(!fs_cue_new_error(&g, false, 8));
    CHECK(fs_cue_new_error(&g, true, 9));
    CHECK(!fs_cue_new_error(&g, true, 9));
}

int main(void)
{
    test_actions();
    test_after_an_action();
    test_dialogs();
    test_moves_do_not_pile_up();
    test_an_error_sounds_once();
    return CHECK_DONE();
}
