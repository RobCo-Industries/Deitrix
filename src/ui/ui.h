/*
 * The UI framework's core types: the theme, the layout, input events,
 * the drawing context and the screen interface. Pure code.
 */
#ifndef DX_UI_UI_H
#define DX_UI_UI_H

#include <stddef.h>
#include <stdint.h>

#include "platform/platform.h"

/* ---- Layout: the bands of the 320x240 screen ---------------------------- */

#define DX_HEADER_RULE 21  /* rule under the tab bar */
#define DX_BODY_TOP    22  /* first row of the body */
#define DX_BODY_BOTTOM 214 /* last row of the body */
#define DX_BODY_H      (DX_BODY_BOTTOM - DX_BODY_TOP + 1)
#define DX_FOOTER_RULE 215 /* rule over the key hint */
#define DX_FOOTER_Y    220 /* text row of the key hint */
#define DX_ROW_H       DX_FONT_H
#define DX_MAX_TABS    8
#define DX_TAB_NAME_MAX 5 /* letters in a tab label */

typedef struct dx_rect {
    int x, y, w, h;
} dx_rect_t;

/* ---- Theme -------------------------------------------------------------- */

typedef struct dx_theme {
    uint32_t fg;    /* active items, from the card's scheme */
    uint32_t dim;   /* inactive items: fg at 1/2 per channel */
    uint32_t faint; /* tracks and guides: fg at 1/4 per channel */
    uint32_t bg;    /* black */
} dx_theme_t;

dx_theme_t dx_theme_from_fg(uint32_t fg);

/* ---- Events ------------------------------------------------------------- */

enum {
    DX_UI_UP,
    DX_UI_DOWN,
    /*
     * The previous and the next sub-page. The submenu wheel sends them.
     * When the screen ignores a fresh one, the deny tone plays.
     */
    DX_UI_PAGE_PREV,
    DX_UI_PAGE_NEXT,
    DX_UI_SELECT,
    DX_UI_BACK, /* the long push of the list knob */
    DX_UI_MODE, /* the mode selector moved: value is its position */
    /*
     * One detent of the tuner: back, then clockwise. RADIO tunes a
     * station with them. Every other screen ignores them, and a fresh
     * ignored one plays the deny tone.
     */
    DX_UI_TUNE_DOWN,
    DX_UI_TUNE_UP,
};

/* The unit steps the UI takes from one turn event, at most. */
#define DX_TURN_MAX 8

typedef struct dx_ui_event {
    int type;      /* DX_UI_* */
    int repeat;    /* 1 for a further detent of one turn */
    int32_t value; /* DX_UI_MODE: the position. Else 0 */
} dx_ui_event_t;

/*
 * Navigation:
 * - The list knob's turn sends UP and DOWN, one per detent. Its click
 *   is SELECT, its long push BACK.
 * - The submenu wheel sends DX_UI_PAGE_PREV and DX_UI_PAGE_NEXT. At the
 *   top level of a tab they move between sub-tabs, and wrap at the
 *   ends. When the screen ignores a fresh one, the deny tone plays. The
 *   shell ignores BACK too.
 * - The wheel pages from every view. From a nested view it closes the
 *   view and moves the sub-tab. Only BACK goes back one level.
 * - The mode selector sends the mode event. It never reaches a screen:
 *   the shell shows the tab at the selector's position.
 * - The tuner sends DX_UI_TUNE_DOWN and DX_UI_TUNE_UP, one per detent.
 *   Only RADIO takes them. Elsewhere a fresh one plays the deny tone.
 * A screen returns DX_UI_LEVEL with an event that opens or closes a
 * level; the shell then swallows the further detents of that turn
 * (ui/latch.h). A screen with levels tests dx_ui_is_back(), so the long
 * push and the QEMU console's Backspace work the same.
 */

/* 1 for DX_UI_BACK, further detents too, else 0. */
int dx_ui_is_back(const dx_ui_event_t *ev);

/*
 * The direction of a list knob detent for a value: 1 for a detent
 * clockwise, -1 for one back, 0 for any other event. Further detents
 * count too. Clockwise is the next row in a list and the larger value in
 * an editor, so an editor asks this and never names UP or DOWN.
 */
int dx_ui_turn(const dx_ui_event_t *ev);

