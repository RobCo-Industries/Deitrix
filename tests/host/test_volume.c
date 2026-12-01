/* The volume wheel: the volume service, its footer indicator and the
 * stores, against the fake platform. */
#include "rc_test.h"
#include "tfmt.h"

#include <string.h>

#include "app.h"
#include "content.h"
#include "fake_platform.h"
#include "screens/data_view.h"
#include "screens/screens.h"
#include "services/services.h"
#include "ui/frame.h"

#define CHECK_INT(a, b) CHECK_EQ((int64_t)(a), (int64_t)(b))

#define MOVE_HZ 1400
#define DENY_HZ 180
#define T0      1000u

static unsigned flags;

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

/* A kernel of ABI 1.6 whose master and save both hold `level`, with the
 * autosave and the volume service started at T0. */
static void boot(uint32_t level)
{
    fake_reset();
    fake.sysinfo.abi_version = DX_ABI_1_6;
    fake.ticks = T0;
    fake.volume = level;
    dx_ui_sound_block(0);
    dx_ui_sound_enable(DX_UI_SOUND_ON);
    dx_content_load();
    dx_content_load_saves((uint8_t)level);
    dx_autosave_attach(dx_content_settings(), dx_content_items());
    dx_service_autosave.init(fake.ticks);
    dx_service_volume.init(fake.ticks);
    fake.log[0] = '\0';
}

/* The wheel moved the master to `level` at `t`: the kernel holds it, the
 * ROM is told, and the autosave sees the change at once, as the shell
 * wakes every service after an event. */
static void note_at(int level, uint32_t t)
{
    fake.ticks = t;
    fake.volume = (uint32_t)level;
    dx_volume_note(level, t);
    flags = 0;
    dx_service_autosave.tick(t, &flags);
}

/* Ticks the autosave each 100 ms up to `end`. */
static void run_to(uint32_t end)
{
    while (fake.ticks < end) {
        fake.ticks += 100;
        flags = 0;
        dx_service_autosave.tick(fake.ticks, &flags);
    }
}

static int saved_volume(void)
{
    fake_save_t *s = fake_find_save(DX_SETTINGS_NAME);
    dx_settings_t got;

    if (s == NULL) {
        return -1;
    }
    dx_settings_decode(&got, s->data, (int32_t)s->size, 0);
    return got.volume;
}

TEST(a_turn_shows_and_ends)
{
    boot(80);
    CHECK_INT(dx_volume_shown(), -1);
    note_at(70, T0);
    CHECK_INT(dx_volume_shown(), 70);
    flags = 0;
    CHECK_INT(dx_service_volume.tick(T0 + 1499, &flags), T0 + DX_VOLUME_SHOW_MS);
    CHECK_INT(dx_volume_shown(), 70);
    CHECK_INT(flags, 0);
    CHECK_INT(dx_service_volume.tick(T0 + 1500, &flags), 0);
    CHECK_INT(dx_volume_shown(), -1);
    CHECK(flags & DX_UI_DIRTY);
}

TEST(a_second_turn_restarts_the_time)
{
    boot(80);
    note_at(75, T0);
    note_at(70, T0 + 1000);
    flags = 0;
    CHECK_INT(dx_service_volume.tick(T0 + 2400, &flags), T0 + 2500);
    CHECK_INT(dx_volume_shown(), 70);
    CHECK_INT(dx_service_volume.tick(T0 + 2500, &flags), 0);
    CHECK_INT(dx_volume_shown(), -1);
}

TEST(a_turn_reaches_both_saves_once)
{
    int i;

    boot(80);
    for (i = 0; i < 5; i++) {
        note_at(75 - 5 * i, T0 + 100u * (uint32_t)i);
    }
    CHECK_INT(dx_content_settings()->volume, 55);
    run_to(T0 + 400 + DX_SAVE_QUIET_MS - 100);
    CHECK_INT(fake.save_writes, 0);
    CHECK_INT(fake.store_count, 0);
    run_to(T0 + 400 + DX_SAVE_QUIET_MS + 1000);
    CHECK_INT(fake.save_writes, 1);
    CHECK_INT(saved_volume(), 55);
    CHECK_INT(fake.store_count, 1);
    CHECK_INT(fake.stored[4], 55);
    CHECK_INT(count_in_log("deitrix: save DEITRIX.SAV ok\n"), 1);
    CHECK_INT(count_in_log("deitrix: save PIPOS.SET ok\n"), 1);
    /* The ROM never set the master for the turn. */
    CHECK_INT(fake_audio_ops(FAKE_AU_VOLUME), 0);
    CHECK_INT(fake.level_set_count, 0);
}

