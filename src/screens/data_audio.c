/*
 * The audio page of DATA's SETTINGS. A push on the Audio row opens it.
 * Its rows: Volume, the master; one gauge for each kind of sound, from
 * ABI 1.6; UI sounds. Without the level calls, or when a read fails at
 * the open, it shows Volume and UI sounds only.
 *
 * Pip-OS holds the levels: the page reads them when it opens, and each
 * step sets one at once with dx_plat_level_set. Pip-OS also owns the
 * master, which the volume wheel moves by itself: the page keeps no copy
 * of it and reads dx_plat_master for each frame and each step, or the
 * settings' copy before ABI 1.6. A wheel turn marks the shell's frame
 * dirty, so the Volume row follows it in the same step. The autosave
 * stores the levels later; the page never writes the card. A push on a
 * gauge row starts adjusting it, and the list knob then steps its level.
 * A push on UI sounds steps that setting. Each event the page takes logs
 * one "deitrix: audio ..." line before the redraw, so the QEMU tests can
 * follow it.
 */
#include "screens/data_view.h"

#include "content.h"
#include "services/services.h"
#include "ui/frame.h"
#include "ui/gauge.h"

#define PAD_L   12 /* as the gauge rows' labels */
#define PAD_R   4  /* the value's right edge */
#define BAR_X   108 /* the gauge's bar */
#define GAP     8  /* between the label and the bar */
#define MARK_X  2  /* the adjust mark, left of the label */
#define LOG_CAP 80 /* the open line with every value at 100 is 74 */

enum { ROW_VOLUME, ROW_RADIO, ROW_SFX, ROW_RECORDINGS, ROW_GAMES, ROW_SOUND };

/* The rows, in order. The four levels set the kind of their row. */
static const struct {
    uint32_t kind;
    const char *key;   /* in the log lines */
    const char *label;
    const char *note;  /* the line under the rows */
} rows[DX_DATA_AUDIO_ROWS] = {
    { 0, "volume", "Volume", "Every sound of the device" },
    { DX_SOUND_RADIO, "radio", "Radio tunes", "Stations that play a tune" },
    { DX_SOUND_SFX, "sfx", "Effects", "Keys, tapes, tuner and boot sounds" },
    { DX_SOUND_RECORDINGS, "recordings", "Recordings", "Recorded stations and tapes" },
    { DX_SOUND_GAMES, "games", "Games", "Holotape games" },
    { 0, "sound", "UI sounds", "Tones and sounds of the controls" },
};

/* The rows shown without the level calls. */
static const int short_rows[] = { ROW_VOLUME, ROW_SOUND };

#define NOTE_ADJUST "Turn to set the level. Push when done."

static int is_open;
static int adjusting;
static int at;      /* the selected place in shown[] */
static int count;   /* rows shown */
static int shown[DX_DATA_AUDIO_ROWS];
static int32_t levels[DX_DATA_AUDIO_ROWS]; /* by row; the four levels only */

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

