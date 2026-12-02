/* A tape that goes in starts its start item by itself, against the fake
 * platform, on the ROM's screens with the sample card and the six
 * services as dx_main starts them, with the tape slot on. */
#include "rc_test.h"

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

#define CHECK_INT(a, b) CHECK_EQ((int64_t)(a), (int64_t)(b))

#define T0       1000u
#define PCM_SIZE 256000
enum { STAT, INV, DATA, MAP, RADIO };

static const dx_service_t *const services[] = { &dx_service_radio, &dx_service_hum,
                                                &dx_service_autosave, &dx_service_uptime,
                                                &dx_service_tapes, &dx_service_volume };

static const char LABEL_B[] = "version = 1\n[tape]\nstart = B.HTP\n";
static const char LABEL_NOPE[] = "version = 1\n[tape]\nstart = NOPE.HTP\n";

static void remember(int tab)
{
    dx_settings_set_tab(dx_content_settings(), tab);
}

/* The ROM as dx_main starts it, on `tab`, with the tape slot, its first
 * frame drawn, the log, the draws and the audio calls cleared. */
static void boot(dx_app_t *app, int tab, int sound)
{
    fake_reset();
    CHECK(fake_load_tree("content", "") > 0);
    fake_add_fill("/PIPBOY/DATA/RADIO/HEARTH.PCM", PCM_SIZE, 128);
    fake_add_fill("/PIPBOY/DATA/RADIO/DRIFT.PCM", PCM_SIZE, 128);
    fake.ticks = T0;
    fake.sysinfo.hw_flags = DX_HW_AUDIO | DX_HW_AUDIO_MID | DX_HW_TAPE;
    fake.volume = 80;
    dx_ui_sound_block(0);
    dx_inv_screen_reset();
    dx_radio_screen_reset();
    dx_data_reset();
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
    fake.ticks += 1000;
    dx_app_step(app);
    fake.log[0] = '\0';
    fake_clear_draws();
    fake.audio_count = 0;
    fake.tone_count = 0;
}

static void steps(dx_app_t *app, int n)
{
    while (n-- > 0) {
        dx_app_step(app);
    }
}

/* The slot reports `bits`: one DX_EV_TAPE event and two steps. */
static void tape_in(dx_app_t *app, uint32_t bits)
{
    fake.holo_events = bits;
    fake_push(DX_EV_TAPE, 0, 0);
    fake_clear_draws();
    steps(app, 2);
}

/* 1 when `text` was drawn in the footer, at y 220. */
static int footer(const char *text)
{
    const fake_text_t *t = fake_find_text(text);

    return t != NULL && t->y == 220;
}

/* A step that draws whatever is dirty, with the draws cleared first. */
static void redraw(dx_app_t *app)
{
    fake_clear_draws();
    app->dirty = 1;
    dx_app_step(app);
}

static int logged(const char *text)
{
    return strstr(fake.log, text) != NULL;
}

