/*
 * Deitrix: the entry and the app shell. Pip-OS starts the ROM in
 * platform.c, which calls dx_main().
 */
#include "app.h"

#include "content.h"
#include "model/clock.h"
#include "model/util.h"
#include "platform/platform.h"
#include "screens/screens.h"
#include "services/services.h"
#include "ui/frame.h"

#define LOG_MAX 32

static const dx_screen_t *active(const dx_app_t *app)
{
    return app->screens[app->tab];
}

/* Starts the screen's tick at once when it has one. */
static void enter(dx_app_t *app)
{
    const dx_screen_t *s = active(app);

    if (s->enter != NULL) {
        s->enter(s->st);
    }
    app->wake_on = s->tick != NULL;
    app->wake = dx_plat_ticks();
}

int dx_app_init(dx_app_t *app, const dx_screen_t *const *screens, int count)
{
    int i;

    if (app == NULL) {
        dx_plat_log("deitrix: refused: no app\n");
        return -1;
    }
    app->screens = NULL;
    app->count = 0;
    if (screens == NULL || count < 1 || count > DX_MAX_TABS) {
        dx_plat_log("deitrix: refused: the tab table needs 1 to 8 screens\n");
        return -1;
    }
    /* Every entry is checked before any is read. */
    for (i = 0; i < count; i++) {
        if (screens[i] == NULL) {
            dx_plat_log("deitrix: refused: the tab table has an empty entry\n");
            return -1;
        }
    }
    for (i = 0; i < count; i++) {
        app->names[i] = screens[i]->name;
    }
    if (dx_frame_tab_cut(app->names, count) == 0) {
        dx_plat_log("deitrix: refused: tab names need 1 to 5 letters\n");
        return -1;
    }
    app->screens = screens;
    app->count = count;
    app->ctx.gfx = dx_plat_gfx();
    app->ctx.theme = dx_theme_from_fg(dx_plat_fg());
    app->ctx.now_ms = 0;
    app->tab = 0;
    app->drawn_tab = -1;
    app->drawn_min = DX_CLOCK_NONE;
    app->dirty = 0;
    app->services = NULL;
    app->service_count = 0;
    app->tab_changed = NULL;
    app->notice = NULL;
    app->drawn_volume = -1;
    app->light = 0;
    app->asleep = 0;
    app->store_wait = 0;
    enter(app);
    return 0;
}

int dx_app_start_services(dx_app_t *app, const dx_service_t *const *services, int count)
{
    uint32_t now = dx_plat_ticks();
    int i;

    if (count < 0 || count > DX_SERVICES_MAX || (count > 0 && services == NULL)) {
        return -1;
    }
    for (i = 0; i < count; i++) {
        if (services[i] == NULL || services[i]->tick == NULL) {
            return -1;
        }
    }
    app->services = services;
    app->service_count = count;
    for (i = 0; i < count; i++) {
        if (services[i]->init != NULL) {
            services[i]->init(now);
        }
        app->svc_on[i] = 1;
        app->svc_wake[i] = now;
    }
    return 0;
}

void dx_app_stop_services(dx_app_t *app)
{
    int i;

    for (i = app->service_count - 1; i >= 0; i--) {
        if (app->services[i]->stop != NULL) {
            app->services[i]->stop();
        }
        app->svc_on[i] = 0;
    }
}

/* Every service runs on the next step: an event may have changed what
 * it watches. */
static void wake_services(dx_app_t *app)
{
    uint32_t now = dx_plat_ticks();
    int i;

    for (i = 0; i < app->service_count; i++) {
        app->svc_on[i] = 1;
        app->svc_wake[i] = now;
    }
}

