/*
 * The app shell: the main loop over a table of screens, split into
 * steps so the host tests can run it one iteration at a time against
 * the fake platform.
 */
#ifndef DX_APP_H
#define DX_APP_H

#include <stdint.h>

#include "ui/ui.h"

/*
 * A background service: work that goes on whatever tab is shown, such
 * as the radio and the autosave. tick runs when its wake time passes,
 * and after every routed event so it sees changes at once. It returns
 * its next wake time, built with dx_ticks_add(), or 0 for none.
 * It sets DX_UI_DIRTY in *flags when something a screen may show has
 * changed, such as the radio going off at the end of a track. The shell
 * then redraws the tab shown in the same step. A tick that changes
 * nothing visible leaves *flags alone, so it costs no frame.
 */
typedef struct dx_service {
    const char *name;
    void (*init)(uint32_t now_ms);
    uint32_t (*tick)(uint32_t now_ms, unsigned *flags);
    void (*stop)(void);
} dx_service_t;

#define DX_SERVICES_MAX 6

typedef struct dx_app {
    const dx_screen_t *const *screens;
    int count;
    const char *names[DX_MAX_TABS];
    dx_ctx_t ctx;
    int tab;           /* the active tab */
    int drawn_tab;     /* the tab on screen, -1 before the first frame */
    int32_t drawn_min; /* the minute on screen */
    int dirty;         /* the active screen asked for a redraw */
    int wake_on;       /* the active screen has a wake time */
    uint32_t wake;     /* its wake time, in ticks */
    const dx_service_t *const *services;
    int service_count;
    int svc_on[DX_SERVICES_MAX];       /* the service has a wake time */
    uint32_t svc_wake[DX_SERVICES_MAX];
    void (*tab_changed)(int tab);      /* optional: told after each tab change */
    const char *notice;                /* a footer notice with no timer, or NULL */
    int drawn_volume;                  /* the level the footer showed, or -1 */
    int light;                         /* 1 while the screen is in the light */
    int asleep;                        /* 1 in standby: the screen is off */
    int store_wait;                    /* asleep: a wheel turn waits to be stored */
} dx_app_t;

/* The notice of a start where the mode selector gave no position. */
#define DX_MODE_NOTICE "Mode selector gives no position."
/* The notice of a start with defaults from the kernel's rescue screen.
 * It wins over DX_MODE_NOTICE. */
#define DX_DEFAULTS_NOTICE "Started with defaults."


/*
 * Checks the table and enters the first screen. Returns 0, or -1 when
 * app or screens is NULL, an entry is NULL, or the header cannot draw
 * the tab labels: no screens, more than DX_MAX_TABS, or a name that is
 * NULL, empty or longer than DX_TAB_NAME_MAX. Nothing is read from an
 * entry before every entry is checked.
 * It logs a "deitrix: refused: ..." line then, and dx_main stops.
 */
int dx_app_init(dx_app_t *app, const dx_screen_t *const *screens, int count);

/*
 * Starts the services of the table, at most DX_SERVICES_MAX: calls each
 * init, then ticks each on the next step. Returns 0, or -1 for a bad
 * table. Call it after dx_app_init.
 */
int dx_app_start_services(dx_app_t *app, const dx_service_t *const *services, int count);

/* Stops every service, in reverse order. */
void dx_app_stop_services(dx_app_t *app);

/* Makes `tab` the active tab before the first frame, as the settings
 * ask. Out of range: nothing. */
void dx_app_set_tab(dx_app_t *app, int tab);

/*
 * Opens on the start tab and logs "deitrix: start tab=<NAME> mode=<m>".
 * The device's tab comes from a selector with one position per tab, and
 * its sub-pages from a wheel. A position below the tab count wins and is
 * stored in the settings. Else the saved last tab opens, and a selector
 * with no position yet sets the notice DX_MODE_NOTICE. A device with no
 * mode selector opens the saved last tab.
 */
