#include "model/mode.h"
#include "platform/platform.h"

int dx_mode_from(int32_t read, uint32_t hw_flags)
{
    if (read >= 0) {
        return (int)read;
    }
    return (hw_flags & DX_HW_CONTROLS) != 0 ? DX_MODE_NONE : DX_MODE_ABSENT;
}
