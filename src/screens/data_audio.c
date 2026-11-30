/*
 * The audio page of DATA's SETTINGS: one gauge for each kind of sound,
 * from ABI 1.6. A push on the Audio row opens it. Pip-OS holds the
 * levels: the page reads them when it opens, and each step sets one at
 * once with dx_plat_level_set. The autosave stores them later; the page
 * never writes the card. A push on a row starts adjusting it, and the
 * list knob then steps its level. Each event the page takes logs one
 * "deitrix: audio ..." line before the redraw, so the QEMU tests can
 * follow it.
 */
#include "screens/data_view.h"

#include "screens/radio_screen.h"
#include "services/services.h"
#include "ui/frame.h"

#define PAD_L   12 /* as the gauge rows' labels */
#define MARK_X  2  /* the adjust mark, left of the label */
#define LOG_CAP 80 /* the open line with four levels of 100 is 63 */

/* The rows, in order, with the kind each one sets. */
static const struct {
    uint32_t kind;
    const char *key;   /* in the log lines */
    const char *label;
    const char *note;  /* the line under the rows */
} rows[DX_DATA_AUDIO_ROWS] = {
    { DX_SOUND_RADIO, "radio", "Radio tunes", "Stations that play a tune" },
    { DX_SOUND_SFX, "sfx", "Effects", "Keys, tapes, tuner and boot sounds" },
    { DX_SOUND_RECORDINGS, "recordings", "Recordings", "Recorded stations and tapes" },
    { DX_SOUND_GAMES, "games", "Games", "Holotape games" },
};

#define NOTE_ADJUST "Turn to set the level. Push when done."

static int is_open;
static int adjusting;
static int row;
static int32_t levels[DX_DATA_AUDIO_ROWS];

/* "deitrix: audio <a><b><sep><n>", the number left out when sep is NULL. */
static void log_line(const char *a, const char *b, const char *sep, int32_t n)
{
    char line[LOG_CAP];
    dx_sb_t sb;

    dx_sb_init(&sb, line, sizeof(line));
    dx_sb_str(&sb, "deitrix: audio ");
    dx_sb_str(&sb, a);
    dx_sb_str(&sb, b);
    if (sep != NULL) {
        dx_sb_str(&sb, sep);
        dx_sb_int(&sb, n);
    }
    dx_sb_char(&sb, '\n');
    dx_plat_log(line);
}

int dx_data_audio_there(void)
{
    dx_sysinfo_t si;

    return dx_plat_sysinfo(&si) == 0 && si.abi_version >= DX_ABI_1_6;
}

int dx_data_audio_is_open(void)
{
    return is_open;
}

int dx_data_audio_adjusting(void)
{
    return is_open && adjusting;
}

unsigned dx_data_audio_open(void)
{
    char line[LOG_CAP];
    dx_sb_t sb;
    int32_t read[DX_DATA_AUDIO_ROWS];
    int i;

    if (!dx_data_audio_there()) {
        return DX_UI_IGNORED;
    }
    for (i = 0; i < DX_DATA_AUDIO_ROWS; i++) {
        read[i] = dx_plat_level(rows[i].kind);
        if (read[i] < 0) {
            return DX_UI_IGNORED;
        }
    }
    dx_sb_init(&sb, line, sizeof(line));
    dx_sb_str(&sb, "deitrix: audio open");
    for (i = 0; i < DX_DATA_AUDIO_ROWS; i++) {
        levels[i] = read[i];
        dx_sb_char(&sb, ' ');
        dx_sb_str(&sb, rows[i].key);
        dx_sb_char(&sb, '=');
        dx_sb_int(&sb, read[i]);
    }
    dx_sb_char(&sb, '\n');
    dx_plat_log(line);
    is_open = 1;
    adjusting = 0;
    row = 0;
    return DX_UI_HANDLED | DX_UI_DIRTY;
}

void dx_data_audio_close(void)
{
    is_open = 0;
    adjusting = 0;
}

static unsigned move(int step)
{
    int to = row + step;

    if (to < 0 || to >= DX_DATA_AUDIO_ROWS) {
        log_line("end row=", rows[row].key, NULL, 0);
        return DX_UI_IGNORED;
    }
    row = to;
    log_line("row=", rows[row].key, NULL, 0);
    return DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_ROW_MOVED;
}

