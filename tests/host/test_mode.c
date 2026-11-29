/* The selector's state from pip_read_mode()'s result and hw_flags. */
#include "rc_test.h"

#include "model/mode.h"
#include "platform/platform.h"

#define CHECK_INT(a, b) CHECK_EQ((int64_t)(a), (int64_t)(b))

TEST(mode_from_read)
{
    static const uint32_t others = 0xffffffffu & ~DX_HW_CONTROLS;
    static const uint32_t flags[] = { 0, DX_HW_CONTROLS, others, others | DX_HW_CONTROLS };
    unsigned i;

    for (i = 0; i < sizeof(flags) / sizeof(flags[0]); i++) {
        /* A position passes as it is, past the last tab too. */
        CHECK_INT(dx_mode_from(0, flags[i]), 0);
        CHECK_INT(dx_mode_from(4, flags[i]), 4);
        CHECK_INT(dx_mode_from(9, flags[i]), 9);
    }
    /* No position, with the expander: a selector with none yet. */
    CHECK_INT(dx_mode_from(-41, DX_HW_CONTROLS), DX_MODE_NONE);
    CHECK_INT(dx_mode_from(-1, DX_HW_CONTROLS), DX_MODE_NONE);
    CHECK_INT(dx_mode_from(-41, others | DX_HW_CONTROLS), DX_MODE_NONE);
    /* No position, without it: no selector on this device. */
    CHECK_INT(dx_mode_from(-41, 0), DX_MODE_ABSENT);
    CHECK_INT(dx_mode_from(-1, 0), DX_MODE_ABSENT);
    CHECK_INT(dx_mode_from(-41, others), DX_MODE_ABSENT);
}