TEST(a_long_turn_stores_at_the_max)
{
    uint32_t ms;
    uint32_t first = 0;

    boot(80);
    for (ms = 0; ms <= 12000; ms += 100) {
        if (ms % 500 == 0) {
            note_at(ms % 1000 == 0 ? 75 : 80, T0 + ms);
        } else {
            fake.ticks = T0 + ms;
            flags = 0;
            dx_service_autosave.tick(fake.ticks, &flags);
        }
        if (first == 0 && fake.save_writes > 0) {
            first = ms;
            CHECK_INT(fake.store_count, 1);
        }
    }
    CHECK_INT(first, DX_SAVE_MAX_MS);
    CHECK_INT(count_in_log("deitrix: save DEITRIX.SAV ok\n"), 1);
    CHECK_INT(count_in_log("deitrix: save PIPOS.SET ok\n"), 1);
}

TEST(a_turn_at_a_limit)
{
    boot(100);
    note_at(100, T0);
    CHECK_INT(dx_volume_shown(), 100);
    run_to(T0 + 12000);
    CHECK_INT(fake.save_writes, 0);
    CHECK_INT(fake.store_count, 0);
    CHECK_INT(fake.tone_count, 1);
    CHECK_INT(fake.tones[0][0], DENY_HZ);
}

TEST(the_tone_follows_the_setting)
{
    boot(80);
    note_at(75, T0);
    CHECK_INT(fake.tone_count, 1);
    CHECK_INT(fake.tones[0][0], MOVE_HZ);
    /* UI sounds off. */
    dx_ui_sound_enable(DX_UI_SOUND_OFF);
    note_at(70, T0 + 100);
    CHECK_INT(fake.tone_count, 1);
    /* A station plays: it blocks the UI sounds. */
    dx_ui_sound_enable(DX_UI_SOUND_ON);
    dx_ui_sound_block(1);
    note_at(65, T0 + 200);
    CHECK_INT(fake.tone_count, 1);
    dx_ui_sound_block(0);
    /* Full: still a tone, never a table. */
    fake.sysinfo.hw_flags = DX_HW_AUDIO | DX_HW_AUDIO_MID;
    CHECK_INT(dx_sfx_full(), 1);
    dx_ui_sound_enable(DX_UI_SOUND_FULL);
    note_at(60, T0 + 300);
    CHECK_INT(fake.tone_count, 2);
    CHECK_INT(fake.tones[1][0], MOVE_HZ);
    CHECK_INT(fake.au_starts, 0);
    CHECK_INT(fake.seq_count, 0);
    dx_ui_sound_enable(DX_UI_SOUND_ON);
}

TEST(sync_reads_the_master)
{
    boot(80);
    fake.volume = 60;
    CHECK_INT(dx_volume_sync(), 1);
    CHECK_INT(dx_content_settings()->volume, 60);
    CHECK_INT(dx_volume_shown(), -1);
    CHECK_INT(fake.tone_count, 0);
    flags = 0;
    dx_service_autosave.tick(fake.ticks, &flags);
    run_to(T0 + DX_SAVE_QUIET_MS + 1000);
    CHECK_INT(fake.store_count, 1);
    CHECK_INT(fake.stored[4], 60);
    CHECK_INT(saved_volume(), 60);
    CHECK_INT(dx_volume_sync(), 0);
    /* A master that cannot be read changes nothing. */
    fake.sysinfo.abi_version = DX_ABI_1_5;
    fake.volume = 30;
    CHECK_INT(dx_volume_sync(), 0);
    CHECK_INT(dx_content_settings()->volume, 60);
}

/* ---- Through the shell ---------------------------------------------------- */

static const char *p_hint(void *st)
{
    (void)st;
    return "PROBE HINT";
}

