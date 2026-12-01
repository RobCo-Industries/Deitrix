/* Standby: the screen goes off and the ROM sleeps, against the fake
 * platform, on the ROM's screens with the sample card and the six
 * services as dx_main starts them. */
#include "rc_test.h"
#include "tfmt.h"

#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "content.h"
#include "fake_platform.h"
#include "screens/data_view.h"
#include "screens/inv_screen.h"
#include "screens/radio_screen.h"
#include "screens/screens.h"
#include "services/sfx_table.h"
#include "services/services.h"
#include "ui/frame.h"

#define CHECK_INT(a, b) CHECK_EQ((int64_t)(a), (int64_t)(b))

#define T0       1000u
#define PCM_SIZE 256000
enum { STAT, INV, DATA, MAP, RADIO };

static const dx_service_t *const services[] = { &dx_service_radio, &dx_service_hum,
                                                &dx_service_autosave, &dx_service_uptime,
                                                &dx_service_tapes, &dx_service_volume };

static void remember(int tab)
{
    dx_settings_set_tab(dx_content_settings(), tab);
}

static int count_in_log(const char *what)
{
    int n = 0;
    const char *p = fake.log;

    while ((p = strstr(p, what)) != NULL) {
        n++;
        p += strlen(what);
    }
    return n;
}

/* The ROM as dx_main starts it, on `tab`, its first frame drawn, the
 * log, the draws and the audio calls cleared. */
static void boot(dx_app_t *app, int tab, int sound)
{
    fake_reset();
    CHECK(fake_load_tree("content", "") > 0);
    fake_add_fill("/PIPBOY/DATA/RADIO/HEARTH.PCM", PCM_SIZE, 128);
    fake_add_fill("/PIPBOY/DATA/RADIO/DRIFT.PCM", PCM_SIZE, 128);
    fake.ticks = T0;
    fake.sysinfo.abi_version = DX_ABI_1_6;
    fake.sysinfo.hw_flags = DX_HW_AUDIO | DX_HW_AUDIO_MID;
    fake.volume = 80;
    dx_ui_sound_block(0);
    dx_inv_screen_reset();
    dx_radio_screen_reset();
    CHECK_INT(dx_app_init(app, dx_rom_screens, dx_rom_screen_count), 0);
    dx_content_load();
    dx_content_load_saves(80);
    dx_ui_sound_enable(sound);
    dx_uptime_reset(T0);
    dx_radio_attach(dx_content_radio());
    dx_autosave_attach(dx_content_settings(), dx_content_items());
    CHECK_INT(dx_app_start_services(app, services, 6), 0);
    dx_start_levels(80);
    dx_app_set_tab(app, tab);
    app->tab_changed = remember;
    dx_app_step(app);
    /* The weep's rate set, the first ticks: settle for a second. */
    fake.ticks += 1000;
    dx_app_step(app);
    fake.log[0] = '\0';
    fake_clear_draws();
    fake.audio_count = 0;
    fake.tone_count = 0;
}

static void route(dx_app_t *app, int type)
{
    const dx_ui_event_t ev = { type, 0, 0 };

    dx_app_route(app, &ev);
}

/* Off: one click and one step, with the clock not moved. */
static void off(dx_app_t *app)
{
    fake_power();
    dx_app_step(app);
}

static void sleep_now(dx_app_t *app)
{
    off(app);
    CHECK_INT(app->asleep, 1);
    fake.log[0] = '\0';
    fake_clear_draws();
    fake.audio_count = 0;
    fake.tone_count = 0;
}

/* A step, then the clock moves to the wait's end. */
static void wait_step(dx_app_t *app)
{
    dx_app_step(app);
    if (fake.last_timeout != DX_WAIT_FOREVER) {
        fake.ticks = dx_ticks_add(fake.ticks, fake.last_timeout);
    }
}

/* INV's knife open and counted to 2. */
static void count_knife(dx_app_t *app)
{
    route(app, DX_UI_SELECT);
    route(app, DX_UI_DOWN);
    CHECK(strstr(fake.log, "deitrix: inv count=2\n") != NULL);
}

TEST(off_stops_the_sound_and_writes_the_saves)
{
    dx_app_t app;
    const char *end;

    boot(&app, RADIO, DX_UI_SOUND_ON);
    CHECK_INT(dx_radio_play(3, fake.ticks), 0);
    CHECK_INT(dx_radio_state(), DX_RADIO_PCM);
    dx_app_set_tab(&app, INV);
    count_knife(&app);
    fake.ticks += 100;
    fake.log[0] = '\0';
    fake.audio_count = 0;
    off(&app);
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK(fake_audio_ops(FAKE_AU_STOP) >= 1);
    CHECK(!fake_audio_busy());
    CHECK(fake_find_save(DX_INV_NAME) != NULL);
    CHECK(fake_find_save(DX_SETTINGS_NAME) != NULL);
    CHECK(strstr(fake.log, "deitrix: save INV.SAV ok\n") != NULL);
    CHECK(strstr(fake.log, "deitrix: save DEITRIX.SAV ok\n") != NULL);
    end = fake.log + strlen(fake.log) - strlen("deitrix: power off\n");
    CHECK_STR(end, "deitrix: power off\n");
    CHECK(strstr(fake.log, "deitrix: save") < end);
}

/* The plays of the radio's kind from audio call `from` on. */
static int radio_plays_since(int from)
{
    int n = 0;
    int i;

    for (i = from; i < fake.audio_count && i < FAKE_MAX_AUDIO; i++) {
        if (fake.audio[i].kind == DX_SOUND_RADIO &&
            (fake.audio[i].op == FAKE_AU_SAMPLE || fake.audio[i].op == FAKE_AU_QUEUE)) {
            n++;
        }
    }
    return n;
}

static uint8_t tuner[4000];

