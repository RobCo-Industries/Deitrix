/* The fake platform's input verbs, read back as the shell reads them. */
#include "rc_test.h"

#include <string.h>

#include "app.h"
#include "fake_platform.h"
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

TEST(raw_dial_keeps_its_signed_detents)
{
    dx_event_t ev;
    dx_ui_event_t ui;

    fake_reset();
    CHECK_INT(fake_raw_dial(-7), 1);
    CHECK(dx_plat_wait(&ev, 0));
    CHECK(dx_ui_translate(&ev, &ui));
    CHECK_INT(ui.type, DX_UI_DIAL);
    CHECK_INT(ui.value, -7);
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