void dx_start_tab(dx_app_t *app);

/*
 * One iteration: ticks the services and the screen whose wake times
 * passed, redraws and presents when anything changed, then waits for
 * one event, the next minute change or the earliest wake time, and
 * passes the event to dx_app_input. After the services tick it starts
 * the start item of a tape that went in, through dx_tapes_autorun: an
 * audio item at once, a program only with the screen on. Standby drops
 * a start that waits.
 * Asleep it ticks and draws nothing. It waits for one event, or for the
 * next run dx_autosave_poll asks for while a wheel turn waits to be
 * stored, and never longer than DX_UPTIME_SAMPLE_MS. Each step samples
 * the uptime. The autosave writes by its own rules: DX_SAVE_QUIET_MS
 * after the last change, at the latest DX_SAVE_MAX_MS after the first. A
 * master event runs dx_volume_sync, and a change goes to
 * dx_autosave_poll; an event that changes nothing moves no write.
 * DX_SCREEN_ON wakes the ROM. Every other event is dropped.
 */
void dx_app_step(dx_app_t *app);

/* Translates one platform event and routes it: once with repeat 0, then
 * once more per further step with repeat 1. A turn of several detents is
 * several steps. A DX_SYSEV_MASTER event with a level of 0 to 100 goes
 * to dx_volume_note before the translation: the frame is dirty and every
 * service wakes, and the notice stays. A DX_SYSEV_SCREEN event sets
 * `light` from its value: DX_SCREEN_LIGHT turns it on and logs
 * "deitrix: light on", DX_SCREEN_ON or DX_SCREEN_OFF turns it off, logs
 * "deitrix: light off" and redraws. DX_SCREEN_OFF then starts standby: it
 * stops the radio, pauses an audio item, stops the hum and every other
 * sound, writes the saves with
 * dx_autosave_flush, logs "deitrix: power off" and sets `asleep`. A
 * value that changes nothing or is out of range does nothing. Every
 * other system event does nothing. Asleep it drops every event:
 * dx_app_step takes them then.
 * The wake first writes every change not on the card with
 * dx_autosave_resume, so the unsaved mark of its frame is true, then
 * reads the master with dx_volume_sync, shows the tab of the
 * mode selector with no sound, wakes every service and the screen's
 * tick, draws the frame, and logs "deitrix: power on" after its present.
 * A tab change logs its tab line before that. */
void dx_app_input(dx_app_t *app, const dx_event_t *ev);

/* Routes one event: it goes to the screen first. A page event the
 * screen ignores plays the deny tone on a fresh detent. A mode event
 * never reaches a screen: the shell reads
 * the mode and shows the tab at that position. A screen's DX_UI_RESYNC
 * makes the shell read the mode and the master once: see
 * dx_volume_sync. The first routed event ends the notice. While
 * `light` is 1 every event but a mode event is dropped first: no screen,
 * no sound, no redraw, and the notice stays. While `asleep` is 1 every
 * event is dropped, the mode too. */
void dx_app_route(dx_app_t *app, const dx_ui_event_t *ev);

/* The master level Pip-OS has at start, 0 to 100, or a negative value
 * when it cannot be read. It reads the level and sets nothing. When the
 * read fails, it reads it with dx_plat_volume(100). */
int32_t dx_start_volume(void);

/* The master Pip-OS started at, from dx_start_volume, wins over the one
 * the save holds. When it is 0 or more, the settings' copy takes it; when
 * that changed the copy, one change of the levels is counted too, so the
 * autosave writes DEITRIX.SAV and stores the levels once. Call it after
 * the services start: the autosave's init forgets earlier changes. A
 * negative value changes nothing: the save set the level then. */
void dx_start_levels(int32_t start_master);

/* Runs dx_app_step forever over dx_rom_screens. */
void dx_main(void) __attribute__((noreturn));

#endif
