/* The fake platform's input verbs, read back as the shell reads them. */
#include "rc_test.h"

#include <string.h>

#include "app.h"
#include "fake_platform.h"
#include "model/tape.h"
#include "screens/screens.h"

#define CHECK_INT(a, b) CHECK_EQ((int64_t)(a), (int64_t)(b))

static void start(dx_app_t *app)
{
    fake_reset();
    dx_app_init(app, dx_rom_screens, dx_rom_screen_count);
}

TEST(tap_gives_one_ui_event_per_control)
{
    static const int want[FAKE_CONTROLS] = {
        DX_UI_UP, DX_UI_DOWN, DX_UI_PAGE_PREV, DX_UI_PAGE_NEXT, DX_UI_SELECT, DX_UI_BACK,
    };
    int c;

    for (c = 0; c < FAKE_CONTROLS; c++) {
        dx_event_t ev;
        dx_ui_event_t ui;
        int n, i, handed = 0, translated = 0;

        fake_reset();
        n = fake_tap(c);
        for (i = 0; i < n + 1; i++) {
            if (!dx_plat_wait(&ev, 0)) {
                break;
            }
            handed++;
            if (dx_ui_translate(&ev, &ui)) {
                translated++;
                CHECK_INT(ui.type, want[c]);
                CHECK_INT(ui.repeat, 0);
            }
        }
        CHECK_INT(handed, n);
        CHECK_INT(translated, 1);
    }
}

TEST(tab_reaches_every_tab_from_every_tab)
{
    dx_app_t app;
    int from, to, n, i;

    for (from = 0; from < dx_rom_screen_count; from++) {
        for (to = 0; to < dx_rom_screen_count; to++) {
            if (to == from) {
                continue;
            }
            start(&app);
            dx_app_set_tab(&app, from);
            dx_app_step(&app);
            CHECK_INT(app.tab, from);
            n = fake_tab(&app, to);
            for (i = 0; i < n; i++) {
                dx_app_step(&app);
            }
            CHECK_INT(app.tab, to);
            dx_app_stop_services(&app);
        }
    }
}

TEST(two_tab_moves_queued_land_once)
{
    dx_app_t app;
    int n;

    start(&app);
    dx_app_step(&app);
    CHECK_INT(app.tab, 0);
    n = fake_tab(&app, 2);
    n += fake_tab(&app, 1);
    CHECK_INT(n, 2);
    dx_app_step(&app);
    CHECK_INT(app.tab, 1);
    dx_app_step(&app);
    CHECK_INT(app.tab, 1);
    CHECK_INT(fake.mode, 1);
    dx_app_stop_services(&app);
}

static int tab_calls;

static void count_tab(int tab)
{
    (void)tab;
    tab_calls++;
}

TEST(tab_to_the_tab_shown_changes_nothing)
{
    dx_app_t app;
    int n, i;

    start(&app);
    dx_app_step(&app);
    app.tab_changed = count_tab;
    tab_calls = 0;
    fake.log[0] = '\0';
    n = fake_tab(&app, 0);
    for (i = 0; i < n; i++) {
        dx_app_step(&app);
    }
    CHECK_INT(app.tab, 0);
    CHECK(strstr(fake.log, "deitrix: tab=") == NULL);
    CHECK_INT(tab_calls, 0);
    CHECK_INT(fake.event_next, fake.event_count);
    dx_app_stop_services(&app);
}

TEST(turn_keeps_its_dial_and_detents)
{
    dx_event_t ev;
    dx_ui_event_t ui;

    fake_reset();
    CHECK_INT(fake_turn(DX_DIAL_SUB, -7), 1);
    CHECK(dx_plat_wait(&ev, 0));
    CHECK_INT(ev.type, DX_EV_DIAL);
    CHECK_INT(ev.code, DX_DIAL_SUB);
    CHECK_INT(ev.value, -7);
    CHECK_INT(dx_ui_translate(&ev, &ui), 7);
    CHECK_INT(ui.type, DX_UI_PAGE_PREV);
}