static void tick_services(dx_app_t *app, uint32_t ticks)
{
    int i;

    for (i = 0; i < app->service_count; i++) {
        if (app->svc_on[i] && dx_ticks_due(ticks, app->svc_wake[i])) {
            unsigned flags = 0;
            uint32_t next = app->services[i]->tick(ticks, &flags);

            app->svc_on[i] = next != 0;
            app->svc_wake[i] = next;
            if (flags & DX_UI_DIRTY) {
                app->dirty = 1;
            }
        }
    }
}

static void log_tab(const char *name)
{
    static const char prefix[] = "deitrix: tab=";
    char line[LOG_MAX];
    int n = 0;
    int i;

    for (i = 0; prefix[i] != '\0'; i++) {
        line[n++] = prefix[i];
    }
    for (i = 0; name[i] != '\0' && n < LOG_MAX - 2; i++) {
        line[n++] = name[i];
    }
    line[n++] = '\n';
    line[n] = '\0';
    dx_plat_log(line);
}

/* "deitrix: volume shown=<n>" or "deitrix: volume hidden". */
static void log_volume(int shown)
{
    char line[LOG_MAX];
    dx_sb_t sb;

    dx_sb_init(&sb, line, (int)sizeof(line));
    if (shown >= 0) {
        dx_sb_str(&sb, "deitrix: volume shown=");
        dx_sb_int(&sb, shown);
    } else {
        dx_sb_str(&sb, "deitrix: volume hidden");
    }
    dx_sb_char(&sb, '\n');
    dx_plat_log(line);
}

static void draw(dx_app_t *app, int32_t minute)
{
    const dx_screen_t *s = active(app);
    const dx_gfx_t *g = app->ctx.gfx;
    const char *hint = s->hint != NULL ? s->hint(s->st) : NULL;
    dx_rect_t body = dx_frame_body();
    char clock[DX_CLOCK_TEXT_SIZE];
    int first = app->drawn_tab < 0;
    int tab_changed = app->tab != app->drawn_tab;
    int shown;

    dx_clock_text(minute, clock);
    g->clear(app->ctx.theme.bg);
    dx_frame_header(&app->ctx, app->names, app->count, app->tab, clock);
    if (dx_autosave_marked()) {
        dx_frame_mark(&app->ctx);
    }
    if (s->draw != NULL) {
        g->clip(body.x, body.y, body.w, body.h);
        s->draw(s->st, &app->ctx, body);
        g->clip(0, 0, 0, 0);
    }
    shown = dx_volume_shown();
    if (shown >= 0) {
        /* The volume takes the footer for a while: the keys still work
         * as the hidden hint says. */
        dx_frame_volume(&app->ctx, shown);
    } else if (dx_tapes_notice() != NULL) {
        /* A notice takes the hint's place for a while: the keys still
         * work as the hint says. */
        dx_frame_notice(&app->ctx, dx_tapes_notice());
    } else if (app->notice != NULL) {
        dx_frame_notice(&app->ctx, app->notice);
    } else {
        dx_frame_footer(&app->ctx, hint != NULL ? hint : DX_FRAME_HINT);
    }
    g->present();
    app->drawn_tab = app->tab;
    app->drawn_min = minute;
    app->dirty = 0;
    /* Logged after present, so a test that sees the line sees the frame. */
    if (first) {
        dx_plat_log("deitrix: ready\n");
        /* The weep sounds under the first frame, once. */
        dx_sfx_weep();
    } else if (tab_changed) {
        log_tab(s->name);
    }
    if (shown != app->drawn_volume) {
        log_volume(shown);
        app->drawn_volume = shown;
    }
}

/* Shows the tab at a position. 1 when the tab changed, 0 for a
 * position out of range or the tab shown. */
static int set_tab(dx_app_t *app, int tab)
{
    const dx_screen_t *s;

    if (tab < 0 || tab >= app->count || tab == app->tab) {
        return 0;
    }
    s = active(app);
    if (s->leave != NULL) {
        s->leave(s->st);
    }
    app->tab = tab;
    enter(app);
    if (app->tab_changed != NULL) {
        app->tab_changed(tab);
    }
    return 1;
}

