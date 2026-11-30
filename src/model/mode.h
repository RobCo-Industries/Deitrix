/* The mode selector's state as the shell takes it. Pure: no platform
 * call. */
#ifndef DX_MODE_H
#define DX_MODE_H

#include <stdint.h>

/* What the shell takes as the selector's state, from pip_read_mode()'s
 * result and the hw_flags of sys_info. A read of 0 or more is the
 * position, as it is: the shell judges a position past the last tab. A
 * negative read is DX_MODE_NONE when hw_flags has DX_HW_CONTROLS, and
 * DX_MODE_ABSENT when it does not. */
int dx_mode_from(int32_t read, uint32_t hw_flags);

#endif
