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

TEST(culvert_input_buttons)
{
    static const uint32_t keys[CV_K_BTN_COUNT] = {
        CV_KEY_UP,     CV_KEY_DOWN, CV_KEY_LEFT, CV_KEY_RIGHT,
        CV_KEY_SELECT, CV_KEY_DIAL, CV_KEY_BACK,
    };
    static const int32_t kvals[3] = { CV_K_RELEASE, CV_K_PRESS, CV_K_REPEAT };
    static const int32_t vals[3] = { CV_RELEASE, CV_PRESS, CV_REPEAT };
    uint32_t b;
    int v;

    for (b = 0; b < CV_K_BTN_COUNT; b++) {
        for (v = 0; v < 3; v++) {
            cv_kernel_event_t kev = { CV_K_EV_BUTTON, CV_K_BTN_UP + b, kvals[v] };
            cv_input_t in = filled;

            CHECK_INT(cv_input_map(&kev, &in), 1);
            CHECK_INT(in.type, CV_EV_BUTTON);
            CHECK_INT(in.code, keys[b]);
            CHECK_INT(in.value, vals[v]);
        }
    }
}

TEST(culvert_input_dial)
{
    cv_kernel_event_t up = { CV_K_EV_DIAL, 0, 3 };
    cv_kernel_event_t down = { CV_K_EV_DIAL, 0, -1 };
    cv_input_t in = filled;

    CHECK_INT(cv_input_map(&up, &in), 1);
    CHECK_INT(in.type, CV_EV_DIAL);
    CHECK_INT(in.code, 0);
    CHECK_INT(in.value, 3);
    in = filled;
    CHECK_INT(cv_input_map(&down, &in), 1);
    CHECK_INT(in.type, CV_EV_DIAL);
    CHECK_INT(in.code, 0);
    CHECK_INT(in.value, -1);
}

TEST(culvert_input_other_types_dropped)
{
    static const uint32_t types[3] = { 0, 3, 99 };
    int i;

    for (i = 0; i < 3; i++) {
        cv_kernel_event_t kev = { types[i], CV_K_BTN_SELECT, CV_K_PRESS };
        cv_input_t in = filled;

        CHECK_INT(cv_input_map(&kev, &in), 0);
        CHECK_INT(in.type, filled.type);
        CHECK_INT(in.code, filled.code);
        CHECK_INT(in.value, filled.value);
    }
}

TEST(culvert_input_unknown_button_dropped)
{
    cv_kernel_event_t code7 = { CV_K_EV_BUTTON, CV_K_BTN_COUNT, CV_K_PRESS };
    cv_kernel_event_t value3 = { CV_K_EV_BUTTON, CV_K_BTN_SELECT, 3 };
    cv_input_t in = filled;

    CHECK_INT(cv_input_map(&code7, &in), 0);
    CHECK_INT(in.type, filled.type);
    CHECK_INT(in.code, filled.code);
    CHECK_INT(in.value, filled.value);
    CHECK_INT(cv_input_map(&value3, &in), 0);
    CHECK_INT(in.type, filled.type);
    CHECK_INT(in.code, filled.code);
    CHECK_INT(in.value, filled.value);
}

TEST(culvert_input_dial_push_starts_level)
{
    static cv_game_t g;
    cv_input_t in = filled;

    cv_game_init(&g, 0, 0);
    give(&g, CV_K_EV_BUTTON, CV_K_BTN_DIAL, CV_K_PRESS, &in);
    CHECK_INT(g.st, CV_ST_PLAY);
    CHECK_INT(g.log, CV_LOG_LEVEL);
    CHECK_INT(g.lv.level, 1);
}

TEST(culvert_input_tape_event_leaves_title)
{
    static cv_game_t g;
    cv_input_t in = { CV_EV_BUTTON, CV_KEY_SELECT, CV_PRESS };

    cv_game_init(&g, 0, 0);
    give(&g, 3, CV_K_BTN_SELECT, CV_K_PRESS, &in);
    CHECK_INT(g.st, CV_ST_TITLE);
}
