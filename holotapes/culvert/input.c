/* Maps the kernel's events to Culvert's inputs. */
#include "input.h"

/* The game's key for each kernel button, by the kernel's number. */
static const uint32_t key_of_button[CV_K_BTN_COUNT] = {
    [CV_K_BTN_UP] = CV_KEY_UP,         [CV_K_BTN_DOWN] = CV_KEY_DOWN,
    [CV_K_BTN_LEFT] = CV_KEY_LEFT,     [CV_K_BTN_RIGHT] = CV_KEY_RIGHT,
    [CV_K_BTN_SELECT] = CV_KEY_SELECT, [CV_K_BTN_DIAL] = CV_KEY_DIAL,
    [CV_K_BTN_BACK] = CV_KEY_BACK,
};

int cv_input_map(const cv_kernel_event_t *kev, cv_input_t *out)
{
    if (kev->type == CV_K_EV_DIAL) {
        out->type = CV_EV_DIAL;
        out->code = 0;
        out->value = kev->value;
        return 1;
    }
    if (kev->type == CV_K_EV_BUTTON && kev->code < CV_K_BTN_COUNT) {
        int32_t value;

        switch (kev->value) {
        case CV_K_RELEASE:
            value = CV_RELEASE;
            break;
        case CV_K_PRESS:
            value = CV_PRESS;
            break;
        case CV_K_REPEAT:
            value = CV_REPEAT;
            break;
        default:
            return 0;
        }
        out->type = CV_EV_BUTTON;
        out->code = key_of_button[kev->code];
        out->value = value;
        return 1;
    }
    return 0;
}