/* Every event of one tap, as the kernel sends that control. */
TEST(tap_queues_the_control_events)
{
    static const struct {
        int n;
        dx_event_t ev[3];
    } want[FAKE_CONTROLS] = {
        [FAKE_UP] = { 1, { { DX_EV_DIAL, DX_DIAL_LIST, -1 } } },
        [FAKE_DOWN] = { 1, { { DX_EV_DIAL, DX_DIAL_LIST, 1 } } },
        [FAKE_PAGE_PREV] = { 1, { { DX_EV_DIAL, DX_DIAL_SUB, -1 } } },
        [FAKE_PAGE_NEXT] = { 1, { { DX_EV_DIAL, DX_DIAL_SUB, 1 } } },
        [FAKE_SELECT] = { 3,
                          { { DX_EV_BUTTON, DX_BTN_PUSH, DX_PRESS_DOWN },
                            { DX_EV_BUTTON, DX_BTN_PUSH, DX_PRESS_RELEASE },
                            { DX_EV_BUTTON, DX_BTN_PUSH, DX_PRESS_CLICK } } },
        [FAKE_BACK] = { 3,
                        { { DX_EV_BUTTON, DX_BTN_PUSH, DX_PRESS_DOWN },
                          { DX_EV_BUTTON, DX_BTN_PUSH, DX_PRESS_LONG },
                          { DX_EV_BUTTON, DX_BTN_PUSH, DX_PRESS_RELEASE } } },
    };
    int c, i;

    for (c = 0; c < FAKE_CONTROLS; c++) {
        fake_reset();
        CHECK_INT(fake_tap(c), want[c].n);
        CHECK_INT(fake.event_count, want[c].n);
        for (i = 0; i < want[c].n; i++) {
            CHECK_INT(fake.events[i].type, want[c].ev[i].type);
            CHECK_INT(fake.events[i].code, want[c].ev[i].code);
            CHECK_INT(fake.events[i].value, want[c].ev[i].value);
        }
    }
    /* A burst fills the queue with list knob turns. */
    fake_reset();
    CHECK_INT(fake_burst(), FAKE_MAX_EVENTS);
    CHECK_INT(fake.event_count, FAKE_MAX_EVENTS);
    CHECK_INT(fake.events[FAKE_MAX_EVENTS - 1].type, DX_EV_DIAL);
    CHECK_INT(fake.events[FAKE_MAX_EVENTS - 1].value, -1);
}

TEST(mode_is_absent_after_reset)
{
    fake_reset();
    CHECK_INT(fake.mode_reads, 0);
    CHECK_INT(dx_plat_mode(), DX_MODE_ABSENT);
    CHECK_INT(fake.mode_reads, 1);
}

TEST(fake_mode_queues_one_event)
{
    dx_event_t ev;
    dx_ui_event_t ui;

    fake_reset();
    CHECK_INT(fake_mode(3), 1);
    CHECK_INT(dx_plat_mode(), 3);
    CHECK_INT(fake.event_count, 1);
    CHECK(dx_plat_wait(&ev, 0));
    CHECK(dx_ui_translate(&ev, &ui));
    CHECK_INT(ui.type, DX_UI_MODE);
    CHECK_INT(ui.value, 3);
}

TEST(burst_fills_the_queue)
{
    int n;

    fake_reset();
    n = fake_burst();
    CHECK(n > 0);
    CHECK_INT(fake.event_count, n);
    CHECK(fake.event_count <= FAKE_MAX_EVENTS);
    CHECK(FAKE_MAX_EVENTS - fake.event_count < 2);
}

