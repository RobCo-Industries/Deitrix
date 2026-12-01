/*
 * The volume service. Pip-OS owns the master: the volume wheel moves it
 * and the kernel sends an event. The event's level is only a hint: a
 * step of the audio page may have moved the master again since. This
 * service reads the live master, keeps the settings' copy in step with
 * it, asks the autosave to store both saves, and holds the footer
 * indicator for DX_VOLUME_SHOW_MS after the last wheel event. The
 * indicator shows the live master each frame. The service never sets the
 * master and never writes the card by itself.
 *
 * The tone asks a separate question: did this event move the master? The
 * service compares the event's value with the level it knew before: the
 * previous event's value, or the settings' copy when the copy changed by
 * another path since. Two queued events may find the copy already at the
 * live master, and both still moved it.
 */
#include "services/services.h"

#include "content.h"
#include "platform/platform.h"

static int up;          /* 1 while the indicator shows */
static uint32_t end_ms; /* when the indicator hides */
static int known = -1;  /* the last event's value, -1 before one */
static int known_copy;  /* the copy after that event */

static void init(uint32_t now_ms)
{
    (void)now_ms;
    up = 0;
    known = -1;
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

static void note(int hint, uint32_t now_ms, int sound)
{
    dx_settings_t *set = dx_content_settings();
    int32_t read = dx_plat_master();
    int level = read >= 0 ? (int)read : hint;
    int copy = (int)set->volume;
    int before = known >= 0 && copy == known_copy ? known : copy;

    if (dx_settings_set_volume(set, level)) {
        dx_autosave_note_levels();
    }
    /* At a limit the event repeats the level it knew: deny. */
    if (sound) {
        dx_ui_sound(hint != before ? DX_SND_MOVE : DX_SND_DENY);
    }
    known = hint;
    known_copy = (int)set->volume;
    up = 1;
    end_ms = dx_ticks_add(now_ms, DX_VOLUME_SHOW_MS);
}

void dx_volume_note(int hint, uint32_t now_ms)
{
    note(hint, now_ms, 1);
}

void dx_volume_note_quiet(int hint, uint32_t now_ms)
{
    note(hint, now_ms, 0);
}

void dx_volume_hide(void)
{
    up = 0;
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