/*
 * The number of unit steps of a platform event, 0 for none, and in *out
 * the UI event of one step. A turn of the list knob is UP or DOWN, of
 * the submenu wheel PAGE_PREV or PAGE_NEXT, of the tuner TUNE_DOWN or
 * TUNE_UP: one step per detent, at most DX_TURN_MAX. The click of the
 * push is SELECT and its long push BACK, one step each. A mode event is
 * one step and keeps its value as it is: the shell judges it. A press,
 * a release, a system event, a slot event and anything unknown give 0.
 */
int dx_ui_translate(const dx_event_t *ev, dx_ui_event_t *out);

/* What an event handler returns: DX_UI_IGNORED, or DX_UI_HANDLED,
 * optionally with DX_UI_DIRTY to ask for a redraw. */
#define DX_UI_IGNORED 0u
#define DX_UI_HANDLED 1u
#define DX_UI_DIRTY   2u
/* Set with DX_UI_HANDLED when the event opened or closed a nested view.
 * The shell then swallows the further detents of that turn: see
 * ui/latch.h. */
#define DX_UI_LEVEL   4u
/* Set with DX_UI_HANDLED when the highlighted row of a list moved. With
 * UI sounds on FULL the shell then plays the scroll table. */
#define DX_UI_ROW_MOVED 8u
/* Set with DX_UI_HANDLED when a sub-tab moved. With UI sounds on FULL
 * the shell then plays the tab table. */
#define DX_UI_TAB_MOVED 16u
/* Set with DX_UI_HANDLED when the screen played the event's own table,
 * such as the tuner. The shell then plays no sound for the event. */
#define DX_UI_SOUNDED 32u
/* Set with DX_UI_HANDLED when the kernel's input state may have changed
 * without an event, as while a holotape ran. The shell then reads the
 * mode again. */
#define DX_UI_RESYNC 64u

/* ---- Tick arithmetic ---------------------------------------------------- */

/* The Pip-OS ABI: ticks_ms "wraps at 2^31 ... Measure the time from a to
 * b as (b - a) & 0x7FFFFFFF. Plain unsigned subtraction is wrong across
 * the wrap". Every comparison, difference or sum of tick values goes
 * through these helpers. */
#define DX_TICKS_MASK 0x7fffffffu
/* The longest interval a screen may schedule: one day, far below 2^30. */
#define DX_TICKS_MAX_MS 86400000u

/* The time from tick a to tick b, in 0 .. 2^31 - 1. */
uint32_t dx_ticks_since(uint32_t a, uint32_t b);
/* The tick `ms` after t, wrapped at 2^31. Never 0, since 0 means "no
 * wake": a sum that lands on 0 becomes 1. `ms` above DX_TICKS_MAX_MS is
 * cut to it. */
uint32_t dx_ticks_add(uint32_t t, uint32_t ms);
/* 1 when `wake` is at or before `now`, less than 2^30 ms in the past. A
 * wake further back reads as a future one: the loop checks often enough
 * that this never happens. */
int dx_ticks_due(uint32_t now, uint32_t wake);

/* ---- Drawing context ---------------------------------------------------- */

typedef struct dx_ctx {
    const dx_gfx_t *gfx;
    dx_theme_t theme;
    uint32_t now_ms;
} dx_ctx_t;

/* ---- Screens ------------------------------------------------------------ */

typedef struct dx_screen {
    const char *name;                       /* tab label, at most 5 letters */
    void (*enter)(void *st);                /* the tab becomes active */
    void (*leave)(void *st);
    unsigned (*event)(void *st, const dx_ui_event_t *ev);
    /* Called when its wake time passes. Returns the next wake time in
     * ticks, or 0 for none. May set DX_UI_DIRTY in *flags. Build the wake
     * time with dx_ticks_add(now_ms, ms), ms at most DX_TICKS_MAX_MS: the
     * tick counter wraps at 2^31, and the helper never returns 0. */
    uint32_t (*tick)(void *st, uint32_t now_ms, unsigned *flags);
    void (*draw)(void *st, const dx_ctx_t *ctx, dx_rect_t area); /* the body only */
    const char *(*hint)(void *st); /* footer text, or NULL for the default */
    void *st;
} dx_screen_t;

/* ---- Sounds ------------------------------------------------------------- */

enum { DX_SND_NONE, DX_SND_MOVE, DX_SND_SELECT, DX_SND_BACK, DX_SND_DENY };

/* 0 turns every UI sound off. */
#define DX_UI_SOUND 1