TEST(off_while_a_station_tunes)
{
    dx_app_t app;
    int from;
    int i;

    boot(&app, RADIO, DX_UI_SOUND_FULL);
    CHECK_INT(dx_radio_tune(3, fake.ticks), 0);
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNING);
    /* The tuner sound the radio tab asks for. */
    CHECK(dx_plat_sample(DX_SOUND_SFX, tuner, sizeof(tuner)) >= 0);
    CHECK(fake_audio_busy());
    from = fake.audio_count;
    off(&app);
    CHECK(!fake_audio_busy());
    for (i = 0; i < 20; i++) {
        wait_step(&app);
        fake.ticks += 50;
    }
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(radio_plays_since(from), 0);
}

TEST(asleep_ticks_and_draws_nothing)
{
    dx_app_t app;
    int i;

    boot(&app, STAT, DX_UI_SOUND_FULL_HUM);
    sleep_now(&app);
    for (i = 0; i < 60; i++) {
        fake.ticks += 60000;
        dx_app_step(&app);
    }
    CHECK_INT(fake.presents, 0);
    CHECK_INT(fake.audio_count, 0);
    CHECK_INT(fake.tone_count, 0);
    CHECK_STR(fake.log, "");
    CHECK_INT(fake.last_timeout, DX_UPTIME_SAMPLE_MS);
}

TEST(asleep_drops_every_control)
{
    dx_app_t app;

    boot(&app, INV, DX_UI_SOUND_ON);
    sleep_now(&app);
    fake_turn(DX_DIAL_LIST, 1);
    fake_turn(DX_DIAL_SUB, 1);
    fake_turn(DX_DIAL_TUNE, -1);
    fake_push(DX_EV_BUTTON, DX_BTN_PUSH, DX_PRESS_DOWN);
    fake_push(DX_EV_BUTTON, DX_BTN_PUSH, DX_PRESS_RELEASE);
    fake_push(DX_EV_BUTTON, DX_BTN_PUSH, DX_PRESS_CLICK);
    fake_push(DX_EV_BUTTON, DX_BTN_PUSH, DX_PRESS_DOWN);
    fake_push(DX_EV_BUTTON, DX_BTN_PUSH, DX_PRESS_LONG);
    fake_push(DX_EV_BUTTON, DX_BTN_PUSH, DX_PRESS_RELEASE);
    fake_mode(MAP);
    fake_push(DX_EV_TAPE, 0, 0);
    while (fake.event_next < fake.event_count) {
        dx_app_step(&app);
    }
    dx_app_step(&app);
    CHECK_INT(app.tab, INV);
    CHECK_INT(app.asleep, 1);
    CHECK_INT(fake.presents, 0);
    CHECK_INT(fake.tone_count, 0);
    CHECK_INT(fake.audio_count, 0);
    CHECK_STR(fake.log, "");
}

TEST(asleep_wait_times)
{
    dx_app_t app;

    boot(&app, STAT, DX_UI_SOUND_ON);
    sleep_now(&app);
    dx_app_step(&app);
    CHECK_INT(fake.last_timeout, DX_UPTIME_SAMPLE_MS);
    fake_wheel(-1);
    dx_app_step(&app); /* takes the wheel event */
    dx_app_step(&app);
    CHECK_INT(fake.last_timeout, DX_SAVE_QUIET_MS);
}

TEST(a_wheel_turn_asleep_is_stored_once)
{
    dx_app_t app;
    int i;

    boot(&app, STAT, DX_UI_SOUND_ON);
    sleep_now(&app);
    for (i = 0; i < 3; i++) {
        fake_wheel(-1);
        dx_app_step(&app);
        fake.ticks += 300;
    }
    /* The last event came 300 ms ago. */
    fake.ticks += DX_SAVE_QUIET_MS - 300 - 1;
    dx_app_step(&app);
    CHECK_INT(fake.save_writes, 0);
    CHECK_INT(fake.store_count, 0);
    fake.ticks += 1;
    dx_app_step(&app);
    CHECK_INT(fake.save_writes, 1);
    CHECK_INT(fake.store_count, 1);
    CHECK_INT(dx_content_settings()->volume, 65);
    CHECK_INT(count_in_log("deitrix: save DEITRIX.SAV ok\n"), 1);
    for (i = 0; i < 5; i++) {
        wait_step(&app);
    }
    CHECK_INT(fake.save_writes, 1);
    CHECK_INT(fake.store_count, 1);
    CHECK_INT(fake.presents, 0);
    CHECK_INT(fake.tone_count, 0);
    CHECK(strstr(fake.log, "volume shown") == NULL);
}

TEST(the_wake_keeps_the_view)
{
    dx_app_t app;
    const char *on;

    static char frame[sizeof(fake.draws)];

    boot(&app, INV, DX_UI_SOUND_ON);
    route(&app, DX_UI_SELECT);
    CHECK(strstr(fake.log, "deitrix: inv open=") != NULL);
    fake_clear_draws();
    dx_app_step(&app);
    CHECK_INT(fake.presents, 1);
    memcpy(frame, fake.draws, sizeof(frame));
    sleep_now(&app);
    fake_power();
    dx_app_step(&app);
    CHECK_INT(app.asleep, 0);
    CHECK_INT(fake.presents, 1);
    /* The same frame: the detail is still open. */
    CHECK_STR(fake.draws, frame);
    on = strstr(fake.log, "deitrix: power on\n");
    CHECK(on != NULL);
    CHECK(strstr(fake.log, "deitrix: tab=") == NULL);
    CHECK(strstr(fake.log, "deitrix: inv") == NULL);
    dx_app_step(&app);
    CHECK_INT(fake.presents, 1);
}

