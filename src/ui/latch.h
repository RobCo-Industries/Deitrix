/*
 * The rule of a turn of several detents, one for every tab. A fresh
 * step that changes the level (a screen opens or closes a nested view)
 * latches its event. The further detents of that turn are then
 * swallowed until the next fresh event, so a turn back of the submenu
 * wheel that closed a view does not go on to change the sub-tab. The
 * shell applies it in dx_app_route(), so no screen has to. Further
 * detents that do not follow a level change still reach the screen: UP
 * and DOWN in lists and text, and value changes.
 */
#ifndef DX_UI_LATCH_H
#define DX_UI_LATCH_H

#include "ui/ui.h"

typedef struct dx_latch {
    int on;  /* 1 while the further detents of key are swallowed */
    int key; /* DX_UI_* of the step that changed the level */
} dx_latch_t;

/* Clears the latch, with no key pressed yet. */
void dx_latch_init(dx_latch_t *l);

/* 1 when the event is a further detent of the latched event. A fresh
 * event clears the latch first. A screen still opens or closes a level
 * on a fresh event only. */
int dx_latch_swallow(dx_latch_t *l, const dx_ui_event_t *ev);

/* Latches the event of a fresh step whose result has DX_UI_LEVEL, or
 * that changed the tab. */
void dx_latch_note(dx_latch_t *l, const dx_ui_event_t *ev, unsigned result, int tab_changed);

#endif