TEST(wheel_moves_the_master_and_queues_one_event)
{
    dx_event_t ev;
    dx_ui_event_t ui;

    fake_reset();
    fake.volume = 80;
    CHECK_INT(fake_wheel(-2), 1);
    CHECK_INT(fake.volume, 70);
    CHECK_INT(fake.event_count, 1);
    CHECK(dx_plat_wait(&ev, 0));
    CHECK_INT(ev.type, DX_EV_SYSTEM);
    CHECK_INT(ev.code, DX_SYSEV_MASTER);
    CHECK_INT(ev.value, 70);
    /* The UI translation drops it: the shell takes it first. */
    CHECK_INT(dx_ui_translate(&ev, &ui), 0);
    /* At a limit the level stays and the event still comes. */
    CHECK_INT(fake_wheel(7), 1);
    CHECK_INT(fake.volume, 100);
    CHECK_INT(fake_wheel(1), 1);
    CHECK_INT(fake.volume, 100);
    CHECK_INT(fake_wheel(-30), 1);
    CHECK_INT(fake.volume, 0);
    CHECK_INT(fake.event_count, 4);
    CHECK(dx_plat_wait(&ev, 0));
    CHECK_INT(ev.value, 100);
    CHECK(dx_plat_wait(&ev, 0));
    CHECK_INT(ev.value, 100);
    CHECK(dx_plat_wait(&ev, 0));
    CHECK_INT(ev.value, 0);
}

TEST(light_changes_the_screen_state_and_queues_one_event)
{
    dx_event_t ev;
    dx_ui_event_t ui;

    fake_reset();
    CHECK_INT(fake.screen, DX_SCREEN_ON);
    CHECK_INT(fake_light(), 1);
    CHECK_INT(fake.screen, DX_SCREEN_LIGHT);
    CHECK_INT(fake.event_count, 1);
    CHECK(dx_plat_wait(&ev, 0));
    CHECK_INT(ev.type, DX_EV_SYSTEM);
    CHECK_INT(ev.code, DX_SYSEV_SCREEN);
    CHECK_INT(ev.value, DX_SCREEN_LIGHT);
    CHECK_INT(dx_ui_translate(&ev, &ui), 0);
    /* From the light the press gives on, and from off the light. */
    CHECK_INT(fake_light(), 1);
    CHECK_INT(fake.screen, DX_SCREEN_ON);
    CHECK(dx_plat_wait(&ev, 0));
    CHECK_INT(ev.value, DX_SCREEN_ON);
    fake.screen = DX_SCREEN_OFF;
    CHECK_INT(fake_light(), 1);
    CHECK_INT(fake.screen, DX_SCREEN_LIGHT);
    CHECK(dx_plat_wait(&ev, 0));
    CHECK_INT(ev.value, DX_SCREEN_LIGHT);
    CHECK_INT(fake.event_count, 3);
    CHECK(!dx_plat_wait(&ev, 0));
}

TEST(power_changes_the_screen_state_and_queues_one_event)
{
    dx_event_t ev;

    fake_reset();
    CHECK_INT(fake_power(), 1);
    CHECK_INT(fake.screen, DX_SCREEN_OFF);
    CHECK(dx_plat_wait(&ev, 0));
    CHECK_INT(ev.type, DX_EV_SYSTEM);
    CHECK_INT(ev.code, DX_SYSEV_SCREEN);
    CHECK_INT(ev.value, DX_SCREEN_OFF);
    CHECK_INT(fake_power(), 1);
    CHECK_INT(fake.screen, DX_SCREEN_ON);
    CHECK(dx_plat_wait(&ev, 0));
    CHECK_INT(ev.value, DX_SCREEN_ON);
    /* From the light the click gives off. */
    fake.screen = DX_SCREEN_LIGHT;
    CHECK_INT(fake_power(), 1);
    CHECK_INT(fake.screen, DX_SCREEN_OFF);
    CHECK(dx_plat_wait(&ev, 0));
    CHECK_INT(ev.value, DX_SCREEN_OFF);
    CHECK_INT(fake.event_count, 3);
    CHECK(!dx_plat_wait(&ev, 0));
}

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* The word at `at` of the file behind handle h, read through it. */
static uint32_t word_at(int32_t h, uint32_t at)
{
    uint8_t b[4];

    CHECK_INT(dx_plat_file_seek(h, at), 0);
    CHECK_INT(dx_plat_file_read(h, b, 4), 4);
    return le32(b);
}