TEST(the_wake_follows_the_selector)
{
    dx_app_t app;
    const char *tab, *on;

    boot(&app, INV, DX_UI_SOUND_ON);
    sleep_now(&app);
    fake.mode = MAP;
    fake_power();
    dx_app_step(&app);
    CHECK_INT(app.tab, MAP);
    CHECK_INT(fake.presents, 1);
    CHECK(fake_find_text("MAP") != NULL);
    tab = strstr(fake.log, "deitrix: tab=MAP\n");
    on = strstr(fake.log, "deitrix: power on\n");
    CHECK(tab != NULL && on != NULL && tab < on);
    CHECK_INT(dx_content_settings()->last_tab, MAP);
    CHECK_INT(fake.tone_count, 0);
}

TEST(the_wake_is_silent_and_the_radio_stays_off)
{
    dx_app_t app;
    int i;

    boot(&app, RADIO, DX_UI_SOUND_ON);
    dx_settings_set_station(dx_content_settings(), 4);
    CHECK_INT(dx_radio_play(3, fake.ticks), 0);
    sleep_now(&app);
    fake_power();
    dx_app_step(&app);
    for (i = 0; i < 5; i++) {
        wait_step(&app);
    }
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(dx_content_settings()->last_station, 4);
    CHECK_INT(fake.audio_count, 0);
    CHECK_INT(fake.tone_count, 0);
}

TEST(the_wake_reads_the_master)
{
    dx_app_t app;
    uint32_t woke;
    int i;

    boot(&app, STAT, DX_UI_SOUND_ON);
    sleep_now(&app);
    fake.volume = 40;
    fake_power();
    dx_app_step(&app);
    woke = fake.ticks;
    CHECK_INT(dx_content_settings()->volume, 40);
    CHECK_INT(fake.store_count, 0);
    CHECK(strstr(fake.log, "volume shown") == NULL);
    for (i = 0; i < 200 && fake.store_count == 0; i++) {
        wait_step(&app);
    }
    CHECK(dx_ticks_since(woke, fake.ticks) >= DX_SAVE_QUIET_MS);
    CHECK_INT(fake.store_count, 1);
    CHECK_INT(fake.tone_count, 0);
    CHECK(strstr(fake.log, "volume shown") == NULL);
}

TEST(the_light_in_standby_keeps_it_asleep)
{
    dx_app_t app;

    boot(&app, STAT, DX_UI_SOUND_ON);
    sleep_now(&app);
    fake_light();
    dx_app_step(&app);
    dx_app_step(&app);
    CHECK_INT(app.asleep, 1);
    CHECK_INT(app.light, 0);
    CHECK_STR(fake.log, "");
    CHECK_INT(fake.presents, 0);
    fake_light();
    dx_app_step(&app);
    CHECK_INT(app.asleep, 0);
    CHECK_STR(fake.log, "deitrix: power on\n");
    CHECK_INT(fake.presents, 1);
}

TEST(off_from_the_light)
{
    dx_app_t app;
    const char *light, *save, *power;

    boot(&app, INV, DX_UI_SOUND_ON);
    count_knife(&app);
    fake_light();
    dx_app_step(&app);
    fake.log[0] = '\0';
    fake_power();
    dx_app_step(&app);
    light = strstr(fake.log, "deitrix: light off\n");
    save = strstr(fake.log, "deitrix: save INV.SAV ok\n");
    power = strstr(fake.log, "deitrix: power off\n");
    CHECK(light != NULL && save != NULL && power != NULL);
    CHECK(light < save && save < power);
    CHECK_INT(app.light, 0);
    CHECK_INT(app.asleep, 1);
}

TEST(a_failed_write_sleeps_and_retries_after_the_wake)
{
    dx_app_t app;
    int i;

    boot(&app, INV, DX_UI_SOUND_ON);
    count_knife(&app);
    fake.save_fail = 1000;
    off(&app);
    CHECK_INT(app.asleep, 1);
    CHECK(strstr(fake.log, "deitrix: power off\n") != NULL);
    CHECK(fake_find_save(DX_INV_NAME) == NULL);
    fake.save_fail = 0;
    fake_power();
    dx_app_step(&app);
    CHECK_INT(app.asleep, 0);
    for (i = 0; i < 400 && fake_find_save(DX_INV_NAME) == NULL; i++) {
        wait_step(&app);
    }
    CHECK(fake_find_save(DX_INV_NAME) != NULL);
}

TEST(the_uptime_survives_a_long_standby)
{
    dx_app_t app;
    uint32_t before;
    int i;

    boot(&app, STAT, DX_UI_SOUND_ON);
    sleep_now(&app);
    before = dx_uptime_s(fake.ticks, NULL);
    for (i = 0; i < 30 * 24; i++) {
        wait_step(&app);
    }
    fake_power();
    dx_app_step(&app);
    CHECK_INT(dx_uptime_s(fake.ticks, NULL) - before, 30u * 24u * 3600u);
}

/* ABOUT open through a standby past 2^31 ms: the first frame draws the
 * uptime of the wake, and no later sample counts a wrap that was not. */
TEST(the_wake_draws_the_uptime_of_the_wake)
{
    dx_app_t app;
    uint32_t before;
    int i;

    boot(&app, STAT, DX_UI_SOUND_ON);
    route(&app, DX_UI_PAGE_NEXT);
    route(&app, DX_UI_PAGE_NEXT);
    dx_app_step(&app);
    CHECK(fake_find_text("0d 00:00:02") != NULL);
    sleep_now(&app);
    before = dx_uptime_s(fake.ticks, NULL);
    for (i = 0; i < 30 * 24; i++) {
        wait_step(&app);
    }
    fake_power();
    fake_clear_draws();
    dx_app_step(&app);
    CHECK_INT(app.asleep, 0);
    CHECK(fake_find_text("30d 00:00:02") != NULL);
    for (i = 0; i < 3; i++) {
        fake.ticks += 1000;
        dx_app_step(&app);
    }
    CHECK_INT(dx_uptime_s(fake.ticks, NULL) - before, 30u * 24u * 3600u + 3u);
}