static void p_draw(void *st, const dx_ctx_t *ctx, dx_rect_t area)
{
    (void)st;
    ctx->gfx->text(area.x, area.y, "BODY", ctx->theme.fg, DX_COLOR_NONE, 1);
}

static const dx_screen_t probe = { "AAA", NULL, NULL, NULL, NULL, p_draw, p_hint, NULL };
static const dx_screen_t *const probe_table[] = { &probe };
static const dx_service_t *const svcs[] = { &dx_service_autosave, &dx_service_tapes,
                                            &dx_service_volume };
static dx_app_t app;

/* The probe app on a kernel at 100, its first frame drawn. */
static void shell_start(void)
{
    boot(100);
    CHECK_INT(dx_app_init(&app, probe_table, 1), 0);
    CHECK_INT(dx_app_start_services(&app, svcs, 3), 0);
    dx_app_step(&app);
    CHECK(strstr(fake.log, "deitrix: ready\n") != NULL);
    fake.log[0] = '\0';
    fake_clear_draws();
}

/* The draw calls of the footer: from its rule to the present. */
static const char *footer_part(void)
{
    return strstr(fake.draws, "line 0 215 319 215 fg\n");
}

TEST(a_wheel_event_through_the_shell)
{
    static char body_hidden[FAKE_DRAW_SIZE];
    static char body_shown[FAKE_DRAW_SIZE];
    static char own[FAKE_DRAW_SIZE];
    const char *f;
    dx_ctx_t c;

    shell_start();
    fake_wheel(-2);
    dx_app_step(&app); /* routes the event */
    CHECK_INT(fake.presents, 0);
    dx_app_step(&app); /* draws the frame */
    CHECK_INT(fake.presents, 1);
    CHECK_STR(fake.log, "deitrix: volume shown=90\n");
    CHECK(fake_find_text("VOLUME") != NULL);
    CHECK(fake_find_text("90") != NULL);
    CHECK(fake_find_text("PROBE HINT") == NULL);
    f = footer_part();
    CHECK(f != NULL);
    if (f == NULL) {
        return;
    }
    tfmt(body_shown, sizeof(body_shown), "%.*s", (int)(f - fake.draws), fake.draws);
    tfmt(own, sizeof(own), "%s", f);
    /* The footer part is the indicator and nothing else. */
    fake_clear_draws();
    c = fake_ctx();
    dx_frame_volume(&c, 90);
    CHECK(fake_all_points_inside((dx_rect_t){ 0, DX_FOOTER_RULE, DX_SCREEN_W,
                                              DX_SCREEN_H - DX_FOOTER_RULE }));
    CHECK(strncmp(own, fake.draws, strlen(fake.draws)) == 0);
    CHECK_STR(own + strlen(fake.draws), "present\n");
    /* 1500 ms later: one frame with the hint again. */
    fake.log[0] = '\0';
    fake_clear_draws();
    fake.ticks += DX_VOLUME_SHOW_MS;
    dx_app_step(&app);
    CHECK_INT(fake.presents, 1);
    CHECK_STR(fake.log, "deitrix: volume hidden\n");
    CHECK(fake_find_text("PROBE HINT") != NULL);
    CHECK(fake_find_text("VOLUME") == NULL);
    f = footer_part();
    CHECK(f != NULL);
    if (f == NULL) {
        return;
    }
    tfmt(body_hidden, sizeof(body_hidden), "%.*s", (int)(f - fake.draws), fake.draws);
    CHECK_STR(body_shown, body_hidden);
    /* Nothing more. */
    fake.log[0] = '\0';
    dx_app_step(&app);
    CHECK_INT(fake.presents, 1);
    CHECK_STR(fake.log, "");
}