/* The tab the mode selector asks for: what dx_plat_mode() reads now.
 * With no selector, `fallback` takes the read's place. Nothing happens
 * for DX_MODE_NONE, a position past the last tab or the tab shown. */
static int follow_mode(dx_app_t *app, int fallback)
{
    int read = dx_plat_mode();

    if (read == DX_MODE_ABSENT) {
        read = fallback;
    }
    return set_tab(app, read);
}

void dx_app_set_tab(dx_app_t *app, int tab)
{
    if (app->screens == NULL) {
        return;
    }
    set_tab(app, tab);
}

static void take_kept(dx_app_t *app);

void dx_app_route(dx_app_t *app, const dx_ui_event_t *ev)
{
    const dx_screen_t *s = active(app);
    unsigned result = DX_UI_IGNORED;
    int changed = 0;

    if (app->asleep) {
        /* Standby: no event reaches a screen, the mode neither. */
        return;
    }
    if (app->light && ev->type != DX_UI_MODE) {
        /* No picture is on screen: only the mode selector applies. */
        return;
    }
    if (app->notice != NULL) {
        /* The first event ends the shell's notice. */
        app->notice = NULL;
        app->dirty = 1;
    }
    if (ev->type == DX_UI_MODE) {
        /* The shell's own: no screen sees it. */
        changed = follow_mode(app, ev->value);
        dx_ui_sound_event(dx_ui_sound_for(ev, result, changed), result, changed);
        wake_services(app);
        return;
    }
    if (s->event != NULL) {
        result = s->event(s->st, ev);
    }
    if (result & DX_UI_DIRTY) {
        app->dirty = 1;
    }
    if (result & DX_UI_HANDLED) {
        /* The screen may want its tick again after an event. */
        app->wake_on = s->tick != NULL;
        app->wake = dx_plat_ticks();
        if (result & DX_UI_RESYNC) {
            /* The selector and the volume wheel may have moved with no
             * event, as while a tape ran. */
            changed = follow_mode(app, DX_MODE_NONE);
            dx_volume_sync();
        }
    }
    dx_ui_sound_event(dx_ui_sound_for(ev, result, changed), result, changed);
    wake_services(app);
    /* Last: a kept event may change the tab, start the light or standby.
     * Every value above came from the screen of `ev`, so none is written
     * after the replay. */
    take_kept(app);
}

/* The screen went off: the ROM stops every sound, writes what waits and
 * sleeps. An audio item pauses and keeps its place. A failed write stays counted: the autosave tries again at the
 * wake. The volume bar and the tape notice end here, since nobody sees
 * them: no deadline of theirs outlives the standby. dx_tapes_hide() also
 * drops a program that waits to start by itself, and the first slot
 * report after the wake starts nothing. */
static void standby(dx_app_t *app)
{
    app->asleep = 1;
    dx_radio_stop();
    dx_hum_halt();
    /* A station in the tuning state leaves its tuner sound to play. */
    dx_plat_audio_stop();
    dx_autosave_flush(dx_plat_ticks());
    dx_volume_hide();
    dx_tapes_hide();
    dx_plat_log("deitrix: power off\n");
}

/* The screen came on: the master and the selector may have moved. The
 * view stays as it was unless the selector moved, and no sound plays.
 * "deitrix: power on" follows the frame's present. */
