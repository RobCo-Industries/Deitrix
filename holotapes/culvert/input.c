/* Maps the kernel's events to Culvert's inputs. */
#include "input.h"

/* How many times the game takes a turn of n detents. n may be
 * INT32_MIN: the size is taken with no negation. */
static int turn_times(int32_t n)
{
    if (n > CV_TURN_MAX || n < -CV_TURN_MAX) {
        return CV_TURN_MAX;
    }
    return n < 0 ? (int)-n : (int)n;
}

static int key(cv_input_t *out, uint32_t code, int times)
{
    out->type = CV_EV_BUTTON;
    out->code = code;
    out->value = CV_PRESS;
    return times;
}

int cv_input_map(const cv_kernel_event_t *kev, cv_input_t *out)
{
    if (kev->type == CV_K_EV_DIAL && kev->value != 0) {
        switch (kev->code) {
        case CV_K_DIAL_LIST:
            return key(out, kev->value < 0 ? CV_KEY_UP : CV_KEY_DOWN, turn_times(kev->value));
        case CV_K_DIAL_SUB:
            return key(out, kev->value < 0 ? CV_KEY_LEFT : CV_KEY_RIGHT, turn_times(kev->value));
        case CV_K_DIAL_TUNE:
            out->type = CV_EV_DIAL;
            out->code = 0;
            out->value = kev->value;
            return 1;
        default:
            return 0;
        }
    }
    if (kev->type == CV_K_EV_MODE) {
        out->type = CV_EV_MODE;
        out->code = 0;
        out->value = kev->value;
        return 1;
    }
    if (kev->type == CV_K_EV_BUTTON && kev->code == CV_K_BTN_PUSH) {
        if (kev->value == CV_K_CLICK) {
            return key(out, CV_KEY_SELECT, 1);
        }
        if (kev->value == CV_K_LONG) {
            return key(out, CV_KEY_BACK, 1);
        }
    }
    return 0;
}
