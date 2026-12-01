/*
 * The RADIO tab: the control panel of the radio service. The stations
 * of RADIO.INI in a list and a block that tells what plays. UP and DOWN
 * walk one cursor through the stations. The tuner moves the cursor one
 * station per detent and tunes that station at once. With no stations
 * the tab takes no control and the footer shows the shell's hint. The
 * volume and UI sounds live on DATA's audio page.
 *
 * Changes go through the service and the settings' setter, which
 * counts a change; the autosave writes DEITRIX.SAV. Each key the tab
 * takes logs one "deitrix: radio ..." line before the redraw, so the
 * QEMU tests can follow it.
 */
#include "screens/screens.h"
#include "screens/radio_screen.h"

#include "content.h"
#include "services/services.h"
#include "ui/frame.h"
#include "ui/list.h"

#define PAD_L    12 /* as the list's label */
#define LOG_CAP  64 /* "deitrix: radio shows Cannot play ", a name of 20, "\n" */
#define MARK     "ON AIR"

static int sel = -1; /* the cursor on a station; -1 before the first use or with no stations */

/* 1 once the current key logged its line. */
static int logged;

/* The station the last frame showed: see log_shown. */
static int shown = -1;

#define SHOWN_ITEM (-100) /* log_shown's key while an audio item plays */

static char shown_file[DX_NAME83_SIZE]; /* the item the last frame showed */

void dx_radio_screen_reset(void)
{
    sel = -1;
    shown = -1;
}

static int station_count(const dx_radio_t *r)
{
    return r->load.status == DX_LOAD_OK ? r->count : 0;
}

/* Takes the cursor from the last station at the first use, and keeps
 * it on a station: the ROM loads once, the host tests load often. With
 * no stations there is no cursor. */
static void sync(const dx_radio_t *r)
{
    int n = station_count(r);

    if (n == 0) {
        sel = -1;
        return;
    }
    if (sel < 0) {
        int i = dx_radio_find(r, dx_content_settings()->last_station);

        sel = i < 0 ? 0 : i;
    }
    if (sel >= n) {
        sel = n - 1;
    }
}

static void log_line(const char *what, int32_t n)
{
    char line[LOG_CAP];
    dx_sb_t sb;

    dx_sb_init(&sb, line, sizeof(line));
    dx_sb_str(&sb, "deitrix: radio ");
    dx_sb_str(&sb, what);
    if (n >= 0) {
        dx_sb_int(&sb, n);
    }
    dx_sb_char(&sb, '\n');
    dx_plat_log(line);
    logged = 1;
}

/* ---- Keys ---------------------------------------------------------------- */

static unsigned move(const dx_radio_t *r, int step)
{
    int to = sel + step;

    if (to < 0 || to >= station_count(r)) {
        log_line("end row=", sel);
        return DX_UI_IGNORED;
    }
    sel = to;
    log_line("row=", sel);
    return DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_ROW_MOVED;
}

/* SELECT on a station: start it, or stop it when it plays. It starts
 * at once, or after the tuner sound: with UI sounds on Full the tuner
 * sound marks both. It plays while the radio
 * is off, after the stop lifted the radio's block on UI sounds and
 * before the tuning state sets it again, so the block never lifts for
 * another sound. The station then starts from the radio's tick. */
static unsigned station_select(const dx_radio_t *r)
{
    const dx_station_t *s = &r->stations[sel];
    unsigned sounded = 0;
    int rc;

    if (dx_radio_current() == sel) {
        log_line("off", -1);
        dx_radio_stop();
        return DX_UI_HANDLED | DX_UI_DIRTY |
               (dx_ui_sound_play(DX_SFX_ID_TUNER) ? DX_UI_SOUNDED : 0u);
    }
    /* The line goes out before the sound starts, so a test sees the
     * audio trace after it. */
    log_line("station=", s->number);
    dx_settings_set_station(dx_content_settings(), s->number);
    dx_radio_stop();
    /* A station stops the hum: the tuner sound plays plain, so the
     * tuning state still sees its end. */
    dx_hum_halt();
    if (dx_ui_sound_play(DX_SFX_ID_TUNER)) {
        sounded = DX_UI_SOUNDED;
        rc = dx_radio_tune(sel, dx_plat_ticks());
    } else {
        rc = dx_radio_play(sel, 0);
    }
    if (rc != 0) {
        dx_plat_log("deitrix: radio cannot play\n");
    }
    return DX_UI_HANDLED | DX_UI_DIRTY | sounded;
}