/* The volume bar up, then the click: the time it shows. */
static uint32_t bar_up(dx_app_t *app)
{
    uint32_t at = fake.ticks;

    fake_wheel(-1);
    dx_app_step(app); /* routes the event */
    dx_app_step(app); /* draws the bar */
    CHECK(fake_find_text("VOLUME") != NULL);
    CHECK(strstr(fake.log, "deitrix: volume shown=75\n") != NULL);
    return at;
}

TEST(a_bar_that_ran_out_in_standby_is_gone_at_the_wake)
{
    dx_app_t app;
    const char *on;
    int i;

    boot(&app, STAT, DX_UI_SOUND_ON);
    bar_up(&app);
    sleep_now(&app);
    fake.ticks += 2000;
    fake.presents = 0;
    fake_power();
    dx_app_step(&app);
    CHECK_INT(app.asleep, 0);
    CHECK_INT(fake.presents, 1);
    CHECK(fake_find_text("VOLUME") == NULL);
    for (i = 0; i < 5; i++) {
        wait_step(&app);
    }
    CHECK(fake_find_text("VOLUME") == NULL);
    on = strstr(fake.log, "deitrix: power on\n");
    CHECK(on != NULL);
    if (on != NULL) {
        CHECK(strstr(on, "volume") == NULL);
    }
    CHECK_INT(fake.tone_count, 0);
}

/* Nobody sees the bar while the screen is off: it ends at power-off,
 * even with time left. Its "hidden" line comes with the wake's frame. */
TEST(a_bar_with_time_left_ends_at_power_off)
{
    dx_app_t app;
    const char *hidden, *on;

    boot(&app, STAT, DX_UI_SOUND_ON);
    bar_up(&app);
    fake.ticks += 500;
    sleep_now(&app);
    CHECK_INT(dx_volume_shown(), -1);
    fake.ticks += 500;
    fake_power();
    dx_app_step(&app);
    CHECK_INT(app.asleep, 0);
    CHECK(fake_find_text("VOLUME") == NULL);
    hidden = strstr(fake.log, "deitrix: volume hidden\n");
    on = strstr(fake.log, "deitrix: power on\n");
    CHECK(hidden != NULL && on != NULL && hidden < on);
}

/* A tape notice ends at power-off, with its line before "deitrix: power
 * off", even with time left. The wake's frame has none, and no notice
 * line follows "deitrix: power on". */
TEST(a_notice_ends_at_power_off)
{
    dx_app_t app;
    const char *gone, *off_line, *on;
    int i;

    boot(&app, STAT, DX_UI_SOUND_ON);
    fake.sysinfo.hw_flags |= DX_HW_TAPE;
    dx_service_tapes.init(fake.ticks);
    fake.holo_events = DX_HOLO_EV_INSERTED;
    fake_push(DX_EV_TAPE, 0, 0);
    dx_app_step(&app); /* takes the hint */
    dx_app_step(&app); /* the notice */
    CHECK(fake_find_text(DX_TAPES_IN) != NULL);
    fake.log[0] = '\0';
    off(&app);
    CHECK_INT(app.asleep, 1);
    CHECK(dx_tapes_notice() == NULL);
    gone = strstr(fake.log, "deitrix: notice -\n");
    off_line = strstr(fake.log, "deitrix: power off\n");
    CHECK(gone != NULL && off_line != NULL && gone < off_line);
    fake.log[0] = '\0';
    fake_clear_draws();
    fake.ticks += 500;
    fake_power();
    dx_app_step(&app);
    CHECK_INT(app.asleep, 0);
    CHECK(fake_find_text(DX_TAPES_IN) == NULL);
    for (i = 0; i < 5; i++) {
        wait_step(&app);
    }
    CHECK(fake_find_text(DX_TAPES_IN) == NULL);
    on = strstr(fake.log, "deitrix: power on\n");
    CHECK(on != NULL);
    CHECK(strstr(fake.log, "notice") == NULL);
}

TEST(a_hand_built_event_asleep_is_dropped)
{
    dx_app_t app;
    const dx_ui_event_t mode = { DX_UI_MODE, 0, MAP };

    boot(&app, INV, DX_UI_SOUND_ON);
    sleep_now(&app);
    fake.mode = MAP;
    dx_app_route(&app, &mode);
    route(&app, DX_UI_SELECT);
    dx_app_step(&app);
    CHECK_INT(app.tab, INV);
    CHECK_INT(fake.presents, 0);
    CHECK_INT(fake.tone_count, 0);
    CHECK_STR(fake.log, "");
}

/* ---- Deadlines across a long standby -----------------------------------
 * The tick counter wraps at 2^31 ms, about 24.8 days, and dx_ticks_due
 * reads a deadline more than 2^30 ms back as a future one. No deadline
 * set before the standby may wait that long after the wake. */

#define DAY_MS 86400000ull

/* Asleep for `ms`, in steps of at most the wait the shell asks for. */
static void standby_for(dx_app_t *app, uint64_t ms)
{
    while (ms > 0) {
        uint32_t step;

        dx_app_step(app);
        step = fake.last_timeout;
        if (step == DX_WAIT_FOREVER || step > DX_UPTIME_SAMPLE_MS) {
            step = DX_UPTIME_SAMPLE_MS;
        }
        if ((uint64_t)step > ms) {
            step = (uint32_t)ms;
        }
        fake.ticks = (fake.ticks + step) & DX_TICKS_MASK;
        ms -= step;
    }
}

/* Steps until `ms` passed since the wake or `done` holds. */
#define STEP_FOR(app, wake, ms, done)                                                         \
    do {                                                                                      \
        int n_;                                                                               \
        for (n_ = 0; n_ < 1000 && !(done) && dx_ticks_since((wake), fake.ticks) <= (ms);      \
             n_++) {                                                                          \
            wait_step(app);                                                                   \
        }                                                                                     \
    } while (0)