static void wake(dx_app_t *app)
{
    const dx_screen_t *s;
    uint32_t now = 0;
    uint32_t ticks;
    int valid;

    app->asleep = 0;
    app->store_wait = 0;
    ticks = dx_plat_ticks();
    /* A wheel turn that waits goes to the card now, before the frame, and
     * the mark follows. The tick counter may have wrapped in standby: the
     * deadlines kept from before it start again from the wake. */
    dx_autosave_resume(ticks);
    dx_volume_sync();
    follow_mode(app, DX_MODE_NONE);
    ticks = dx_plat_ticks();
    app->ctx.now_ms = ticks;
    dx_hum_resume(ticks);
    wake_services(app);
    s = active(app);
    app->wake_on = s->tick != NULL;
    app->wake = ticks;
    if (app->wake_on) {
        /* As a step: the screen ticks at the wake's time, then draws. */
        unsigned flags = 0;
        uint32_t next = s->tick(s->st, ticks, &flags);

        app->wake_on = next != 0;
        app->wake = next;
    }
    app->dirty = 1;
    valid = dx_plat_time(&now);
    draw(app, dx_clock_minute(valid, now));
    dx_plat_log("deitrix: power on\n");
}

/* Pip-OS changed the screen state. The value is the state, never a
 * toggle, so an event the ROM missed does not matter. The light ends on
 * the change to on and to off, and off starts standby. Not routed, so
 * the notice stays. */
static void screen_state(dx_app_t *app, int32_t value)
{
    int light;

    if (value < DX_SCREEN_OFF || value > DX_SCREEN_LIGHT) {
        return;
    }
    if (app->asleep) {
        /* Only on ends standby: the light keeps it. */
        if (value == DX_SCREEN_ON) {
            wake(app);
        }
        return;
    }
    light = value == DX_SCREEN_LIGHT;
    if (light != app->light) {
        app->light = light;
        if (light) {
            dx_plat_log("deitrix: light on\n");
        } else {
            dx_plat_log("deitrix: light off\n");
            app->dirty = 1;
        }
    }
    if (value == DX_SCREEN_OFF) {
        standby(app);
    }
}

void dx_app_input(dx_app_t *app, const dx_event_t *ev)
{
    dx_ui_event_t uev;
    int steps;
    int i;

    if (app->asleep) {
        /* Standby takes its events in dx_app_step. */
        return;
    }
    if (ev->type == DX_EV_SYSTEM) {
        /* Pip-OS moved the master: show it and keep it. The value is a
         * hint only: the service reads the live master. Not routed, so
         * the notice stays. */
        if (ev->code == DX_SYSEV_MASTER && ev->value >= 0 && ev->value <= 100) {
            dx_volume_note((int)ev->value, dx_plat_ticks());
            app->dirty = 1;
            wake_services(app);
        } else if (ev->code == DX_SYSEV_SCREEN) {
            screen_state(app, ev->value);
        }
        return;
    }
    steps = dx_ui_translate(ev, &uev);

    for (i = 0; i < steps; i++) {
        uev.repeat = i > 0;
        dx_app_route(app, &uev);
    }
}

/* The time from ticks to a wake time: 0 when it has passed. */
static uint32_t until(uint32_t ticks, uint32_t wake)
{
    /* The counter wraps at 2^31: see dx_ticks_since in ui.h. */
    return dx_ticks_due(ticks, wake) ? 0 : dx_ticks_since(ticks, wake);
}

/* The wait until the next minute change, the screen's wake time or a
 * service's, from the clocks read now. 0 when one has already passed. */
static uint32_t wait_time(const dx_app_t *app)
{
    uint32_t now = 0;
    int valid = dx_plat_time(&now);
    uint32_t ticks = dx_plat_ticks();
    uint32_t timeout;
    uint32_t t;
    int i;

    if (dx_clock_minute(valid, now) != app->drawn_min) {
        timeout = 0; /* the minute changed during the tick or the draw */
    } else {
        timeout = valid ? dx_clock_wait_ms(now) : DX_WAIT_FOREVER;
    }
    if (app->wake_on && (t = until(ticks, app->wake)) < timeout) {
        timeout = t;
    }
    for (i = 0; i < app->service_count; i++) {
        if (app->svc_on[i] && (t = until(ticks, app->svc_wake[i])) < timeout) {
            timeout = t;
        }
    }
    return timeout;
}

/* An event in standby. Only the system events count: the mode and the
 * slot are read at the wake. */