TEST(the_footer_order)
{
    shell_start();
    fake.sysinfo.abi_version = DX_ABI_1_6;
    fake.sysinfo.hw_flags = DX_HW_TAPE;
    /* The tape service reads the slot at its init: start it again. */
    dx_service_tapes.init(fake.ticks);
    app.notice = "SHELL NOTICE";
    fake.holo_events = DX_HOLO_EV_INSERTED;
    fake_push(DX_EV_TAPE, 0, (int32_t)DX_HOLO_EV_INSERTED);
    dx_app_step(&app); /* the hint: the services look at the slot */
    dx_app_step(&app); /* the slot notice shows */
    CHECK(dx_tapes_notice() != NULL);
    CHECK(fake_find_text(DX_TAPES_IN) != NULL);
    fake_wheel(-1);
    dx_app_step(&app);
    fake_clear_draws();
    dx_app_step(&app);
    CHECK(fake_find_text("VOLUME") != NULL);
    CHECK(fake_find_text(DX_TAPES_IN) == NULL);
    CHECK(fake_find_text("SHELL NOTICE") == NULL);
    /* The wheel event did not end the shell's notice. */
    CHECK_STR(app.notice, "SHELL NOTICE");
    fake_clear_draws();
    fake.ticks += DX_VOLUME_SHOW_MS;
    dx_app_step(&app);
    CHECK(fake_find_text("VOLUME") == NULL);
    CHECK(fake_find_text(DX_TAPES_IN) != NULL);
    fake_clear_draws();
    fake.ticks += DX_NOTICE_MS;
    dx_app_step(&app);
    CHECK(dx_tapes_notice() == NULL);
    CHECK(fake_find_text("SHELL NOTICE") != NULL);
}

TEST(the_wheel_works_in_the_light)
{
    const char *f;
    int tones;

    shell_start();
    fake_light();
    dx_app_step(&app);
    CHECK_INT(app.light, 1);
    fake_clear_draws();
    tones = fake.tone_count;
    fake_wheel(-1);
    dx_app_step(&app); /* routes the event */
    dx_app_step(&app); /* draws the frame */
    CHECK_INT(fake.presents, 1);
    CHECK_INT(fake.tone_count, tones + 1);
    CHECK(strstr(fake.log, "deitrix: volume shown=95\n") != NULL);
    f = footer_part();
    CHECK(f != NULL);
    if (f == NULL) {
        return;
    }
    CHECK(strstr(f, "\"VOLUME\"") != NULL);
    CHECK(strstr(f, "\"95\"") != NULL);
    CHECK(fake_find_text("PROBE HINT") == NULL);
}

TEST(a_bad_master_event_is_dropped)
{
    shell_start();
    app.notice = "SHELL NOTICE";
    fake_push(DX_EV_SYSTEM, DX_SYSEV_MASTER, -1);
    fake_push(DX_EV_SYSTEM, DX_SYSEV_MASTER, 101);
    fake_push(DX_EV_SYSTEM, 7, 50);
    dx_app_step(&app);
    dx_app_step(&app);
    dx_app_step(&app);
    dx_app_step(&app);
    CHECK_INT(fake.presents, 0);
    CHECK_INT(fake.tone_count, 0);
    CHECK_INT(dx_volume_shown(), -1);
    CHECK_STR(app.notice, "SHELL NOTICE");
    CHECK_INT(dx_content_settings()->volume, 100);
}

/* ---- With the ROM's screens ------------------------------------------------ */

#define TAB_DATA 2

static const dx_service_t *const rom_svcs[] = { &dx_service_autosave, &dx_service_volume };

static void route(int type)
{
    dx_ui_event_t ev = { type, 0, 0 };

    dx_app_route(&app, &ev);
}

static void rom_start(void)
{
    boot(80);
    dx_data_reset();
    CHECK_INT(dx_app_init(&app, dx_rom_screens, dx_rom_screen_count), 0);
    CHECK_INT(dx_app_start_services(&app, rom_svcs, 2), 0);
    dx_app_set_tab(&app, TAB_DATA);
    dx_app_step(&app);
}

TEST(the_audio_row_follows_in_the_same_step)
{
    const fake_text_t *t;
    int i, found = 0;

    rom_start();
    route(DX_UI_PAGE_PREV); /* SETTINGS */
    route(DX_UI_SELECT);    /* the audio page */
    CHECK(dx_data_audio_is_open());
    dx_app_step(&app);
    fake_clear_draws();
    fake_wheel(-2);
    dx_app_step(&app); /* routes the event */
    dx_app_step(&app); /* draws */
    CHECK_INT(fake.presents, 1);
    for (i = 0; i < fake.text_count; i++) {
        t = &fake.texts[i];
        if (strcmp(t->text, "70") == 0 && t->y < DX_FOOTER_RULE) {
            found = 1;
        }
    }
    CHECK(found);
}