TEST(a_failed_save_is_tried_at_the_wake_after_13_days)
{
    dx_app_t app;
    uint32_t wake;

    boot(&app, INV, DX_UI_SOUND_ON);
    count_knife(&app);
    fake.save_fail = 1000;
    off(&app);
    CHECK(fake_find_save(DX_INV_NAME) == NULL);
    fake.save_fail = 0;
    standby_for(&app, 13 * DAY_MS);
    fake_power();
    wake = fake.ticks;
    dx_app_step(&app);
    CHECK_INT(app.asleep, 0);
    STEP_FOR(&app, wake, DX_SAVE_RETRY_MS, fake_find_save(DX_INV_NAME) != NULL);
    CHECK(fake_find_save(DX_INV_NAME) != NULL);
}

/* The retries gave up before the click, and the write at power-off
 * failed too: the wake still tries again. */
TEST(a_save_that_gave_up_is_tried_at_the_wake)
{
    dx_app_t app;
    uint32_t wake;
    int i;

    boot(&app, INV, DX_UI_SOUND_ON);
    count_knife(&app);
    fake.save_fail = 1000;
    for (i = 0; i < 400 && strstr(fake.log, "deitrix: save gave up\n") == NULL; i++) {
        wait_step(&app);
    }
    CHECK(strstr(fake.log, "deitrix: save gave up\n") != NULL);
    off(&app);
    fake.save_fail = 0;
    fake.ticks += 1000;
    fake_power();
    wake = fake.ticks;
    dx_app_step(&app);
    STEP_FOR(&app, wake, DX_SAVE_RETRY_MS, fake_find_save(DX_INV_NAME) != NULL);
    CHECK(fake_find_save(DX_INV_NAME) != NULL);
}

/* A standby of exactly 2^31 ms puts the clock back where it was: the
 * save still fails, so the unsaved mark shows soon after the wake, not
 * DX_SAVE_MARK_MS later. */
TEST(the_unsaved_mark_shows_after_a_wrap_long_standby)
{
    dx_app_t app;
    uint32_t wake;

    boot(&app, INV, DX_UI_SOUND_ON);
    count_knife(&app);
    fake.save_fail = 100000;
    off(&app);
    CHECK_INT(dx_autosave_marked(), 0);
    standby_for(&app, (uint64_t)DX_TICKS_MASK + 1);
    fake_power();
    wake = fake.ticks;
    dx_app_step(&app);
    STEP_FOR(&app, wake, DX_SAVE_RETRY_MS, dx_autosave_marked());
    CHECK_INT(dx_autosave_marked(), 1);
}

TEST(a_bar_up_at_power_off_is_gone_after_13_days)
{
    dx_app_t app;
    int i;

    boot(&app, STAT, DX_UI_SOUND_ON);
    bar_up(&app);
    sleep_now(&app);
    standby_for(&app, 13 * DAY_MS);
    fake_power();
    dx_app_step(&app);
    CHECK_INT(app.asleep, 0);
    CHECK(fake_find_text("VOLUME") == NULL);
    for (i = 0; i < 10; i++) {
        fake_clear_draws();
        fake.ticks += 500;
        app.dirty = 1;
        dx_app_step(&app);
        CHECK(fake_find_text("VOLUME") == NULL);
    }
    CHECK_INT(dx_volume_shown(), -1);
}

/* The notice counts its time with dx_ticks_since: a standby of exactly
 * 2^31 ms reads as no time at all. */
TEST(a_notice_up_at_power_off_is_gone_after_a_wrap_long_standby)
{
    dx_app_t app;
    int i;

    boot(&app, STAT, DX_UI_SOUND_ON);
    fake.sysinfo.hw_flags |= DX_HW_TAPE;
    dx_service_tapes.init(fake.ticks);
    fake.holo_events = DX_HOLO_EV_INSERTED;
    fake_push(DX_EV_TAPE, 0, 0);
    dx_app_step(&app);
    dx_app_step(&app);
    CHECK(fake_find_text(DX_TAPES_IN) != NULL);
    sleep_now(&app);
    standby_for(&app, (uint64_t)DX_TICKS_MASK + 1);
    fake_power();
    dx_app_step(&app);
    CHECK_INT(app.asleep, 0);
    CHECK(fake_find_text(DX_TAPES_IN) == NULL);
    for (i = 0; i < 10; i++) {
        fake_clear_draws();
        fake.ticks += 500;
        app.dirty = 1;
        dx_app_step(&app);
        CHECK(fake_find_text(DX_TAPES_IN) == NULL);
    }
    CHECK(dx_tapes_notice() == NULL);
}

/* The hum's top-up time: it starts again within a second of the wake. */
TEST(the_hum_comes_back_after_13_days)
{
    dx_app_t app;
    uint32_t wake;

    boot(&app, STAT, DX_UI_SOUND_FULL_HUM);
    STEP_FOR(&app, fake.ticks, 2000, dx_hum_running());
    CHECK_INT(dx_hum_running(), 1);
    sleep_now(&app);
    CHECK_INT(dx_hum_running(), 0);
    standby_for(&app, 13 * DAY_MS);
    fake_power();
    wake = fake.ticks;
    dx_app_step(&app);
    STEP_FOR(&app, wake, 1000, dx_hum_running());
    CHECK_INT(dx_hum_running(), 1);
}

/* ---- Saves around the standby -------------------------------------------
 * Asleep, a wheel change is written by the autosave's own rules: 2 s
 * after the last change, at the latest 10 s after the first. */

/* Steps every 100 ms for `ms`, a wheel detent down at each whole
 * `every` ms from the start. The tick of the first levels store, or 0. */
