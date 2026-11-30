/* The RADIO tab's layout and state, for the host tests. */
#ifndef DX_SCREENS_RADIO_SCREEN_H
#define DX_SCREENS_RADIO_SCREEN_H

#include "ui/grid.h"
#include "ui/ui.h"

/* The layout of the body, from its top. */
#define DX_RADIO_LIST_DY   DX_GRID_TOP /* the stations, one row each */
#define DX_RADIO_LIST_ROWS 6   /* DX_STATIONS_MAX */
#define DX_RADIO_RULE1_DY  106 /* a faint rule over the now playing block */
#define DX_RADIO_NOW_DY    112 /* its two rows */

/* Forgets the selection: the next frame or key takes it from the
 * settings' last station again. The ROM never calls it. */
void dx_radio_screen_reset(void);

#endif