TEST(a_tape_return_syncs_the_master)
{
    int i, tones;

    rom_start();
    fake_add_holo("TOOL.HTP", DX_HOLO_UTILITY, "Tool", NULL);
    route(DX_UI_PAGE_NEXT); /* TAPES */
    dx_app_step(&app);
    fake.launch_volume_on = 1;
    fake.launch_volume = 60;
    fake.log[0] = '\0';
    tones = fake.tone_count;
    route(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 1);
    CHECK_INT(dx_content_settings()->volume, 60);
    CHECK_INT(dx_volume_shown(), -1);
    /* The push plays its own sound: the sync adds no move or deny tone. */
    for (i = tones; i < fake.tone_count; i++) {
        CHECK(fake.tones[i][0] != MOVE_HZ && fake.tones[i][0] != DENY_HZ);
    }
    CHECK(strstr(fake.log, "deitrix: volume") == NULL);
    /* The step after the launch: the autosave sees the change. */
    dx_app_step(&app);
    CHECK_INT(fake.store_count, 0);
    fake.ticks += DX_SAVE_QUIET_MS + 100;
    dx_app_step(&app);
    CHECK_INT(fake.store_count, 1);
    CHECK_INT(fake.stored[4], 60);
    CHECK_INT(saved_volume(), 60);
    CHECK(strstr(fake.log, "deitrix: volume") == NULL);
}

/* The audio page open on SETTINGS, adjusting its Volume row. */
static void audio_adjust(void)
{
    rom_start();
    route(DX_UI_PAGE_PREV); /* SETTINGS */
    route(DX_UI_SELECT);    /* the audio page */
    route(DX_UI_SELECT);    /* adjust Volume */
    CHECK(dx_data_audio_adjusting());
    dx_app_step(&app);
}

/* 1 when a text call shows `text` in the footer, or above it with
 * `body` set. */
static int shows(const char *text, int body)
{
    int i;

    for (i = 0; i < fake.text_count; i++) {
        if (strcmp(fake.texts[i].text, text) == 0 &&
            (body ? fake.texts[i].y < DX_FOOTER_RULE : fake.texts[i].y > DX_FOOTER_RULE)) {
            return 1;
        }
    }
    return 0;
}

TEST(a_knob_step_ahead_of_a_wheel_event_stores_the_live_master)
{
    int32_t live;

    audio_adjust();
    /* The wheel moves the master at once; its event waits behind the
     * knob step, which reads the new master and steps it again. */
    fake.volume = 70;
    route(DX_UI_DOWN);
    live = (int32_t)fake.volume;
    CHECK(live != 70);
    fake_push(DX_EV_SYSTEM, DX_SYSEV_MASTER, 70);
    dx_app_step(&app);
    CHECK_INT(dx_content_settings()->volume, live);
    CHECK_INT(dx_volume_shown(), live);
    fake.ticks += DX_SAVE_MAX_MS + 100;
    dx_app_step(&app);
    CHECK_INT(fake.store_count, 1);
    CHECK_INT(fake.stored[4], live);
    CHECK_INT(saved_volume(), live);
    CHECK_INT(fake.volume, live);
}

TEST(the_indicator_follows_a_tape_that_moved_the_master)
{
    rom_start();
    fake_add_holo("TOOL.HTP", DX_HOLO_UTILITY, "Tool", NULL);
    route(DX_UI_PAGE_NEXT); /* TAPES */
    dx_app_step(&app);
    fake_wheel(-1);
    dx_app_step(&app);
    dx_app_step(&app);
    CHECK_INT(dx_volume_shown(), 75);
    fake.launch_volume_on = 1;
    fake.launch_volume = 60;
    route(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 1);
    CHECK_INT(dx_content_settings()->volume, 60);
    CHECK_INT(dx_volume_shown(), 60);
    fake_clear_draws();
    dx_app_step(&app);
    CHECK(fake_find_text("VOLUME") != NULL);
    CHECK(shows("60", 0));
    CHECK(!shows("75", 0));
}