static uint32_t wheel_asleep(dx_app_t *app, uint32_t ms, uint32_t every)
{
    uint32_t t0 = fake.ticks;
    uint32_t stored = 0;
    uint32_t t;

    for (t = 0; t <= ms; t += 100) {
        fake.ticks = dx_ticks_add(t0, t);
        if (t % every == 0) {
            fake_wheel(-1);
        }
        dx_app_step(app);
        if (stored == 0 && fake.store_count > 0) {
            stored = fake.ticks;
        }
    }
    return stored;
}

TEST(a_wheel_asleep_is_written_10_s_after_the_first_change)
{
    dx_app_t app;
    uint32_t t0;

    boot(&app, STAT, DX_UI_SOUND_ON);
    sleep_now(&app);
    t0 = fake.ticks;
    CHECK_INT(wheel_asleep(&app, 15000, 1000), dx_ticks_add(t0, DX_SAVE_MAX_MS));
}

TEST(a_wheel_at_its_limit_asleep_moves_no_write)
{
    dx_app_t app;
    uint32_t t0;

    boot(&app, STAT, DX_UI_SOUND_ON);
    fake.volume = 5;
    sleep_now(&app);
    t0 = fake.ticks;
    /* 5 to 0, then events at 0 that change nothing, every 500 ms. */
    CHECK_INT(wheel_asleep(&app, 6000, 500), dx_ticks_add(t0, DX_SAVE_QUIET_MS));
    CHECK_INT(fake.store_count, 1);
}

TEST(a_turn_just_before_the_wake_keeps_its_time)
{
    dx_app_t app;
    uint32_t turn;
    int i;

    boot(&app, STAT, DX_UI_SOUND_ON);
    sleep_now(&app);
    turn = fake.ticks;
    fake_wheel(-1);
    dx_app_step(&app);
    fake.ticks = dx_ticks_add(turn, 1900);
    fake.log[0] = '\0';
    fake_power();
    dx_app_step(&app);
    CHECK_INT(app.asleep, 0);
    for (i = 0; i < 40 && fake.store_count == 0; i++) {
        fake.ticks = dx_ticks_add(fake.ticks, 100);
        dx_app_step(&app);
    }
    CHECK_INT(fake.store_count, 1);
    CHECK(dx_ticks_since(turn, fake.ticks) <= DX_SAVE_QUIET_MS);
    /* The wake writes it before its frame. */
    {
        const char *save = strstr(fake.log, "deitrix: save PIPOS.SET ok\n");
        const char *on = strstr(fake.log, "deitrix: power on\n");

        CHECK(save != NULL && on != NULL && save < on);
    }
}

/* The header's "!" at its place, or NULL. */
static const fake_text_t *mark_drawn(void)
{
    const fake_text_t *t = fake_find_text("!");

    return t != NULL && t->x == DX_MARK_X ? t : NULL;
}

TEST(a_flush_that_worked_leaves_no_mark_on_the_wake_frame)
{
    dx_app_t app;
    int i;

    boot(&app, INV, DX_UI_SOUND_ON);
    count_knife(&app);
    fake.save_fail = 100000;
    for (i = 0; i < 400 && !dx_autosave_marked(); i++) {
        wait_step(&app);
    }
    CHECK_INT(dx_autosave_marked(), 1);
    fake.save_fail = 0;
    off(&app);
    CHECK(fake_find_save(DX_INV_NAME) != NULL);
    fake.ticks += 500;
    fake_clear_draws();
    fake_power();
    dx_app_step(&app);
    CHECK_INT(fake.presents, 1);
    CHECK(mark_drawn() == NULL);
}

TEST(a_failed_flush_shows_the_mark_on_the_wake_frame)
{
    dx_app_t app;

    boot(&app, INV, DX_UI_SOUND_ON);
    count_knife(&app);
    fake.save_fail = 100000;
    off(&app);
    CHECK_INT(dx_autosave_marked(), 0);
    fake.ticks += 500;
    fake_clear_draws();
    fake_power();
    dx_app_step(&app);
    CHECK_INT(fake.presents, 1);
    CHECK(mark_drawn() != NULL);
}

/* DATA on TAPES with one tape selected, UI sounds on Full, so a press
 * waits for the tape start sound. The clock moves 10 ms per wait. */
static void boot_tape(dx_app_t *app)
{
    boot(app, DATA, DX_UI_SOUND_FULL);
    dx_data_reset();
    fake_add_holo("BEACON.HTP", DX_HOLO_GAME, "Beacon", NULL);
    route(app, DX_UI_PAGE_NEXT);
    dx_app_step(app);
    fake.tick_step = 10;
    fake.log[0] = '\0';
}

TEST(power_off_in_the_tape_wait_gives_standby_and_no_tape)
{
    dx_app_t app;

    boot_tape(&app);
    dx_settings_set_tab(dx_content_settings(), INV); /* a change to write */
    fake_power();
    route(&app, DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 0);
    CHECK_INT(app.asleep, 1);
    CHECK(strstr(fake.log, "deitrix: power off\n") != NULL);
    CHECK(fake_find_save(DX_SETTINGS_NAME) != NULL);
    /* The next click wakes the ROM on TAPES. */
    fake_power();
    dx_app_step(&app);
    CHECK_INT(app.asleep, 0);
}

TEST(the_light_in_the_tape_wait_reaches_the_shell)
{
    dx_app_t app;

    boot_tape(&app);
    fake_light();
    route(&app, DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 1);
    CHECK_INT(app.light, 1);
}