static void sleep_event(dx_app_t *app, const dx_event_t *evp)
{
    dx_event_t ev = *evp;

    if (ev.type != DX_EV_SYSTEM) {
        return;
    }
    if (ev.code == DX_SYSEV_MASTER && ev.value >= 0 && ev.value <= 100) {
        /* Pip-OS moved the master: keep it, show and play nothing. An
         * event that changes nothing starts and moves no write. */
        if (dx_volume_sync()) {
            app->store_wait = dx_autosave_poll(dx_plat_ticks()) != 0;
        }
    } else if (ev.code == DX_SYSEV_SCREEN) {
        screen_state(app, ev.value);
    }
}

/* One step of standby: no tick and no frame. The wait ends at an event,
 * at the autosave's next run while a wheel turn waits, or after
 * DX_UPTIME_SAMPLE_MS, so the uptime sees every wrap of the tick counter. */
static void sleep_step(dx_app_t *app)
{
    uint32_t ticks = dx_plat_ticks();
    uint32_t timeout = DX_UPTIME_SAMPLE_MS;
    uint32_t t;
    dx_event_t ev;

    dx_uptime_s(ticks, NULL);
    if (app->store_wait) {
        /* The autosave's own rules: no service ticks to run them. */
        uint32_t next = dx_autosave_poll(ticks);

        app->store_wait = next != 0;
        if (next != 0 && (t = until(ticks, next)) < timeout) {
            timeout = t;
        }
    }
    if (dx_plat_wait(&ev, timeout)) {
        sleep_event(app, &ev);
    }
}

/* The events the wait before a tape kept, in order, each as the main
 * loop would take it now. A master event shows the bar with no tone: the
 * turn ended before the tape. */
static void take_kept(dx_app_t *app)
{
    dx_event_t ev;

    while (dx_sfx_kept(&ev)) {
        if (app->asleep) {
            sleep_event(app, &ev);
        } else if (ev.type == DX_EV_SYSTEM && ev.code == DX_SYSEV_MASTER) {
            if (ev.value >= 0 && ev.value <= 100) {
                dx_volume_note_quiet((int)ev.value, dx_plat_ticks());
                app->dirty = 1;
                wake_services(app);
            }
        } else {
            dx_app_input(app, &ev);
        }
    }
}

/* A tape that went in may start an item by itself. An audio item starts
 * on any tab and in the light. A program needs the screen. Returns 1 when
 * the step must end: a program ran, or its start sound played, and the
 * next step reads the clocks again. */
static int autorun(dx_app_t *app)
{
    unsigned r = dx_tapes_autorun(!app->light);

    if (r == 0) {
        return 0;
    }
    app->dirty = 1;
    wake_services(app);
    if (r & DX_UI_RESYNC) {
        /* The selector and the volume wheel may have moved while the
         * program ran. */
        follow_mode(app, DX_MODE_NONE);
        dx_volume_sync();
    }
    /* The screen may want its tick again, as after an event. */
    app->wake_on = active(app)->tick != NULL;
    app->wake = dx_plat_ticks();
    if (r & DX_UI_RESYNC) {
        take_kept(app);
        return 1;
    }
    return 0;
}

void dx_app_step(dx_app_t *app)
{
    const dx_screen_t *s = active(app);
    uint32_t now = 0;
    int valid = dx_plat_time(&now);
    int32_t minute = dx_clock_minute(valid, now);
    uint32_t ticks = dx_plat_ticks();
    dx_event_t ev;

    if (app->asleep) {
        sleep_step(app);
        return;
    }
    app->ctx.now_ms = ticks;
    tick_services(app, ticks);
    if (autorun(app)) {
        return;
    }
    if (app->wake_on && dx_ticks_due(ticks, app->wake)) {
        unsigned flags = 0;
        uint32_t next = s->tick(s->st, ticks, &flags);

        app->wake_on = next != 0;
        app->wake = next;
        if (flags & DX_UI_DIRTY) {
            app->dirty = 1;
        }
    }
    if (app->dirty || app->tab != app->drawn_tab || minute != app->drawn_min) {
        draw(app, minute);
    }
    /* The tick and the draw took time: the wait starts from the clocks
     * read again, so a slow frame does not push the next wake back. */
    if (!dx_plat_wait(&ev, wait_time(app))) {
        return;
    }
    if (ev.type == DX_EV_TAPE) {
        /* A hint that the slot changed: the services ask for the truth
         * on the next step. */
        wake_services(app);
    } else {
        dx_app_input(app, &ev);
    }
}