TEST(add_item_builds_a_data_item)
{
    uint8_t *b, *c;
    uint32_t crc;

    fake_reset();
    b = fake_add_item("VOICE.HTP", DX_HOLO_AUDIO, "Field recording", 1, DX_RATE_HI, 1, 24000);
    CHECK_INT(le32(b), 0xEAFFFFFEu);
    CHECK(memcmp(b + 0x20, "ROBCO78", 8) == 0);
    CHECK_INT(b[0x28], 1);
    CHECK_INT(b[0x2A], 64);
    CHECK_INT(b[0x2C], 1);
    CHECK_INT(le32(b + 0x34), 0x140 + 24000);
    CHECK_INT(le32(b + 0x38), 0x140 + 24000);
    CHECK_INT(le32(b + 0x40), 0x00020000u);
    CHECK_INT(le32(b + 0x48), DX_HOLO_AUDIO);
    CHECK_INT(le32(b + 0x120), 0x140);
    CHECK_INT(le32(b + 0x124), 24000);
    CHECK_INT(b[0x128] | b[0x129] << 8, 0);
    CHECK_INT(b[0x12A] | b[0x12B] << 8, 1);
    CHECK_INT(le32(b + 0x12C), DX_RATE_HI);
    CHECK_INT(b[0x140 + 301], (uint8_t)(301 * 7 + 1));
    CHECK_INT(fake.holo_count, 1);
    CHECK_STR(fake.holos[0].file, "VOICE.HTP");
    CHECK_STR(fake.holos[0].title, "Field recording");
    CHECK_INT(fake.holos[0].kind, DX_HOLO_AUDIO);
    CHECK_INT(fake.holos[0].slot, 1);
    crc = le32(b + 0x3C);
    c = fake_add_item("OTHER.HTP", DX_HOLO_AUDIO, "", 0, DX_RATE_HI, 1, 24001);
    CHECK(le32(c + 0x3C) != crc);
    CHECK_INT(fake.holos[1].slot, 0);
    c = fake_add_item("VOICE.HTP", DX_HOLO_AUDIO, "Field recording", 1, DX_RATE_HI, 1, 24000);
    CHECK_INT(le32(c + 0x3C), crc);
}

TEST(add_label_builds_a_label)
{
    static const char ini[] = "version = 1\n[tape]\nstart = A.HTP\n";
    uint8_t *b;

    fake_reset();
    b = fake_add_label("Field journal", ini);
    CHECK_INT(le32(b + 0x48), DX_HOLO_LABEL);
    CHECK_INT(le32(b + 0x124), sizeof(ini) - 1);
    CHECK(memcmp(b + 0x140, ini, sizeof(ini) - 1) == 0);
    CHECK_INT(fake.holo_count, 1);
    CHECK_STR(fake.holos[0].file, "TAPE.HTP");
    CHECK_STR(fake.holos[0].title, "Field journal");
    CHECK_INT(fake.holos[0].slot, 1);
    CHECK_INT(dx_tape_crc_ok(b, le32(b + 0x34)), 1);
    b[0x140] ^= 1;
    CHECK_INT(dx_tape_crc_ok(b, le32(b + 0x34)), 0);
    fake_item_seal(b);
    CHECK_INT(dx_tape_crc_ok(b, le32(b + 0x34)), 1);
}