TEST(the_wheel_in_the_tape_wait_reaches_the_shell)
{
    dx_app_t app;
    int i;

    boot_tape(&app);
    fake_wheel(-3);
    route(&app, DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 1);
    CHECK_INT(dx_content_settings()->volume, 65);
    CHECK_INT(dx_volume_shown(), 65);
    /* No tone after the tape: tape_stop is the last sound. */
    for (i = fake.audio_count - 1; i >= 0 && fake.audio[i].op != FAKE_AU_SAMPLE &&
                                   fake.audio[i].op != FAKE_AU_TONE; i--) {
    }
    CHECK(i >= 0);
    CHECK_INT(fake.audio[i].op, FAKE_AU_SAMPLE);
    CHECK_INT(fake.audio[i].n, DX_SFX_TAPE_STOP_LEN);
}

TEST(the_mode_in_the_tape_wait_reaches_the_shell)
{
    dx_app_t app;

    boot_tape(&app);
    fake_mode(MAP);
    route(&app, DX_UI_SELECT);
    CHECK_INT(app.tab, MAP);
    CHECK_INT(dx_content_settings()->last_tab, MAP);
}

/* Ten steps 100 ms apart: no screen's tick may run unless it has one. */
static void ten_steps(dx_app_t *app)
{
    int i;

    for (i = 0; i < 10; i++) {
        fake.ticks += 100;
        dx_app_step(app);
    }
}

/* The wake state belongs to the screen on show. */
static void check_wake_is_active(const dx_app_t *app)
{
    if (app->screens[app->tab]->tick == NULL) {
        CHECK_INT(app->wake_on, 0);
    }
}

TEST(a_mode_to_a_tab_with_no_tick_in_the_tape_wait)
{
    dx_app_t app;

    boot_tape(&app);
    fake_mode(MAP);
    route(&app, DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 1);
    CHECK_INT(app.tab, MAP);
    CHECK(app.screens[MAP]->tick == NULL);
    CHECK_INT(app.wake_on, 0);
    ten_steps(&app);
    CHECK_INT(app.tab, MAP);
    CHECK_INT(app.drawn_tab, MAP);
    CHECK(strstr(fake.log, "deitrix: tab=MAP\n") != NULL);
}

TEST(a_mode_to_a_tab_with_a_tick_in_the_tape_wait)
{
    dx_app_t app;

    boot_tape(&app);
    fake_mode(STAT);
    route(&app, DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 1);
    CHECK_INT(app.tab, STAT);
    /* STAT's enter starts its tick at once. */
    CHECK_INT(app.wake_on, 1);
    ten_steps(&app);
    CHECK_INT(app.drawn_tab, STAT);
    CHECK(strstr(fake.log, "deitrix: tab=STAT\n") != NULL);
}

TEST(a_mode_then_a_power_off_in_the_tape_wait)
{
    dx_app_t app;

    boot_tape(&app);
    fake_mode(MAP);
    fake_power();
    route(&app, DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 0);
    CHECK_INT(app.asleep, 1);
    CHECK_INT(app.tab, MAP);
    check_wake_is_active(&app);
    ten_steps(&app);
    fake_power();
    dx_app_step(&app);
    CHECK_INT(app.asleep, 0);
    CHECK_INT(app.tab, MAP);
    check_wake_is_active(&app);
    ten_steps(&app);
    CHECK_INT(app.drawn_tab, MAP);
}

TEST(a_power_off_then_a_mode_in_the_tape_wait)
{
    dx_app_t app;

    boot_tape(&app);
    fake_power();
    fake_mode(MAP);
    route(&app, DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 0);
    CHECK_INT(app.asleep, 1);
    ten_steps(&app);
    fake_power();
    dx_app_step(&app);
    CHECK_INT(app.asleep, 0);
    CHECK_INT(app.tab, MAP);
    check_wake_is_active(&app);
    ten_steps(&app);
    CHECK_INT(app.drawn_tab, MAP);
}

TEST(twelve_wheel_events_then_a_power_off_in_the_tape_wait)
{
    dx_app_t app;
    int i;

    boot_tape(&app);
    dx_settings_set_tab(dx_content_settings(), INV); /* a change to write */
    for (i = 0; i < 12; i++) {
        fake_wheel(-1);
    }
    fake_power();
    route(&app, DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 0);
    CHECK_INT(app.asleep, 1);
    CHECK(strstr(fake.log, "deitrix: power off\n") != NULL);
    CHECK(fake_find_save(DX_SETTINGS_NAME) != NULL);
    CHECK_INT(dx_autosave_marked(), 0);
    CHECK_INT(dx_content_settings()->volume, fake.volume);
}

TEST(twelve_mode_events_then_a_light_in_the_tape_wait)
{
    dx_app_t app;
    int i;

    boot_tape(&app);
    for (i = 0; i < 11; i++) {
        fake_mode(i % 2 ? STAT : INV);
    }
    fake_mode(MAP);
    fake_light();
    route(&app, DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 1);
    CHECK_INT(app.tab, MAP);
    CHECK_INT(app.light, 1);
    check_wake_is_active(&app);
}

TEST(off_then_on_in_the_tape_wait_holds_the_tape)
{
    dx_app_t app;

    /* Two clicks: the off held the tape, the on wakes the ROM on TAPES,
     * and no launch cut the start sound. */
    boot_tape(&app);
    fake_power();
    fake_power();
    route(&app, DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 0);
    CHECK(strstr(fake.log, "deitrix: tape held for power off\n") != NULL);
    CHECK_INT(app.asleep, 0);
    CHECK_INT(app.tab, DATA);
    /* A second push starts the tape. */
    route(&app, DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 1);
    /* Light on then off: no light. */
    boot_tape(&app);
    fake_light();
    fake_light();
    route(&app, DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 1);
    CHECK_INT(app.light, 0);
}

TEST(off_then_light_in_the_tape_wait_stays_asleep)
{
    dx_app_t app;

    boot_tape(&app);
    fake_power();
    fake_light();
    route(&app, DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 0);
    CHECK(strstr(fake.log, "deitrix: tape held for power off\n") != NULL);
    CHECK_INT(app.asleep, 1);
    CHECK_INT(app.light, 0);
    ten_steps(&app);
    CHECK_INT(app.asleep, 1);
    /* The next light click turns the screen on: awake, no light. */
    fake_light();
    CHECK_INT(fake.screen, DX_SCREEN_ON);
    dx_app_step(&app);
    CHECK_INT(app.asleep, 0);
    CHECK_INT(app.light, 0);
    CHECK_INT(app.tab, DATA);
}

