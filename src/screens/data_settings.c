/*
 * SETTINGS, the fourth sub-tab of DATA: a list with one row, Audio. A
 * push on it opens the audio page, data_audio.c. On a kernel with no
 * level calls the row is dim and the push does nothing.
 */
#include "screens/data_view.h"

#include "model/util.h"
#include "ui/frame.h"
#include "ui/list.h"

#define LOG_SIZE 64

typedef struct settings_state {
    int ready;
    dx_list_t list;
} settings_state_t;

static settings_state_t set;

static void audio_row(void *user, int i, dx_row_t *out)
{
    (void)user;
    (void)i;
    out->label = "Audio";
    out->value = NULL;
    out->flags = dx_data_audio_there() ? 0u : DX_ROW_DISABLED;
}

static void setup(void)
{
    if (!set.ready) {
        set.ready = 1;
        dx_list_init(&set.list, 1, 1, audio_row, NULL, NULL);
    }
}

void dx_data_settings_reset(void)
{
    dx_mem_set(&set, 0, sizeof(set));
    dx_data_audio_close();
}

void dx_data_settings_leave(void)
{
    dx_data_audio_close();
}

int dx_data_settings_nested(void)
{
    return dx_data_audio_is_open();
}

unsigned dx_data_settings_event(const dx_ui_event_t *ev)
{
    setup();
    if (dx_data_audio_is_open()) {
        return dx_data_audio_event(ev);
    }
    if (ev->type == DX_UI_SELECT && !ev->repeat) {
        return dx_data_audio_open();
    }
    return dx_list_event(&set.list, ev);
}

void dx_data_settings_draw(const dx_ctx_t *ctx, dx_rect_t r)
{
    char line[LOG_SIZE];
    dx_sb_t sb;

    setup();
    if (dx_data_audio_is_open()) {
        /* The list logs its line again when the page closes. */
        dx_data_log_reset();
        dx_data_audio_draw(ctx, r);
        return;
    }
    dx_sb_init(&sb, line, sizeof(line));
    dx_sb_str(&sb, "deitrix: data settings sel=");
    dx_sb_int(&sb, set.list.sel);
    dx_sb_str(&sb, " count=");
    dx_sb_int(&sb, set.list.count);
    dx_sb_char(&sb, '\n');
    dx_data_log(line);
    dx_list_draw(&set.list, ctx,
                 (dx_rect_t){ r.x, r.y + DX_DATA_LIST_DY, r.w, r.h - DX_DATA_LIST_DY });
}

const char *dx_data_settings_hint(void)
{
    if (dx_data_audio_is_open()) {
        return dx_data_audio_hint();
    }
    return dx_data_audio_there() ? "PUSH: open" : DX_HINT_PAGE;
}
