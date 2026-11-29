/*
 * Maps one kernel event to Culvert's own input. Pure: no system call and
 * no global, so the host tests link it.
 */
#ifndef CV_INPUT_H
#define CV_INPUT_H

#include <stdint.h>

#include "game.h"

/* The kernel's numbers this file reads. main.c checks them against the
 * SDK's header. */
#define CV_K_EV_BUTTON 1
#define CV_K_EV_DIAL   2
#define CV_K_RELEASE   0
#define CV_K_PRESS     1
#define CV_K_REPEAT    2
#define CV_K_BTN_UP    0   /* then DOWN 1, LEFT 2, RIGHT 3, SELECT 4, DIAL 5, BACK 6 */
#define CV_K_BTN_DOWN   1
#define CV_K_BTN_LEFT   2
#define CV_K_BTN_RIGHT  3
#define CV_K_BTN_SELECT 4
#define CV_K_BTN_DIAL   5
#define CV_K_BTN_BACK   6
#define CV_K_BTN_COUNT  7

/* One event as the kernel gives it. */
typedef struct {
    uint32_t type;
    uint32_t code;
    int32_t value;
} cv_kernel_event_t;

/*
 * Maps one kernel event to the game's input. Returns how many times the
 * game takes *out: 1 for an event the game knows, 0 for any other, and
 * *out is then left as it was.
 */
int cv_input_map(const cv_kernel_event_t *kev, cv_input_t *out);

#endif