/* The next multiple of the step up or down, inside 0 to 100. */
static int32_t level_step(int32_t v, int up)
{
    if (up) {
        v = (v / DX_DATA_LEVEL_STEP + 1) * DX_DATA_LEVEL_STEP;
    } else {
        v = ((v + DX_DATA_LEVEL_STEP - 1) / DX_DATA_LEVEL_STEP - 1) * DX_DATA_LEVEL_STEP;
    }
    return v < 0 ? 0 : v > DX_VOLUME_MAX ? DX_VOLUME_MAX : v;
}

/* A turn while adjusting: one step of the row's level, clockwise up.
 * Always handled, so the shell plays no deny tone of its own. A step
 * that changed the level plays the move tone as a play of the row's
 * kind, after the set, so the user hears the new level. */
static unsigned step(const dx_ui_event_t *ev)
{
    int32_t v = level_step(levels[row], dx_ui_turn(ev) > 0);
    int32_t rc;

    if (v == levels[row]) {
        log_line("refused ", rows[row].key, "=", levels[row]);
        if (!ev->repeat) {
            dx_ui_sound(DX_SND_DENY);
        }
        return DX_UI_HANDLED;
    }
    rc = dx_plat_level_set(rows[row].kind, (uint32_t)v);
    if (rc < 0) {
        log_line("failed ", rows[row].key, " rc=", rc);
        if (!ev->repeat) {
            dx_ui_sound(DX_SND_DENY);
        }
        return DX_UI_HANDLED;
    }
    levels[row] = v;
    dx_autosave_note_levels();
    /* The line goes out before the tone starts, so a test sees the
     * audio trace after it. */
    log_line("", rows[row].key, "=", v);
    dx_ui_sound_as(DX_SND_MOVE, rows[row].kind);
    return DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_SOUNDED;
}

unsigned dx_data_audio_event(const dx_ui_event_t *ev)
{
    switch (ev->type) {
    case DX_UI_UP:
    case DX_UI_DOWN:
        if (adjusting) {
            return step(ev);
        }
        return move(dx_ui_turn(ev));
    case DX_UI_SELECT:
    case DX_UI_BACK:
        if (ev->repeat) {
            log_line("idle", "", NULL, 0);
            return DX_UI_HANDLED;
        }
        if (adjusting) {
            /* The push and the long push end adjusting. */
            adjusting = 0;
            log_line("done ", rows[row].key, NULL, 0);
            return DX_UI_HANDLED | DX_UI_DIRTY;
        }
        if (ev->type == DX_UI_SELECT) {
            adjusting = 1;
            log_line("adjust ", rows[row].key, NULL, 0);
            return DX_UI_HANDLED | DX_UI_DIRTY;
        }
        /* The long push on a row closes the page. */
        dx_data_audio_close();
        log_line("closed", "", NULL, 0);
        return DX_UI_HANDLED | DX_UI_DIRTY;
    default:
        log_line("idle", "", NULL, 0);
        return DX_UI_IGNORED;
    }
}

void dx_data_audio_draw(const dx_ctx_t *ctx, dx_rect_t r)
{
    const dx_theme_t *t = &ctx->theme;
    int y = r.y + DX_DATA_AUDIO_RULE_DY;
    int i;

    ctx->gfx->text(r.x + PAD_L, r.y + DX_DATA_AUDIO_TITLE_DY, "AUDIO", t->fg, DX_COLOR_NONE, 1);
    ctx->gfx->line(r.x, y, r.x + r.w - 1, y, t->faint);
    for (i = 0; i < DX_DATA_AUDIO_ROWS; i++) {
        int ry = r.y + DX_DATA_AUDIO_ROWS_DY + i * DX_ROW_H;

        dx_radio_gauge_row(ctx, r, ry, rows[i].label, (int)levels[i], i == row);
        if (adjusting && i == row) {
            ctx->gfx->text(r.x + MARK_X, ry, ">", t->bg, t->fg, 1);
        }
    }
    ctx->gfx->text(r.x + PAD_L, r.y + DX_DATA_AUDIO_NOTE_DY, adjusting ? NOTE_ADJUST : rows[row].note,
                   t->dim, DX_COLOR_NONE, 1);
}

const char *dx_data_audio_hint(void)
{
    return adjusting ? "TURN: level  PUSH: done" : "TURN: move  PUSH: adjust  HOLD: back";
}