/* The master in force: Pip-OS's from ABI 1.6, else the settings' copy. */
static int32_t master(void)
{
    int32_t v = dx_plat_master();

    return v >= 0 ? v : (int32_t)dx_content_settings()->volume;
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

/* 1 when all four levels read, into levels[]. */
static int read_levels(void)
{
    int i;

    if (!dx_data_audio_there()) {
        return 0;
    }
    for (i = ROW_RADIO; i <= ROW_GAMES; i++) {
        levels[i] = dx_plat_level(rows[i].kind);
        if (levels[i] < 0) {
            return 0;
        }
    }
    return 1;
}

unsigned dx_data_audio_open(void)
{
    char line[LOG_CAP];
    dx_sb_t sb;
    int i;

    count = 0;
    if (read_levels()) {
        for (i = 0; i < DX_DATA_AUDIO_ROWS; i++) {
            shown[count++] = i;
        }
    } else {
        for (i = 0; i < (int)(sizeof(short_rows) / sizeof(short_rows[0])); i++) {
            shown[count++] = short_rows[i];
        }
    }
    dx_sb_init(&sb, line, sizeof(line));
    dx_sb_str(&sb, "deitrix: audio open volume=");
    dx_sb_int(&sb, master());
    for (i = 0; i < count; i++) {
        int k = shown[i];

        if (k >= ROW_RADIO && k <= ROW_GAMES) {
            dx_sb_char(&sb, ' ');
            dx_sb_str(&sb, rows[k].key);
            dx_sb_char(&sb, '=');
            dx_sb_int(&sb, levels[k]);
        }
    }
    dx_sb_char(&sb, '\n');
    dx_plat_log(line);
    is_open = 1;
    adjusting = 0;
    at = 0;
    return DX_UI_HANDLED | DX_UI_DIRTY;
}

void dx_data_audio_close(void)
{
    is_open = 0;
    adjusting = 0;
}

static unsigned move(int step)
{
    int to = at + step;

    if (to < 0 || to >= count) {
        log_line("end row=", rows[shown[at]].key, NULL, 0);
        return DX_UI_IGNORED;
    }
    at = to;
    log_line("row=", rows[shown[at]].key, NULL, 0);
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

/* A refused or failed step: the deny tone once, for a fresh detent. */
static unsigned deny(const dx_ui_event_t *ev)
{
    if (!ev->repeat) {
        dx_ui_sound(DX_SND_DENY);
    }
    return DX_UI_HANDLED;
}

/* A turn while adjusting Volume: one step of the master from the level
 * in force now, clockwise up. Both saves follow. The shell plays its move
 * tone after, at the new level. */
static unsigned master_step(const dx_ui_event_t *ev)
{
    int32_t cur = master();
    int32_t v = level_step(cur, dx_ui_turn(ev) > 0);
    int32_t rc;

    if (v == cur) {
        log_line("refused volume", "", "=", cur);
        return deny(ev);
    }
    rc = dx_radio_set_volume((int)v);
    if (rc < 0) {
        log_line("failed volume", "", " rc=", rc);
        return deny(ev);
    }
    /* Its result is 0 when the copy held v already: the kernel moved. */
    dx_settings_set_volume(dx_content_settings(), (int)v);
    dx_autosave_note_levels(); /* PIPOS.SET holds the master too */
    log_line("volume", "", "=", v);
    return DX_UI_HANDLED | DX_UI_DIRTY;
}

/* A turn while adjusting a level row: one step of its level, clockwise
 * up. Always handled, so the shell plays no deny tone of its own. A step
 * that changed the level plays the move tone as a play of the row's
 * kind, after the set, so the user hears the new level. */
static unsigned step(const dx_ui_event_t *ev)
{
    int k = shown[at];
    int32_t v;
    int32_t rc;

    if (k == ROW_VOLUME) {
        return master_step(ev);
    }
    v = level_step(levels[k], dx_ui_turn(ev) > 0);
    if (v == levels[k]) {
        log_line("refused ", rows[k].key, "=", levels[k]);
        return deny(ev);
    }
    rc = dx_plat_level_set(rows[k].kind, (uint32_t)v);
    if (rc < 0) {
        log_line("failed ", rows[k].key, " rc=", rc);
        return deny(ev);
    }
    levels[k] = v;
    dx_autosave_note_levels();
    /* The line goes out before the tone starts, so a test sees the
     * audio trace after it. */
    log_line("", rows[k].key, "=", v);
    dx_ui_sound_as(DX_SND_MOVE, rows[k].kind);
    return DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_SOUNDED;
}

/* A push on UI sounds: the next value, in force at once. */
static unsigned sound_step(void)
{
    dx_settings_t *st = dx_content_settings();

    dx_settings_set_ui_sound(st, dx_ui_sound_next(st->ui_sound, dx_sfx_full()));
    /* On first, so the shell's tone for this key plays when it turns on. */
    dx_ui_sound_enable(st->ui_sound);
    log_line("sound", "", "=", st->ui_sound);
    return DX_UI_HANDLED | DX_UI_DIRTY;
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
            log_line("done ", rows[shown[at]].key, NULL, 0);
            return DX_UI_HANDLED | DX_UI_DIRTY;
        }
        if (ev->type == DX_UI_SELECT) {
            if (shown[at] == ROW_SOUND) {
                return sound_step();
            }
            adjusting = 1;
            log_line("adjust ", rows[shown[at]].key, NULL, 0);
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

/* A gauge row: the gauge widget, its bar from BAR_X, three digits at
 * the right, inverse when selected. */
static void gauge_row(const dx_ctx_t *ctx, dx_rect_t area, int y, const char *label, int value,
                      int selected)
{
    dx_gauge_t g;

    dx_gauge_init(&g, label, value, DX_VOLUME_MAX);
    g.selected = selected;
    g.value_only = 1;
    g.pad = PAD_L;
    dx_gauge_draw(&g, ctx, (dx_rect_t){ area.x, y, area.w, DX_ROW_H },
                  (BAR_X - PAD_L - GAP) / DX_FONT_W, 3);
}

/* UI sounds: the label and the value's word at the right, inverse when
 * selected. */
static void setting_row(const dx_ctx_t *ctx, dx_rect_t area, int y, const char *label,
                        const char *value, int selected)
{
    const dx_theme_t *t = &ctx->theme;
    uint32_t fg = selected ? t->bg : t->fg;
    uint32_t bg = selected ? t->fg : DX_COLOR_NONE;
    int right = area.x + area.w - PAD_R;

    if (selected) {
        ctx->gfx->rect(area.x, y, area.w, DX_ROW_H, t->fg, 1);
    }
    ctx->gfx->text(area.x + PAD_L, y, label, selected ? t->bg : t->dim, bg, 1);
    ctx->gfx->text(right - dx_text_width(value, 1), y, value, fg, bg, 1);
}

void dx_data_audio_draw(const dx_ctx_t *ctx, dx_rect_t r)
{
    const dx_theme_t *t = &ctx->theme;
    int y = r.y + DX_DATA_AUDIO_RULE_DY;
    int i;

    ctx->gfx->text(r.x + PAD_L, r.y + DX_DATA_AUDIO_TITLE_DY, "AUDIO", t->fg, DX_COLOR_NONE, 1);
    ctx->gfx->line(r.x, y, r.x + r.w - 1, y, t->faint);
    for (i = 0; i < count; i++) {
        int k = shown[i];
        int ry = r.y + DX_DATA_AUDIO_ROWS_DY + i * DX_ROW_H;

        if (k == ROW_SOUND) {
            int s = dx_content_settings()->ui_sound;

            setting_row(ctx, r, ry, rows[k].label, dx_ui_sound_label(s, dx_sfx_full()), i == at);
            continue;
        }
        gauge_row(ctx, r, ry, rows[k].label, (int)(k == ROW_VOLUME ? master() : levels[k]), i == at);
        if (adjusting && i == at) {
            ctx->gfx->text(r.x + MARK_X, ry, ">", t->bg, t->fg, 1);
        }
    }
    ctx->gfx->text(r.x + PAD_L, r.y + DX_DATA_AUDIO_NOTE_DY,
                   adjusting ? NOTE_ADJUST : rows[shown[at]].note, t->dim, DX_COLOR_NONE, 1);
}

const char *dx_data_audio_hint(void)
{
    if (adjusting) {
        return "TURN: level  PUSH: done";
    }
    return shown[at] == ROW_SOUND ? "TURN: move  PUSH: change  HOLD: back"
                                  : "TURN: move  PUSH: adjust  HOLD: back";
}