TEST(light_then_off_in_the_tape_wait_stays_asleep)
{
    dx_app_t app;

    boot_tape(&app);
    fake_light();
    fake_power();
    route(&app, DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 0);
    CHECK_INT(app.asleep, 1);
    CHECK_INT(app.light, 0);
}

TEST(ten_screen_events_in_the_tape_wait)
{
    dx_app_t app;
    int i;

    /* Ending on off: asleep, held. */
    boot_tape(&app);
    for (i = 0; i < 9; i++) {
        fake_light();
    }
    fake_power();
    route(&app, DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 0);
    CHECK_INT(app.asleep, 1);
    CHECK_INT(app.light, 0);
    /* Ending on on after an earlier off: held, awake. */
    boot_tape(&app);
    fake_power();
    fake_power();
    for (i = 0; i < 8; i++) {
        fake_light();
    }
    route(&app, DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 0);
    CHECK_INT(app.asleep, 0);
    CHECK_INT(app.light, 0);
    CHECK_INT(app.tab, DATA);
}

TEST(a_mode_in_the_light_in_the_tape_wait)
{
    dx_app_t app;

    boot_tape(&app);
    fake_light();
    fake_mode(MAP);
    route(&app, DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 1);
    CHECK_INT(app.light, 1);
    CHECK_INT(app.tab, MAP);
    check_wake_is_active(&app);
    ten_steps(&app);
    CHECK_INT(app.tab, MAP);
}

/* ---- An audio item ------------------------------------------------------ */

/* DATA on TAPES with VOICE.HTP, six seconds of audio, on the tape when
 * `slot` is 1, playing for 2500 ms. */
static void boot_item(dx_app_t *app, int slot)
{
    int i;

    boot(app, DATA, DX_UI_SOUND_ON);
    fake.sysinfo.hw_flags |= DX_HW_TAPE;
    dx_data_reset();
    fake_add_item("VOICE.HTP", DX_HOLO_AUDIO, "Field recording", slot, DX_RATE_LO, 0, 48000);
    route(app, DX_UI_PAGE_NEXT);
    dx_app_step(app);
    route(app, DX_UI_SELECT);
    dx_app_step(app);
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    for (i = 0; i < 10; i++) {
        fake.ticks += 250;
        dx_app_step(app);
    }
}

/* The at= of the last pause line, or -1. */
static long pause_at(void)
{
    const char *p = fake.log, *last = NULL;

    while ((p = strstr(p, "deitrix: item pause VOICE.HTP at=")) != NULL) {
        last = p++;
    }
    return last == NULL ? -1 : strtol(strchr(last, '=') + 1, NULL, 10);
}

TEST(standby_pauses_the_item_and_the_wake_starts_no_sound)
{
    dx_app_t app;
    const char *pause, *off_line;
    char want[80];
    long at;

    boot_item(&app, 0);
    fake.log[0] = '\0';
    off(&app);
    CHECK_INT(app.asleep, 1);
    pause = strstr(fake.log, "deitrix: item pause");
    off_line = strstr(fake.log, "deitrix: power off");
    CHECK(pause != NULL && off_line != NULL && pause < off_line);
    CHECK_INT(dx_voice_state(), DX_VOICE_PAUSED);
    at = pause_at();
    CHECK(at >= 8000);
    /* An hour asleep: no audio call. */
    fake.audio_count = 0;
    fake.ticks += 3600000u;
    dx_app_step(&app);
    CHECK_INT(fake.audio_count, 0);
    fake_clear_draws();
    fake_power();
    dx_app_step(&app);
    CHECK_INT(app.asleep, 0);
    CHECK_INT(dx_voice_state(), DX_VOICE_PAUSED);
    CHECK_INT(fake_audio_ops(FAKE_AU_SAMPLE), 0);
    CHECK_INT(fake_audio_ops(FAKE_AU_QUEUE), 0);
    tfmt(want, sizeof(want), "Paused 00:%02ld", at / 8000);
    CHECK(fake_find_text(want) != NULL);
    route(&app, DX_UI_SELECT);
    tfmt(want, sizeof(want), "deitrix: item play VOICE.HTP rate=8000 at=%ld\n", at);
    CHECK(strstr(fake.log, want) != NULL);
    dx_voice_stop();
}

TEST(a_tape_pulled_in_standby_drops_the_item_at_the_wake)
{
    dx_app_t app;

    boot_item(&app, 1);
    off(&app);
    CHECK_INT(dx_voice_state(), DX_VOICE_PAUSED);
    fake_tape_pull();
    fake.ticks += 3600000u;
    dx_app_step(&app);
    fake.log[0] = '\0';
    fake_power();
    dx_app_step(&app);
    dx_app_step(&app);
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    /* The frame line of TAPES ends with an empty line. */
    {
        const char *p = fake.log, *last = NULL;

        while ((p = strstr(p, "deitrix: data tapes ")) != NULL) {
            last = p++;
        }
        CHECK(last != NULL && strstr(last, " | \n") == strchr(last, '|') - 1);
    }
    dx_voice_stop();
}

TEST(the_light_leaves_the_item_playing)
{
    dx_app_t app;
    int stops;

    boot_item(&app, 0);
    stops = fake_audio_ops(FAKE_AU_STOP);
    fake_light();
    dx_app_step(&app);
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), stops);
    /* A push in the light changes nothing. */
    route(&app, DX_UI_SELECT);
    dx_app_step(&app);
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), stops);
    dx_voice_stop();
}