/* 1 when `a` stands in the log before `b`. */
static int before(const char *a, const char *b)
{
    const char *x = strstr(fake.log, a);
    const char *y = strstr(fake.log, b);

    return x != NULL && y != NULL && x < y;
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

/* DATA on TAPES. */
static void to_tapes(dx_app_t *app)
{
    const dx_ui_event_t ev = { DX_UI_PAGE_NEXT, 0, 0 };

    dx_app_set_tab(app, DATA);
    dx_app_route(app, &ev);
    dx_app_step(app);
    fake.log[0] = '\0';
}

static void audio_tape(const char *file, const char *title)
{
    fake_add_item(file, DX_HOLO_AUDIO, title, 1, DX_RATE_LO, 0, 48000);
}

/* The last frame line of TAPES. */
static const char *tapes_line(void)
{
    const char *p = fake.log, *last = NULL;

    while ((p = strstr(p, "deitrix: data tapes sel=")) != NULL) {
        last = p;
        p++;
    }
    return last;
}

TEST(one_program_starts_on_any_tab)
{
    dx_app_t app;

    boot(&app, STAT, DX_UI_SOUND_ON);
    dx_settings_set_tab(dx_content_settings(), INV); /* a change that waits */
    CHECK_INT(dx_radio_play(0, fake.ticks), 0);
    CHECK(dx_radio_state() != DX_RADIO_OFF);
    fake.log[0] = '\0';
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK_INT(fake.launch_count, 1);
    CHECK_STR(fake.launch_file, "S.HTP");
    CHECK(before("deitrix: autorun program S.HTP\n", "deitrix: data launch S.HTP\n"));
    CHECK(fake.launch_writes_at >= 1);
    CHECK(fake.launch_stops_at >= 1);
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(app.tab, STAT);
    redraw(&app);
    CHECK(footer("Tape ended, status 0."));
    dx_voice_stop();
}

TEST(a_program_and_its_data_count_as_one)
{
    dx_app_t app;

    boot(&app, STAT, DX_UI_SOUND_ON);
    fake_add_slot_holo("G.HTP", DX_HOLO_GAME, "G");
    fake_add_slot_holo("D.HTP", DX_HOLO_DATA, "");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK_INT(fake.launch_count, 1);
    CHECK_STR(fake.launch_file, "G.HTP");
    dx_voice_stop();
}

TEST(one_recording_plays_on_any_tab)
{
    dx_app_t app;

    boot(&app, MAP, DX_UI_SOUND_ON);
    audio_tape("VOICE.HTP", "Field recording");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK_INT(fake.launch_count, 0);
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    CHECK(before("deitrix: autorun audio VOICE.HTP\n",
                 "deitrix: item play VOICE.HTP rate=8000 at=0\n"));
    CHECK(footer("Playing Field recording"));
    CHECK_INT(app.tab, MAP);
    CHECK_INT(fake.save_writes, 0);
    dx_voice_stop();
}

TEST(a_long_title_is_cut)
{
    dx_app_t app;
    const char *n;

    boot(&app, MAP, DX_UI_SOUND_ON);
    audio_tape("VOICE.HTP", "A recording whose title runs on and on past what the footer hol");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    n = dx_tapes_notice();
    CHECK(n != NULL);
    CHECK_INT(strlen(n), 37);
    CHECK_INT(n[36], '~');
    CHECK(footer(n));
    dx_voice_stop();
}

TEST(a_recording_takes_the_voice)
{
    dx_app_t app;
    dx_holo_t boot_row;

    boot(&app, MAP, DX_UI_SOUND_ON);
    CHECK_INT(dx_radio_play(0, fake.ticks), 0);
    audio_tape("VOICE.HTP", "Field recording");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK_INT(dx_radio_current(), -1);
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    dx_voice_stop();
    /* An item of the boot card plays first: it pauses. */
    boot(&app, MAP, DX_UI_SOUND_ON);
    fake_add_item("BOOT.HTP", DX_HOLO_AUDIO, "Boot", 0, DX_RATE_LO, 0, 48000);
    memcpy(&boot_row, &fake.holos[0], sizeof(boot_row));
    CHECK_INT(dx_voice_play(&boot_row), 0);
    fake.log[0] = '\0';
    audio_tape("VOICE.HTP", "Field recording");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK(before("deitrix: item pause BOOT.HTP", "deitrix: item play VOICE.HTP"));
    CHECK(dx_str_eq(dx_voice_file(), "VOICE.HTP"));
    dx_voice_stop();
}

TEST(several_items_show_the_list)
{
    dx_app_t app;

    boot(&app, MAP, DX_UI_SOUND_ON);
    audio_tape("A.HTP", "A");
    audio_tape("B.HTP", "B");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    CHECK_INT(fake.launch_count, 0);
    CHECK(logged("deitrix: autorun none\n"));
    CHECK(footer("Tape loaded. 2 items."));
    dx_voice_stop();
}

TEST(the_label_names_the_start_item)
{
    dx_app_t app;

    boot(&app, DATA, DX_UI_SOUND_ON);
    to_tapes(&app);
    fake_add_label("Mixed", LABEL_B);
    audio_tape("A.HTP", "A");
    audio_tape("B.HTP", "B");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK(logged("deitrix: autorun audio B.HTP\n"));
    CHECK(dx_str_eq(dx_voice_file(), "B.HTP"));
    redraw(&app);
    CHECK(tapes_line() != NULL && strncmp(tapes_line(), "deitrix: data tapes sel=1 ", 26) == 0);
    CHECK(fake_find_text("SLOT PLAYING") != NULL);
    dx_voice_stop();
}

TEST(a_start_that_names_nothing_shows_the_list)
{
    dx_app_t app;

    boot(&app, DATA, DX_UI_SOUND_ON);
    to_tapes(&app);
    fake_add_label("Mixed", LABEL_NOPE);
    audio_tape("A.HTP", "A");
    audio_tape("B.HTP", "B");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    redraw(&app);
    CHECK(tapes_line() != NULL && strncmp(tapes_line(), "deitrix: data tapes sel=0 ", 26) == 0);
    dx_voice_stop();
}

TEST(an_unknown_kind_does_not_start)
{
    dx_app_t app;

    boot(&app, MAP, DX_UI_SOUND_ON);
    fake_add_slot_holo("ODD.HTP", 9, "Odd");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK(logged("deitrix: autorun none\n"));
    CHECK(footer("Tape loaded. 1 item."));
    CHECK_INT(fake.launch_count, 0);
    dx_voice_stop();
}

TEST(a_text_item_says_it_needs_a_newer_system)
{
    dx_app_t app;

    boot(&app, DATA, DX_UI_SOUND_ON);
    fake_add_holo("BEACON.HTP", DX_HOLO_GAME, "Beacon", NULL);
    to_tapes(&app);
    fake_add_item("NOTE.HTP", DX_HOLO_TEXT, "A note", 1, 0, 0, 100);
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    CHECK_INT(fake.launch_count, 0);
    CHECK(logged("deitrix: autorun text NOTE.HTP\n"));
    CHECK(footer(DX_TAPES_NEWER));
    redraw(&app);
    /* The fake lists in the order of its rows: the text item is row 1. */
    CHECK(logged("deitrix: tapes list n=2 BEACON.HTP NOTE.HTP*\n"));
    CHECK(tapes_line() != NULL && strncmp(tapes_line(), "deitrix: data tapes sel=1 ", 26) == 0);
    dx_voice_stop();
}

TEST(a_recording_that_cannot_play_says_so)
{
    dx_app_t app;
    uint8_t *item;

    boot(&app, MAP, DX_UI_SOUND_ON);
    item = fake_add_item("VOICE.HTP", DX_HOLO_AUDIO, "V", 1, 44100, 0, 48000);
    fake_item_seal(item);
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK(footer(DX_TAPES_UNREAD));
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    boot(&app, MAP, DX_UI_SOUND_ON);
    item = fake_add_item("VOICE.HTP", DX_HOLO_AUDIO, "V", 1, DX_RATE_LO, 0, 48000);
    item[0x128] = 1;
    fake_item_seal(item);
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK(footer(DX_TAPES_NEWER));
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    dx_voice_stop();
}

TEST(nothing_starts_at_power_on)
{
    dx_app_t app;

    boot(&app, STAT, DX_UI_SOUND_ON);
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    tape_in(&app, DX_HOLO_EV_INSERTED | DX_HOLO_EV_AT_BOOT);
    CHECK_INT(fake.launch_count, 0);
    CHECK(logged("deitrix: tape slot bits=9\n"));
    CHECK(logged("deitrix: autorun boot S.HTP\n"));
    CHECK(footer("Tape loaded. 1 item."));
    tape_in(&app, DX_HOLO_EV_REMOVED);
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK_INT(fake.launch_count, 1);
    dx_voice_stop();
}

TEST(nothing_starts_in_standby_or_at_the_wake)
{
    dx_app_t app;
    int calls, i;

    boot(&app, STAT, DX_UI_SOUND_ON);
    fake_power();
    dx_app_step(&app);
    CHECK_INT(app.asleep, 1);
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    fake.holo_events = DX_HOLO_EV_INSERTED;
    fake_push(DX_EV_TAPE, 0, 0);
    calls = fake.holo_event_calls;
    steps(&app, 10);
    CHECK_INT(fake.holo_event_calls, calls);
    fake.log[0] = '\0';
    fake.audio_count = 0;
    fake_power();
    steps(&app, 3);
    CHECK_INT(app.asleep, 0);
    CHECK_INT(fake.launch_count, 0);
    for (i = 0; i < fake.audio_count; i++) {
        CHECK(fake.audio[i].op != FAKE_AU_SAMPLE);
    }
    CHECK(before("deitrix: power on\n", "deitrix: autorun wake S.HTP\n"));
    CHECK(dx_str_eq(dx_tapes_notice(), "Tape loaded. 1 item."));
    tape_in(&app, DX_HOLO_EV_REMOVED);
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK_INT(fake.launch_count, 1);
    dx_voice_stop();
}

TEST(the_wake_with_no_change_keeps_the_next_tape_live)
{
    dx_app_t app;

    boot(&app, STAT, DX_UI_SOUND_ON);
    fake_power();
    dx_app_step(&app);
    fake_power();
    steps(&app, 3);
    CHECK_INT(app.asleep, 0);
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK_INT(fake.launch_count, 1);
    dx_voice_stop();
}

TEST(off_starts_nothing)
{
    dx_app_t app;
    const dx_ui_event_t down = { DX_UI_DOWN, 0, 0 };

    boot(&app, DATA, DX_UI_SOUND_ON);
    dx_content_settings()->tape_autorun = 0;
    fake_add_holo("A.HTP", DX_HOLO_GAME, "A", NULL);
    fake_add_holo("B.HTP", DX_HOLO_GAME, "B", NULL);
    to_tapes(&app);
    dx_app_route(&app, &down);
    dx_app_step(&app);
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK_INT(fake.launch_count, 0);
    CHECK(logged("deitrix: autorun off S.HTP\n"));
    CHECK(footer("Tape loaded. 1 item."));
    redraw(&app);
    CHECK(tapes_line() != NULL && strncmp(tapes_line(), "deitrix: data tapes sel=0 ", 26) == 0);
    dx_content_settings()->tape_autorun = 1;
    steps(&app, 10);
    CHECK_INT(fake.launch_count, 0);
    dx_voice_stop();
}

TEST(a_program_waits_for_the_screen)
{
    dx_app_t app;

    boot(&app, STAT, DX_UI_SOUND_ON);
    fake_light();
    dx_app_step(&app);
    CHECK_INT(app.light, 1);
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    steps(&app, 10);
    CHECK_INT(fake.launch_count, 0);
    CHECK_INT(count_in_log("deitrix: autorun waits S.HTP\n"), 1);
    fake_light();
    steps(&app, 2);
    CHECK_INT(app.light, 0);
    CHECK_INT(fake.launch_count, 1);
    dx_voice_stop();
}

TEST(a_recording_starts_in_the_light)
{
    dx_app_t app;

    boot(&app, STAT, DX_UI_SOUND_ON);
    fake_light();
    dx_app_step(&app);
    audio_tape("VOICE.HTP", "Field recording");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    dx_voice_stop();
}

TEST(the_waiting_start_goes_with_the_tape)
{
    dx_app_t app;

    boot(&app, STAT, DX_UI_SOUND_ON);
    fake_light();
    dx_app_step(&app);
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    fake.holo_count = 0;
    tape_in(&app, DX_HOLO_EV_REMOVED);
    fake_light();
    steps(&app, 3);
    CHECK_INT(fake.launch_count, 0);
    CHECK(logged("deitrix: autorun dropped S.HTP\n"));
    dx_voice_stop();
}

TEST(the_waiting_start_goes_at_standby)
{
    dx_app_t app;

    boot(&app, STAT, DX_UI_SOUND_ON);
    fake_light();
    dx_app_step(&app);
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    fake_power();
    dx_app_step(&app);
    CHECK_INT(app.asleep, 1);
    CHECK(before("deitrix: autorun dropped S.HTP\n", "deitrix: power off\n"));
    fake_power();
    steps(&app, 3);
    CHECK_INT(app.asleep, 0);
    CHECK_INT(fake.launch_count, 0);
    dx_voice_stop();
}

TEST(a_failed_save_holds_the_program)
{
    dx_app_t app;
    const dx_ui_event_t select = { DX_UI_SELECT, 0, 0 };

    boot(&app, DATA, DX_UI_SOUND_ON);
    to_tapes(&app);
    CHECK_INT(dx_radio_play(0, fake.ticks), 0);
    dx_settings_set_tab(dx_content_settings(), INV);
    fake.save_fail = 1000;
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK_INT(fake.launch_count, 0);
    CHECK(logged("deitrix: autorun unsaved S.HTP\n"));
    CHECK(footer("Tape loaded. 1 item."));
    CHECK(dx_radio_state() != DX_RADIO_OFF);
    dx_app_route(&app, &select);
    CHECK_INT(fake.launch_count, 0);
    redraw(&app);
    CHECK(fake_find_text("Save failed. Push again runs it.") != NULL);
    dx_app_route(&app, &select);
    CHECK_INT(fake.launch_count, 1);
    dx_voice_stop();
}

/* The length of each sample play, in order, up to `max`. */
static int samples(int to, uint32_t *len, int max)
{
    int i, n = 0;

    for (i = 0; i < to && n < max; i++) {
        if (fake.audio[i].op == FAKE_AU_SAMPLE) {
            len[n++] = fake.audio[i].n;
        }
    }
    return n;
}

TEST(the_start_sound_plays_out_first)
{
    dx_app_t app;
    uint32_t len[4];

    boot(&app, STAT, DX_UI_SOUND_FULL);
    fake.tick_step = 10;
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK_INT(fake.launch_count, 1);
    CHECK(samples(fake.launch_audio_at, len, 4) >= 1);
    CHECK_INT(len[0], DX_SFX_TAPE_START_LEN);
    dx_voice_stop();
}

TEST(power_off_in_the_start_sound_starts_nothing)
{
    dx_app_t app;

    boot(&app, STAT, DX_UI_SOUND_FULL);
    fake.tick_step = 10;
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    fake.holo_events = DX_HOLO_EV_INSERTED;
    fake_push(DX_EV_TAPE, 0, 0);
    fake_power();
    steps(&app, 2);
    CHECK_INT(fake.launch_count, 0);
    CHECK(logged("deitrix: tape held for power off\n"));
    CHECK_INT(app.asleep, 1);
    fake_power();
    steps(&app, 3);
    CHECK_INT(app.asleep, 0);
    CHECK_INT(fake.launch_count, 0);
    dx_voice_stop();
}

TEST(the_selector_moved_while_the_program_ran)
{
    dx_app_t app;

    boot(&app, STAT, DX_UI_SOUND_ON);
    fake.mode = STAT;
    fake.launch_mode_on = 1;
    fake.launch_mode = MAP;
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK_INT(fake.launch_count, 1);
    CHECK_INT(app.tab, MAP);
    dx_voice_stop();
}

TEST(the_page_ticks_after_a_start)
{
    dx_app_t app;
    int i;

    boot(&app, DATA, DX_UI_SOUND_ON);
    to_tapes(&app);
    audio_tape("VOICE.HTP", "Field recording");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    for (i = 0; i < 12; i++) {
        fake.ticks += 250;
        dx_app_step(&app);
    }
    CHECK(logged("| Playing 00:02 of 00:06\n"));
    dx_voice_stop();
}

TEST(a_tape_that_went_in_while_a_program_ran_starts_after_it)
{
    dx_app_t app;
    const dx_ui_event_t select = { DX_UI_SELECT, 0, 0 };

    boot(&app, DATA, DX_UI_SOUND_ON);
    fake_add_holo("BEACON.HTP", DX_HOLO_GAME, "Beacon", NULL);
    to_tapes(&app);
    /* The tape goes in while BEACON runs: the listing then holds it. */
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    {
        const dx_ui_event_t down = { DX_UI_DOWN, 0, 0 };

        dx_app_step(&app);
        dx_app_route(&app, &down);
    }
    fake.launch_events = DX_HOLO_EV_INSERTED;
    dx_app_route(&app, &select);
    CHECK_INT(fake.launch_count, 1);
    CHECK_STR(fake.launch_file, "BEACON.HTP");
    fake.launch_events = 0;
    steps(&app, 2);
    CHECK_INT(fake.launch_count, 2);
    CHECK_STR(fake.launch_file, "S.HTP");
    dx_voice_stop();
}

/* A tape goes in while a program launched by hand runs: the result of
 * that program stays off the new tape's row and off its own row. */
TEST(a_result_stays_with_its_program)
{
    dx_app_t app;
    const dx_ui_event_t select = { DX_UI_SELECT, 0, 0 };
    const dx_ui_event_t up = { DX_UI_UP, 0, 0 };

    boot(&app, DATA, DX_UI_SOUND_ON);
    fake_add_holo("BEACON.HTP", DX_HOLO_GAME, "Beacon", NULL);
    to_tapes(&app);
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    fake.launch_rc = 7;
    fake.launch_events = DX_HOLO_EV_INSERTED;
    dx_app_route(&app, &select);
    CHECK_STR(fake.launch_file, "BEACON.HTP");
    fake.launch_rc = 0;
    fake.launch_events = 0;
    steps(&app, 2);
    CHECK_STR(fake.launch_file, "S.HTP");
    /* The new tape's row is selected and shows no status of BEACON. */
    fake.log[0] = '\0';
    dx_data_log_reset();
    redraw(&app);
    CHECK(tapes_line() != NULL && strstr(tapes_line(), "sel=1 ") != NULL);
    CHECK(tapes_line() != NULL && strstr(tapes_line(), "status 7") == NULL);
    /* BEACON's row is still listed and shows no stale line either. */
    dx_app_route(&app, &up);
    fake.log[0] = '\0';
    dx_data_log_reset();
    redraw(&app);
    CHECK(tapes_line() != NULL && strstr(tapes_line(), "sel=0 ") != NULL);
    CHECK(tapes_line() != NULL && strstr(tapes_line(), "| \n") != NULL);
    dx_voice_stop();
}

TEST(the_same_tape_starts_again)
{
    dx_app_t app;
    uint8_t *item;
    int i;

    boot(&app, STAT, DX_UI_SOUND_ON);
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    tape_in(&app, DX_HOLO_EV_REMOVED);
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK_INT(fake.launch_count, 2);
    /* A recording goes on at its kept place. */
    boot(&app, STAT, DX_UI_SOUND_ON);
    item = fake_add_item("VOICE.HTP", DX_HOLO_AUDIO, "V", 1, DX_RATE_LO, 0, 48000);
    (void)item;
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    for (i = 0; i < 10; i++) {
        fake.ticks += 250;
        dx_app_step(&app);
    }
    fake_tape_pull();
    fake_push(DX_EV_TAPE, 0, 0);
    steps(&app, 2);
    fake.log[0] = '\0';
    fake_add_item("VOICE.HTP", DX_HOLO_AUDIO, "V", 1, DX_RATE_LO, 0, 48000);
    fake_tape_insert();
    fake_push(DX_EV_TAPE, 0, 0);
    steps(&app, 2);
    CHECK(logged("deitrix: item play VOICE.HTP rate=8000 at=20000\n"));
    dx_voice_stop();
}

/* Two recordings start inside the time of one notice: the first notice
 * keeps its own title while it shows. */
TEST(each_playing_notice_keeps_its_title)
{
    dx_app_t app;

    boot(&app, MAP, DX_UI_SOUND_ON);
    audio_tape("ONE.HTP", "First song");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK_STR(dx_tapes_notice(), "Playing First song");
    fake_tape_pull();
    audio_tape("TWO.HTP", "Second song");
    fake_tape_insert();
    fake_push(DX_EV_TAPE, 0, 0);
    steps(&app, 2);
    CHECK(logged("deitrix: item play TWO.HTP"));
    CHECK_STR(dx_tapes_notice(), "Playing First song");
    redraw(&app);
    CHECK(footer("Playing First song"));
    /* The removal shows in between. */
    fake.ticks += DX_NOTICE_MS;
    steps(&app, 2);
    CHECK_STR(dx_tapes_notice(), DX_TAPES_OUT);
    fake.ticks += DX_NOTICE_MS;
    steps(&app, 2);
    CHECK_STR(dx_tapes_notice(), "Playing Second song");
    dx_voice_stop();
}

/* Two programs end inside the time of one notice: the first result
 * stays as it was while it shows. */
TEST(each_result_notice_keeps_its_status)
{
    dx_app_t app;

    boot(&app, STAT, DX_UI_SOUND_ON);
    fake.launch_rc = 1;
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    tape_in(&app, DX_HOLO_EV_INSERTED);
    CHECK_STR(dx_tapes_notice(), "Tape ended, status 1.");
    fake_tape_pull();
    fake.launch_rc = 2;
    fake_add_slot_holo("T.HTP", DX_HOLO_GAME, "T");
    fake_tape_insert();
    fake_push(DX_EV_TAPE, 0, 0);
    steps(&app, 2);
    CHECK_INT(fake.launch_count, 2);
    CHECK_STR(dx_tapes_notice(), "Tape ended, status 1.");
    /* The removal shows in between. */
    fake.ticks += DX_NOTICE_MS;
    steps(&app, 2);
    CHECK_STR(dx_tapes_notice(), DX_TAPES_OUT);
    fake.ticks += DX_NOTICE_MS;
    steps(&app, 2);
    CHECK_STR(dx_tapes_notice(), "Tape ended, status 2.");
    dx_voice_stop();
}

TEST(zz_no_leaks)
{
    fake_reset();
    CHECK_INT(fake_live_blocks(), 0);
}
