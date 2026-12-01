/*
 * The volume service. Pip-OS owns the master: the volume wheel moves it
 * and the kernel sends an event. The event's level is only a hint: a
 * step of the audio page may have moved the master again since. This
 * service reads the live master, keeps the settings' copy in step with
 * it, asks the autosave to store both saves, and holds the footer
 * indicator for DX_VOLUME_SHOW_MS after the last wheel event. The
 * indicator shows the live master each frame. The service never sets the
 * master and never writes the card by itself.
 */
#include "services/services.h"

#include "content.h"
#include "platform/platform.h"

static int up;          /* 1 while the indicator shows */
static uint32_t end_ms; /* when the indicator hides */

static void init(uint32_t now_ms)
{
    (void)now_ms;
    up = 0;
}

static uint32_t tick(uint32_t now_ms, unsigned *flags)
{
    if (!up) {
        return 0;
    }
    if (dx_ticks_due(now_ms, end_ms)) {
        up = 0;
        *flags |= DX_UI_DIRTY;
        return 0;
    }
    return end_ms;
}

const dx_service_t dx_service_volume = { "volume", init, tick, NULL };

/* The master in force: Pip-OS's, else the settings' copy. */
static int live(void)
{
    int32_t level = dx_plat_master();

    return level >= 0 ? (int)level : (int)dx_content_settings()->volume;
}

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
    up = 1;
    end_ms = dx_ticks_add(now_ms, DX_VOLUME_SHOW_MS);
}

int dx_volume_shown(void)
{
    return up ? live() : -1;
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
