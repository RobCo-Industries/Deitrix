/* Culvert's mapping from kernel events to the game's inputs. */
#include "rc_test.h"

#include "game.h"
#include "input.h"

#define CHECK_INT(a, b) CHECK_EQ((int64_t)(a), (int64_t)(b))

static const cv_input_t filled = { 77, 88, 99 };

/* Maps one kernel event and gives the input to the game as many times
 * as the count says. */
static void give(cv_game_t *g, uint32_t type, uint32_t code, int32_t value, cv_input_t *in)
{
    cv_kernel_event_t kev = { type, code, value };
    int n = cv_input_map(&kev, in);

    while (n-- > 0) {
        cv_game_event(g, in, 0);
    }
}

/* One kernel event: the count, and a key press of `key` in *out. */
static void check_key(uint32_t type, uint32_t code, int32_t value, uint32_t key, int times)
{
    cv_kernel_event_t kev = { type, code, value };
    cv_input_t in = filled;

    CHECK_INT(cv_input_map(&kev, &in), times);
    CHECK_INT(in.type, CV_EV_BUTTON);
    CHECK_INT(in.code, key);
    CHECK_INT(in.value, CV_PRESS);
}

/* One kernel event that maps to nothing: 0, and *out as it was. */
static void check_dropped(uint32_t type, uint32_t code, int32_t value)
{
    cv_kernel_event_t kev = { type, code, value };
    cv_input_t in = filled;

    CHECK_INT(cv_input_map(&kev, &in), 0);
    CHECK_INT(in.type, filled.type);
    CHECK_INT(in.code, filled.code);
    CHECK_INT(in.value, filled.value);
}

TEST(culvert_input_knob_and_wheel)
{
    check_key(CV_K_EV_DIAL, CV_K_DIAL_LIST, 1, CV_KEY_DOWN, 1);
    check_key(CV_K_EV_DIAL, CV_K_DIAL_LIST, -1, CV_KEY_UP, 1);
    check_key(CV_K_EV_DIAL, CV_K_DIAL_LIST, 3, CV_KEY_DOWN, 3);
    check_key(CV_K_EV_DIAL, CV_K_DIAL_LIST, 20, CV_KEY_DOWN, CV_TURN_MAX);
    check_key(CV_K_EV_DIAL, CV_K_DIAL_LIST, INT32_MIN, CV_KEY_UP, CV_TURN_MAX);
    check_key(CV_K_EV_DIAL, CV_K_DIAL_SUB, 1, CV_KEY_RIGHT, 1);
    check_key(CV_K_EV_DIAL, CV_K_DIAL_SUB, -1, CV_KEY_LEFT, 1);
    check_key(CV_K_EV_DIAL, CV_K_DIAL_SUB, 3, CV_KEY_RIGHT, 3);
    check_key(CV_K_EV_DIAL, CV_K_DIAL_SUB, 20, CV_KEY_RIGHT, CV_TURN_MAX);
    check_key(CV_K_EV_DIAL, CV_K_DIAL_SUB, INT32_MIN, CV_KEY_LEFT, CV_TURN_MAX);
    check_dropped(CV_K_EV_DIAL, CV_K_DIAL_LIST, 0);
    check_dropped(CV_K_EV_DIAL, CV_K_DIAL_SUB, 0);
}

TEST(culvert_input_tuner)
{
    cv_kernel_event_t kev = { CV_K_EV_DIAL, CV_K_DIAL_TUNE, -2 };
    cv_input_t in = filled;

    CHECK_INT(cv_input_map(&kev, &in), 1);
    CHECK_INT(in.type, CV_EV_DIAL);
    CHECK_INT(in.code, 0);
    CHECK_INT(in.value, -2);
}

TEST(culvert_input_push)
{
    check_key(CV_K_EV_BUTTON, CV_K_BTN_PUSH, CV_K_CLICK, CV_KEY_SELECT, 1);
    check_key(CV_K_EV_BUTTON, CV_K_BTN_PUSH, CV_K_LONG, CV_KEY_BACK, 1);
    check_dropped(CV_K_EV_BUTTON, CV_K_BTN_PUSH, CV_K_PRESS);
    check_dropped(CV_K_EV_BUTTON, CV_K_BTN_PUSH, CV_K_RELEASE);
}

TEST(culvert_input_rest_dropped)
{
    check_dropped(5, 0, 1);      /* a system event */
    check_dropped(3, 0, 1);      /* a slot event */
    check_dropped(CV_K_EV_DIAL, 3, 1); /* an unknown dial */
    check_dropped(0, 0, 0);
}

TEST(culvert_input_mode)
{
    int32_t pos;

    for (pos = 0; pos <= 4; pos++) {
        cv_kernel_event_t kev = { CV_K_EV_MODE, 0, pos };
        cv_input_t in = filled;

        CHECK_INT(cv_input_map(&kev, &in), 1);
        CHECK_INT(in.type, CV_EV_MODE);
        CHECK_INT(in.code, 0);
        CHECK_INT(in.value, pos);
    }
}

TEST(culvert_input_mode_leaves_through_the_game)
{
    static cv_game_t g;
    cv_input_t in = filled;

    cv_game_init(&g, 0, 0);
    give(&g, CV_K_EV_MODE, 0, 2, &in);
    CHECK_INT(g.st, CV_ST_EXIT);
    CHECK(g.fx & CV_FX_EXIT);
    CHECK(g.fx & CV_FX_SAVE);
}

TEST(culvert_input_click_starts_level)
{
    static cv_game_t g;
    cv_input_t in = filled;

    cv_game_init(&g, 0, 0);
    give(&g, CV_K_EV_BUTTON, CV_K_BTN_PUSH, CV_K_PRESS, &in);
    give(&g, CV_K_EV_BUTTON, CV_K_BTN_PUSH, CV_K_RELEASE, &in);
    CHECK_INT(g.st, CV_ST_TITLE);
    give(&g, CV_K_EV_BUTTON, CV_K_BTN_PUSH, CV_K_CLICK, &in);
    CHECK_INT(g.st, CV_ST_PLAY);
    CHECK_INT(g.log, CV_LOG_LEVEL);
    CHECK_INT(g.lv.level, 1);
}

TEST(culvert_input_tape_event_leaves_title)
{
    static cv_game_t g;
    cv_input_t in = { CV_EV_BUTTON, CV_KEY_SELECT, CV_PRESS };

    cv_game_init(&g, 0, 0);
    give(&g, 3, CV_K_BTN_PUSH, CV_K_CLICK, &in);
    CHECK_INT(g.st, CV_ST_TITLE);
}