TEST(holo_open_looks_on_the_tape_first)
{
    int32_t h;

    fake_reset();
    fake_add_item("SAME.HTP", DX_HOLO_AUDIO, "", 1, DX_RATE_LO, 0, 8000);
    fake_add_item("SAME.HTP", DX_HOLO_AUDIO, "", 0, DX_RATE_LO, 0, 16000);
    h = dx_plat_holo_open("SAME.HTP");
    CHECK(h >= 0 && h < FAKE_HANDLES);
    CHECK_INT(word_at(h, 0x124), 8000);
    dx_plat_file_close(h);
    fake_tape_pull();
    h = dx_plat_holo_open("SAME.HTP");
    CHECK(h >= 0);
    CHECK_INT(word_at(h, 0x124), 16000);
    dx_plat_file_close(h);
    CHECK_INT(dx_plat_holo_open("NONE.HTP"), DX_ENOENT);
    fake.holo_open_rc = DX_EIO;
    CHECK_INT(dx_plat_holo_open("SAME.HTP"), DX_EIO);
    CHECK_INT(fake.holo_open_count, 4);
    CHECK_INT(fake.handles_open, 0);
}

TEST(seek_sets_the_next_read)
{
    uint8_t b[1];
    int32_t h;

    fake_reset();
    fake_add_item("VOICE.HTP", DX_HOLO_AUDIO, "", 0, DX_RATE_LO, 0, 8000);
    h = dx_plat_holo_open("VOICE.HTP");
    CHECK_INT(dx_plat_file_seek(h, 0x140 + 100), 0);
    CHECK_INT(dx_plat_file_read(h, b, 1), 1);
    CHECK_INT(b[0], (uint8_t)(100 * 7));
    CHECK_INT(dx_plat_file_seek(h, 0x140 + 8000), 0);
    CHECK_INT(dx_plat_file_read(h, b, 1), 0);
    CHECK_INT(dx_plat_file_seek(h, 0x140 + 50), 0);
    CHECK_INT(fake.seek_count, 3);
    CHECK_INT(dx_plat_file_seek(h, 0x140 + 8001), DX_FILE_ERROR);
    CHECK_INT(fake.seek_count, 3);
    CHECK_INT(dx_plat_file_read(h, b, 1), 1);
    CHECK_INT(b[0], (uint8_t)(50 * 7));
    dx_plat_file_close(h);
    CHECK_INT(dx_plat_file_seek(h, 0), DX_FILE_ERROR);
}

TEST(a_pull_kills_the_tape_handles_alone)
{
    uint8_t b[1];
    int32_t t, c;

    fake_reset();
    fake_add_item("TAPE.HTP", DX_HOLO_AUDIO, "", 1, DX_RATE_LO, 0, 8000);
    fake_add_item("CARD.HTP", DX_HOLO_AUDIO, "", 0, DX_RATE_LO, 0, 8000);
    t = dx_plat_holo_open("TAPE.HTP");
    c = dx_plat_holo_open("CARD.HTP");
    CHECK(t >= 0 && c >= 0);
    fake_tape_pull();
    CHECK_INT(dx_plat_file_read(t, b, 1), DX_ENODEV);
    CHECK_INT(dx_plat_file_read(t, b, 0), DX_ENODEV);
    CHECK_INT(dx_plat_file_seek(t, 0), DX_ENODEV);
    CHECK_INT(dx_plat_file_read(c, b, 0), 0);
    CHECK_INT(dx_plat_file_read(c, b, 1), 1);
    CHECK_INT(fake.holo_events, DX_HOLO_EV_REMOVED);
    CHECK_INT(fake.holo_count, 1);
    CHECK_STR(fake.holos[0].file, "CARD.HTP");
    CHECK_INT(fake.event_count, 0);
    dx_plat_file_close(t);
    CHECK_INT(fake.handles_open, 1);
    CHECK_INT(fake.handle_dead[t], 0);
    fake_tape_insert();
    CHECK(fake.holo_events & DX_HOLO_EV_INSERTED);
    t = dx_plat_holo_open("TAPE.HTP");
    CHECK(t >= 0);
    CHECK_INT(dx_plat_file_read(t, b, 1), 1);
    dx_plat_file_close(t);
    dx_plat_file_close(c);
}
