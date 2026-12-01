/*
 * The volume service. Pip-OS owns the master: the volume wheel moves it
 * and the kernel sends an event. The event's level is only a hint: a
 * step of the audio page may have moved the master again since. This
 * service reads the live master, keeps the settings' copy in step with
 * it, asks the autosave to store both saves, and holds the
 * footer indicator for DX_VOLUME_SHOW_MS after the last wheel event. It
 * never sets the master and never writes the card by itself.
 */
#include "services/services.h"

#include "content.h"
#include "platform/platform.h"

static int shown = -1;  /* the level the footer shows, or -1 */
static uint32_t end_ms; /* when the indicator hides */

static void init(uint32_t now_ms)
{
    (void)now_ms;
    shown = -1;
}

static uint32_t tick(uint32_t now_ms, unsigned *flags)
{
    if (shown < 0) {
        return 0;
    }
    if (dx_ticks_due(now_ms, end_ms)) {
        shown = -1;
        *flags |= DX_UI_DIRTY;
        return 0;
    }
    return end_ms;
}

const dx_service_t dx_service_volume = { "volume", init, tick, NULL };

void dx_volume_note(int hint, uint32_t now_ms)
{
    int32_t read = dx_plat_master();
    int level = read >= 0 ? (int)read : hint;

    if (dx_settings_set_volume(dx_content_settings(), level)) {
        dx_autosave_note_levels();
        dx_ui_sound(DX_SND_MOVE);
    } else {
        /* At a limit: the level did not move. */
        dx_ui_sound(DX_SND_DENY);
    }
    shown = level;
    end_ms = dx_ticks_add(now_ms, DX_VOLUME_SHOW_MS);
}

int dx_volume_shown(void)
{
    return shown;
}

int dx_volume_sync(void)
{
    int32_t level = dx_plat_master();

    if (level < 0 || !dx_settings_set_volume(dx_content_settings(), (int)level)) {
        return 0;
    }
    dx_autosave_note_levels();
    return 1;
}