TEST(the_audio_row_and_the_indicator_agree_after_a_knob_step)
{
    char want[8];

    audio_adjust();
    fake_wheel(-1);
    dx_app_step(&app);
    dx_app_step(&app);
    CHECK_INT(dx_volume_shown(), 75);
    route(DX_UI_DOWN);
    CHECK(fake.volume != 75);
    tfmt(want, sizeof(want), "%d", (int)fake.volume);
    fake_clear_draws();
    dx_app_step(&app);
    CHECK_INT(dx_volume_shown(), (int)fake.volume);
    CHECK(shows(want, 1));
    CHECK(shows(want, 0));
    CHECK(!shows("75", 0));
}

/* ---- Moved or not, against the copy ---------------------------------------- */

/* A wheel event with value `hint` while the kernel's master is `master`,
 * or cannot be read when `master` is negative. */
static void note_live(int hint, int master, uint32_t t)
{
    fake.ticks = t;
    if (master >= 0) {
        fake.sysinfo.abi_version = DX_ABI_1_6;
        fake.volume = (uint32_t)master;
    } else {
        fake.sysinfo.abi_version = DX_ABI_1_5;
    }
    dx_volume_note(hint, t);
    fake.sysinfo.abi_version = DX_ABI_1_6;
    flags = 0;
    dx_service_autosave.tick(t, &flags);
}

TEST(two_queued_events_both_move)
{
    boot(60);
    note_live(65, 70, T0);
    note_live(70, 70, T0 + 10);
    CHECK_INT(fake.tone_count, 2);
    CHECK_INT(fake.tones[0][0], MOVE_HZ);
    CHECK_INT(fake.tones[1][0], MOVE_HZ);
    CHECK_INT(dx_content_settings()->volume, 70);
    run_to(T0 + DX_SAVE_MAX_MS + 1000);
    CHECK_INT(fake.store_count, 1);
    CHECK_INT(fake.stored[4], 70);
    CHECK_INT(saved_volume(), 70);
}

TEST(an_event_at_the_top_denies)
{
    boot(100);
    note_live(100, 100, T0);
    CHECK_INT(fake.tone_count, 1);
    CHECK_INT(fake.tones[0][0], DENY_HZ);
    run_to(T0 + DX_SAVE_MAX_MS + 1000);
    CHECK_INT(fake.store_count, 0);
    CHECK_INT(fake.save_writes, 0);
}

TEST(a_move_to_the_top_then_a_deny)
{
    boot(95);
    note_live(100, 100, T0);
    note_live(100, 100, T0 + 10);
    CHECK_INT(fake.tone_count, 2);
    CHECK_INT(fake.tones[0][0], MOVE_HZ);
    CHECK_INT(fake.tones[1][0], DENY_HZ);
    CHECK_INT(dx_content_settings()->volume, 100);
}

TEST(a_step_between_events_resets_the_known_level)
{
    boot(65);
    note_live(70, 70, T0);
    /* A step of the audio page moves the master and the copy. */
    fake.volume = 80;
    CHECK(dx_settings_set_volume(dx_content_settings(), 80));
    note_live(85, 85, T0 + 100);
    CHECK_INT(fake.tone_count, 2);
    CHECK_INT(fake.tones[1][0], MOVE_HZ);
    CHECK_INT(dx_content_settings()->volume, 85);
}

TEST(a_step_to_the_top_then_an_event_at_the_top_denies)
{
    boot(65);
    note_live(70, 70, T0);
    fake.volume = 100;
    CHECK(dx_settings_set_volume(dx_content_settings(), 100));
    note_live(100, 100, T0 + 100);
    CHECK_INT(fake.tone_count, 2);
    CHECK_INT(fake.tones[1][0], DENY_HZ);
}

TEST(a_failed_read_stores_the_event_value)
{
    boot(60);
    note_live(65, -1, T0);
    CHECK_INT(dx_content_settings()->volume, 65);
    note_live(65, -1, T0 + 10);
    CHECK_INT(fake.tone_count, 2);
    CHECK_INT(fake.tones[0][0], MOVE_HZ);
    CHECK_INT(fake.tones[1][0], DENY_HZ);
}