/* The hum ticks after the radio, so it sees the radio's state of the
 * same step. */
static const dx_service_t *const rom_services[] = { &dx_service_radio, &dx_service_hum,
                                                    &dx_service_autosave, &dx_service_uptime,
                                                    &dx_service_tapes, &dx_service_volume };

static void remember_tab(int tab)
{
    dx_settings_set_tab(dx_content_settings(), tab);
}

int32_t dx_start_volume(void)
{
    int32_t level = dx_plat_master();

    return level >= 0 ? level : dx_plat_volume(100);
}

void dx_start_levels(int32_t start_master)
{
    /* The kernel's master wins: a wheel turn before the start, or an
     * edit of PIPOS.SET, reaches both saves once. */
    if (start_master >= 0 && dx_settings_set_volume(dx_content_settings(), (int)start_master)) {
        dx_autosave_note_levels();
    }
}

void dx_start_tab(dx_app_t *app)
{
    dx_settings_t *settings = dx_content_settings();
    int read = dx_plat_mode();
    char line[48];
    dx_sb_t sb;

    if (read >= 0 && read < app->count) {
        /* The selector wins, and the save follows it. */
        dx_app_set_tab(app, read);
        dx_settings_set_tab(settings, read);
    } else {
        dx_app_set_tab(app, settings->last_tab);
    }
    if (read == DX_MODE_NONE) {
        app->notice = DX_MODE_NOTICE;
    }
    dx_sb_init(&sb, line, (int)sizeof(line));
    dx_sb_str(&sb, "deitrix: start tab=");
    dx_sb_str(&sb, active(app)->name);
    dx_sb_str(&sb, " mode=");
    if (read == DX_MODE_NONE) {
        dx_sb_str(&sb, "none");
    } else if (read == DX_MODE_ABSENT) {
        dx_sb_str(&sb, "absent");
    } else {
        dx_sb_int(&sb, read);
    }
    dx_sb_char(&sb, '\n');
    dx_plat_log(line);
    if ((dx_plat_start_flags() & DX_START_DEFAULTS) != 0) {
        /* The saves were skipped: the user sees it once. */
        app->notice = DX_DEFAULTS_NOTICE;
        dx_plat_log("deitrix: start defaults\n");
    }
}

void dx_main(void)
{
    static dx_app_t app;
    int32_t volume;

    /* The platform and the theme, then the content, then the saves on
     * top. The level Pip-OS had at start is the volume default. */
    if (dx_app_init(&app, dx_rom_screens, dx_rom_screen_count) != 0) {
        /* A table the header cannot draw: stop here, the log says why. */
        for (;;) {
            dx_event_t ev;

            dx_plat_wait(&ev, DX_WAIT_FOREVER);
        }
    }
    dx_content_load();
    volume = dx_start_volume();
    dx_content_load_saves(volume < 0 ? 100 : (uint8_t)volume);
    dx_radio_attach(dx_content_radio());
    dx_autosave_attach(dx_content_settings(), dx_content_items());
    dx_app_start_services(&app, rom_services,
                          (int)(sizeof(rom_services) / sizeof(rom_services[0])));
    dx_start_levels(volume);
    dx_start_tab(&app);
    app.tab_changed = remember_tab;
    for (;;) {
        dx_app_step(&app);
    }
}