/* Plays a short tone for a DX_SND_*, unless DX_UI_SOUND is 0, the
 * owner turned UI sounds off, or the radio holds the voice. */
void dx_ui_sound(int snd);
/* The same tone as a play of `kind`, a DX_SOUND_* value, under the same
 * gates. dx_ui_sound plays it as DX_SOUND_SFX. */
void dx_ui_sound_as(int snd, uint32_t kind);

/* The values of the "UI sounds" setting. FULL plays tables for a mode
 * change, a sub-tab move, a row move, a select and a back, on a kernel where dx_sfx_full says yes. Elsewhere
 * it plays the tones of ON. FULL_HUM plays as FULL, with the hum under
 * the tables while the radio is off and no tape runs. */
enum { DX_UI_SOUND_OFF, DX_UI_SOUND_ON, DX_UI_SOUND_FULL, DX_UI_SOUND_FULL_HUM };

/* The setting, a DX_UI_SOUND_*: OFF turns UI sounds off. ON at
 * start. Another value counts as ON. */
void dx_ui_sound_enable(int level);

/* 1 when UI sounds are on: DX_UI_SOUND and the owner's setting. */
int dx_ui_sound_enabled(void);

/* 1 when the setting is FULL_HUM. */
int dx_ui_sound_hum(void);

/*
 * The shell's sound for an event, from dx_ui_sound_for and whether the
 * mode changed. With FULL a MOVE plays the mode table when the mode
 * changed, else the tab table with DX_UI_TAB_MOVED in `result`, else
 * the scroll table with DX_UI_ROW_MOVED. A select plays the select
 * table and a back the highlight table. Every other case, deny
 * included, and a table that cannot play, goes to dx_ui_sound. With
 * DX_UI_SOUNDED in `result` it plays nothing.
 */
void dx_ui_sound_event(int snd, unsigned result, int tab_changed);
/* The table dx_ui_sound_event plays on FULL, a DX_SFX_ID_*, or -1 for
 * the tone. */
int dx_ui_sound_table(int snd, unsigned result, int tab_changed);
/* Plays table `id`, a DX_SFX_ID_*, when the setting is FULL and the
 * radio does not block UI sounds. 1 when it started, else 0: the caller
 * then leaves the event's sound to the shell. */
int dx_ui_sound_play(int id);

/* The "UI sounds" row. The value after `level` for one press: OFF, ON,
 * FULL, FULL_HUM and round when `full` is 1, else OFF and ON. */
int dx_ui_sound_next(int level, int full);
/* The word the row shows. A saved FULL or FULL_HUM reads "On" when
 * `full` is 0. */
const char *dx_ui_sound_label(int level, int full);

/*
 * Pip-OS has one voice, and a tone replaces the sound that plays. So
 * while the radio plays, it blocks UI sounds: a tab change does not cut
 * the radio. 1 blocks, 0 lets them play again.
 */
void dx_ui_sound_block(int blocked);

/*
 * The sound for an event's outcome: MOVE for a tab change, SELECT or
 * BACK when the screen handled one, MOVE when it handled another key
 * and asked for a redraw, DENY when it ignored UP, DOWN, SELECT, BACK,
 * PAGE_PREV, PAGE_NEXT, TUNE_DOWN or TUNE_UP on a fresh press, else
 * none.
 */
int dx_ui_sound_for(const dx_ui_event_t *ev, unsigned result, int tab_changed);

/* ---- Text helpers ------------------------------------------------------- */

int dx_strlen(const char *s);

/* The width in pixels of text at a scale. */
int dx_text_width(const char *text, int scale);

/*
 * Draws at most `cols` characters of s at scale 1. When s is longer,
 * draws cols - 1 characters and the cut marker '~'. Returns the
 * characters drawn.
 */
int dx_text_cut(const dx_ctx_t *ctx, int x, int y, const char *s, int cols, uint32_t fg,
                uint32_t bg);

/* Writes v in decimal, NUL-terminated, returns the length. buf holds 12. */
int dx_itoa(int32_t v, char *buf);

/* Draws a vertical scroll bar in the rect: a faint track and a thumb
 * for `visible` of `total` rows from `first`. Nothing when all fit. */
void dx_scrollbar(const dx_ctx_t *ctx, dx_rect_t r, int first, int visible, int total);

#define DX_SCROLLBAR_W 4

#endif