/* A tuner detent: the cursor moves one station and that station tunes.
 * The station always goes through the tuning state, so the stations a spin
 * passes open nothing: only the one it ends on starts, from the radio's
 * tick. The station on air, or the one that waits to start, is left
 * alone. The ends stop the cursor. */
static unsigned tune_step(const dx_radio_t *r, int step)
{
    int n = station_count(r);
    int to = sel + step;
    unsigned sounded = 0;

    if (to < 0 || to >= n) {
        log_line("end row=", sel);
        return DX_UI_IGNORED;
    }
    sel = to;
    if (dx_radio_current() == sel) {
        log_line("row=", sel);
        return DX_UI_HANDLED | DX_UI_DIRTY;
    }
    log_line("station=", r->stations[sel].number);
    dx_settings_set_station(dx_content_settings(), r->stations[sel].number);
    dx_radio_stop();
    dx_hum_halt();
    if (dx_ui_sound_play(DX_SFX_ID_TUNER)) {
        sounded = DX_UI_SOUNDED;
    }
    if (dx_radio_tune(sel, dx_plat_ticks()) != 0) {
        dx_plat_log("deitrix: radio cannot play\n");
    }
    return DX_UI_HANDLED | DX_UI_DIRTY | sounded;
}

static unsigned event(void *st, const dx_ui_event_t *ev)
{
    const dx_radio_t *r = dx_content_radio();
    int page = ev->type == DX_UI_PAGE_PREV || ev->type == DX_UI_PAGE_NEXT;
    unsigned res = DX_UI_IGNORED;

    (void)st;
    logged = 0;
    sync(r);
    if (sel < 0) {
        /* No stations: the tab takes no event. */
    } else if (ev->type == DX_UI_UP || ev->type == DX_UI_DOWN) {
        res = move(r, ev->type == DX_UI_UP ? -1 : 1);
    } else if (ev->type == DX_UI_TUNE_DOWN || ev->type == DX_UI_TUNE_UP) {
        res = tune_step(r, ev->type == DX_UI_TUNE_DOWN ? -1 : 1);
    } else if (ev->type == DX_UI_SELECT && !ev->repeat) {
        res = station_select(r);
    }
    if (!logged && !page) {
        /* A key that changed nothing. A test waits for this line to know
         * the frame before it is on screen. A page event logs nothing:
         * the screen always ignores it. */
        log_line("idle", -1);
    }
    return res;
}

/* ---- Drawing ------------------------------------------------------------- */

static void station_row(void *user, int index, dx_row_t *out)
{
    const dx_radio_t *r = user;
    const dx_station_t *s = &r->stations[index];

    out->label = s->name;
    out->value = dx_radio_current() == index ? MARK : NULL;
    out->flags = s->playable ? 0u : DX_ROW_DISABLED;
}

/* The station's kind in plain words, from RADIO.INI's kind. */
static const char *kind_words(const dx_station_t *s)
{
    return s->kind == DX_KIND_PCM ? "recording" : "tune";
}

/* The station the last frame showed: its index, -1 for off, -2 - i for
 * station i that could not play. Off at start, so a first frame that
 * shows off logs nothing. A frame that shows another logs
 * "deitrix: radio shows <line>", so a target test can read what the tab
 * shows. The line goes out just before the present. */

static void log_shown(int key, const char *what, const char *name)
{
    char line[LOG_CAP];
    dx_sb_t sb;

    if (key == shown) {
        return;
    }
    shown = key;
    dx_sb_init(&sb, line, sizeof(line));
    dx_sb_str(&sb, "deitrix: radio shows ");
    dx_sb_str(&sb, what);
    dx_sb_str(&sb, name);
    dx_sb_char(&sb, '\n');
    dx_plat_log(line);
}

