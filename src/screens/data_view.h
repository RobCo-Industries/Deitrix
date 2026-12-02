/*
 * The DATA tab's parts: data.c holds the sub-tabs and NOTES,
 * data_tapes.c the holotape launcher, data_clock.c the clock and its
 * setter, data_settings.c the settings list and data_audio.c its audio
 * page. Each part has the same hooks; data.c calls the active one.
 */
#ifndef DX_SCREENS_DATA_VIEW_H
#define DX_SCREENS_DATA_VIEW_H

#include "ui/grid.h"
#include "ui/ui.h"

/* Offsets from the top of the area under the sub-tabs. */
#define DX_DATA_LIST_DY DX_GRID_GAP

/* Clears the whole tab, for the host tests. */
void dx_data_reset(void);

/* A centred dim message in r, and a second line when b is not NULL. */
void dx_data_message(const dx_ctx_t *ctx, dx_rect_t r, const char *a, const char *b);

/* Logs line once: again only after it changed or the log was reset. */
void dx_data_log(const char *line);

/* Forgets the last line: the next frame logs its line again. */
void dx_data_log_reset(void);

/* TAPES. */
void dx_data_tapes_reset(void);
void dx_data_tapes_enter(void); /* reads the listing */
void dx_data_tapes_leave(void); /* drops the result line */
unsigned dx_data_tapes_event(const dx_ui_event_t *ev);
void dx_data_tapes_draw(const dx_ctx_t *ctx, dx_rect_t r);
const char *dx_data_tapes_hint(void);
/* While an audio item plays: wakes every 250 ms and asks for a frame
 * when the second of its place changed. 0 when none plays. */
uint32_t dx_data_tapes_tick(uint32_t now_ms, unsigned *flags);

/* CLOCK. */
void dx_data_clock_reset(void);
void dx_data_clock_leave(void); /* closes the setter, drops the status line */
int dx_data_clock_nested(void); /* 1 while the setter is open */
unsigned dx_data_clock_event(const dx_ui_event_t *ev);
uint32_t dx_data_clock_tick(uint32_t now_ms, unsigned *flags);
void dx_data_clock_draw(const dx_ctx_t *ctx, dx_rect_t r);
const char *dx_data_clock_hint(void);

/* SETTINGS: a list with two rows: Audio, that opens the audio page, and
 * Tape autorun, that a push steps between On and Off. */
void dx_data_settings_reset(void);
void dx_data_settings_leave(void); /* closes the audio page */
int dx_data_settings_nested(void); /* 1 while the audio page is open */
unsigned dx_data_settings_event(const dx_ui_event_t *ev);
void dx_data_settings_draw(const dx_ctx_t *ctx, dx_rect_t r);
const char *dx_data_settings_hint(void);

/*
 * The audio page: the master volume, one gauge for each kind of sound
 * from ABI 1.6, and UI sounds. Pip-OS holds the levels and the master:
 * the page reads the levels when it opens and the master for each frame
 * and step, and each step sets one at once. A push on a gauge row starts
 * adjusting it; the list knob then steps its level. A push on UI sounds
 * steps that setting.
 */
/* A step moves to the next multiple of this. */
#define DX_DATA_LEVEL_STEP 5
/* The page, from the top of the area under the sub-tabs. */
#define DX_DATA_AUDIO_TITLE_DY 4   /* "AUDIO", as an open note's title */
#define DX_DATA_AUDIO_RULE_DY  22  /* a faint rule under it */
#define DX_DATA_AUDIO_ROWS_DY  28  /* six rows, one under the other */
#define DX_DATA_AUDIO_ROWS     6   /* Volume, the four levels, UI sounds */
#define DX_DATA_AUDIO_LEVELS   4
#define DX_DATA_AUDIO_NOTE_DY  132 /* the selected row's line, 8 px under the rows */

/* 1 when the kernel has the level calls, else 0. Without them the page
 * shows Volume and UI sounds only. */
int dx_data_audio_there(void);
/* 1 while the page is open. */
int dx_data_audio_is_open(void);
/* 1 while a row is being adjusted. */
int dx_data_audio_adjusting(void);
/* Reads the four levels and opens the page on Volume. Opens with Volume
 * and UI sounds only when the calls are not there or a read fails. */
unsigned dx_data_audio_open(void);
/* Closes the page and ends adjusting. Logs nothing. */
void dx_data_audio_close(void);
/* One event of the open page. Logs one line for each event. */
unsigned dx_data_audio_event(const dx_ui_event_t *ev);
/* Draws the open page into the area under the sub-tabs. */
void dx_data_audio_draw(const dx_ctx_t *ctx, dx_rect_t r);
const char *dx_data_audio_hint(void);

#endif
