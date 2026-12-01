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
#define CV_K_EV_MODE   4
#define CV_K_RELEASE   0
#define CV_K_PRESS     1
#define CV_K_LONG      2
#define CV_K_CLICK     3
#define CV_K_BTN_PUSH  0   /* the push of the list knob */
#define CV_K_DIAL_LIST 0   /* the list knob */
#define CV_K_DIAL_SUB  1   /* the submenu wheel */
#define CV_K_DIAL_TUNE 2   /* the tuner */

/* The game takes one turn event at most this many times. */
#define CV_TURN_MAX 8

/* One event as the kernel gives it. */
typedef struct {
    uint32_t type;
    uint32_t code;
    int32_t value;
} cv_kernel_event_t;

/*
 * Maps one kernel event to the game's input. Returns how many times the
 * game takes *out, 0 for an event the game does not take, and *out is
 * then left as it was. A turn of the list knob is UP or DOWN, of the
 * submenu wheel LEFT or RIGHT, once per detent and at most CV_TURN_MAX.
 * A turn of the tuner is the game's dial event, once. The click of the
 * push is SELECT, its long push BACK. A mode event of any position is
 * the game's mode event, once. A press and a release give 0.
 */
int cv_input_map(const cv_kernel_event_t *kev, cv_input_t *out);

#endif