static void draw_now(const dx_radio_t *r, const dx_ctx_t *ctx, dx_rect_t area)
{
    const dx_theme_t *t = &ctx->theme;
    int y = area.y + DX_RADIO_NOW_DY;
    int cur = dx_radio_current();
    int bad = dx_radio_failed();
    char a[44];
    dx_sb_t sb;

    if (dx_voice_state() == DX_VOICE_PLAYING) {
        const char *file = dx_voice_file();

        ctx->gfx->text(area.x + PAD_L, y, "Playing tape", t->fg, DX_COLOR_NONE, 1);
        dx_text_cut(ctx, area.x + PAD_L, y + DX_ROW_H, dx_voice_title(),
                    (area.w - PAD_L - 4) / DX_FONT_W, t->dim, DX_COLOR_NONE);
        if (shown == SHOWN_ITEM && !dx_str_eq(shown_file, file)) {
            shown = -1; /* another item: the line goes out again */
        }
        dx_str_cut(shown_file, sizeof(shown_file), file, dx_str_len(file));
        log_shown(SHOWN_ITEM, "Playing tape ", file);
        return;
    }
    if (cur >= 0 && cur < station_count(r)) {
        dx_sb_init(&sb, a, sizeof(a));
        dx_sb_str(&sb, "Playing ");
        dx_sb_str(&sb, r->stations[cur].name);
        ctx->gfx->text(area.x + PAD_L, y, a, t->fg, DX_COLOR_NONE, 1);
        ctx->gfx->text(area.x + PAD_L, y + DX_ROW_H, kind_words(&r->stations[cur]), t->dim,
                       DX_COLOR_NONE, 1);
        log_shown(cur, "Playing ", r->stations[cur].name);
    } else if (bad >= 0 && bad < station_count(r)) {
        const dx_station_t *s = &r->stations[bad];

        ctx->gfx->text(area.x + PAD_L, y, "Station has nothing to play.", t->fg, DX_COLOR_NONE,
                       1);
        if (s->file_load.status != DX_LOAD_OK) {
            dx_file_reason(&s->file_load, s->file, a, sizeof(a));
        } else {
            dx_sb_init(&sb, a, sizeof(a));
            dx_sb_str(&sb, s->file);
            dx_sb_str(&sb, " did not play");
        }
        ctx->gfx->text(area.x + PAD_L, y + DX_ROW_H, a, t->dim, DX_COLOR_NONE, 1);
        log_shown(-2 - bad, "Cannot play ", s->name);
    } else {
        ctx->gfx->text(area.x + PAD_L, y, "Radio off.", t->dim, DX_COLOR_NONE, 1);
        log_shown(-1, "Off", "");
    }
}

static void draw_empty(const dx_radio_t *r, const dx_ctx_t *ctx, dx_rect_t area)
{
    char reason[40];
    int y = area.y + DX_RADIO_LIST_DY + (DX_RADIO_LIST_ROWS * DX_ROW_H - DX_ROW_H) / 2;

    dx_text_centered(ctx, y - DX_ROW_H / 2, "No stations on the card.", ctx->theme.fg, 1);
    if (r->load.status != DX_LOAD_OK) {
        dx_file_reason(&r->load, "RADIO.INI", reason, sizeof(reason));
        dx_text_centered(ctx, y + DX_ROW_H, reason, ctx->theme.dim, 1);
    }
}

static void draw(void *st, const dx_ctx_t *ctx, dx_rect_t area)
{
    const dx_radio_t *r = dx_content_radio();
    dx_list_t l;
    int y;

    (void)st;
    sync(r);
    if (station_count(r) == 0) {
        draw_empty(r, ctx, area);
    } else {
        dx_list_init(&l, station_count(r), DX_RADIO_LIST_ROWS, station_row, (void *)r, NULL);
        l.sel = sel;
        dx_list_draw(&l, ctx,
                     (dx_rect_t){ area.x, area.y + DX_RADIO_LIST_DY, area.w,
                                  DX_RADIO_LIST_ROWS * DX_ROW_H });
    }
    y = area.y + DX_RADIO_RULE1_DY;
    ctx->gfx->line(area.x, y, area.x + area.w - 1, y, ctx->theme.faint);
    draw_now(r, ctx, area);
}

static const char *hint(void *st)
{
    const dx_radio_t *r = dx_content_radio();

    (void)st;
    sync(r);
    if (sel < 0) {
        return NULL; /* no stations: the shell's hint */
    }
    if (dx_radio_current() == sel) {
        return "TURN: move  TUNER: tune  PUSH: stop";
    }
    return "TURN: move  TUNER: tune  PUSH: play";
}

const dx_screen_t dx_screen_radio = {
    "RADIO", NULL, NULL, event, NULL, draw, hint, NULL,
};
