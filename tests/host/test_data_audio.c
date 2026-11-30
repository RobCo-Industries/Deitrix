/* The audio page of DATA's SETTINGS against the fake platform. */
#include "rc_test.h"
#include "tfmt.h"

#include <string.h>

#include "app.h"
#include "content.h"
#include "fake_platform.h"
#include "screens/data_view.h"
#include "screens/radio_screen.h"
#include "screens/screens.h"
#include "services/services.h"
#include "ui/frame.h"

#define CHECK_INT(a, b) CHECK_EQ((int64_t)(a), (int64_t)(b))

#define INI_PATH  "/PIPBOY/DATA/RADIO.INI"
#define TAB_DATA  2
#define TAB_RADIO 4
#define DENY_HZ   180
#define MOVE_HZ   1400

#define HINT_SETTINGS "PUSH: open"
#define HINT_ROW      "TURN: move  PUSH: adjust  HOLD: back"
#define HINT_ADJUST   "TURN: level  PUSH: done"
#define HINT_VOLUME   "TURN: move  WHEEL: volume"
#define HINT_SOUND    "TURN: move  PUSH: change  HOLD: back"
#define NOTE_ADJUST   "Turn to set the level. Push when done."

static const dx_screen_t *const data = &dx_screen_data;
static const dx_screen_t *const radio = &dx_screen_radio;

/* 1 a tune, 2 a looping track. */
static const char SMALL[] =
    "version = 1\n"
    "[station.1]\nname = Morning\nkind = tune\nfile = MORN.TUN\n"
    "[station.2]\nname = Hearth\nkind = pcm\nfile = HEARTH.PCM\n";

static unsigned send(int type, int repeat)
{
    dx_ui_event_t ev = { type, repeat, 0 };

    return data->event(data->st, &ev);
}

static unsigned key(int type)
{
    return send(type, 0);
}

/* Loads `ini` (NULL: no file) as the card's RADIO.INI and starts the
 * radio as dx_main does, on a fake kernel of ABI `abi`, then shows
 * DATA's SETTINGS: one wheel detent back from NOTES. */
static void load_at(const char *ini, uint32_t abi)
{
    fake_reset();
    fake.sysinfo.abi_version = abi;
    if (ini != NULL) {
        fake_add_text(INI_PATH, ini);
    }
    fake_add_text("/PIPBOY/DATA/RADIO/MORN.TUN", "version 1\nC4 D4 R/8\n");
    fake_add_fill("/PIPBOY/DATA/RADIO/HEARTH.PCM", 2 * DX_RADIO_CHUNK, 128);
    dx_ui_sound_block(0);
    dx_ui_sound_enable(DX_UI_SOUND_ON);
    dx_content_load();
    dx_content_load_saves(80);
    dx_radio_attach(dx_content_radio());
    dx_service_radio.init(fake.ticks);
    dx_radio_screen_reset();
    dx_data_reset();
    dx_autosave_attach(dx_content_settings(), dx_content_items());
    dx_service_autosave.init(fake.ticks);
    key(DX_UI_PAGE_PREV);
    fake.log[0] = '\0';
}

static void draw(void)
{
    dx_ctx_t c = fake_ctx();

    fake_clear_draws();
    data->draw(data->st, &c, dx_frame_body());
}

/* The last log line, without its line end. */
static const char *last_log(void)
{
    static char line[128];
    size_t n = strlen(fake.log);
    size_t start;

    if (n == 0) {
        return "";
    }
    start = n - 1;
    while (start > 0 && fake.log[start - 1] != '\n') {
        start--;
    }
    tfmt(line, sizeof(line), "%.*s", (int)(n - 1 - start), fake.log + start);
    return line;
}

static int inside_body(void)
{
    dx_rect_t b = dx_frame_body();
    int i;

    for (i = 0; i < fake.text_count; i++) {
        const fake_text_t *t = &fake.texts[i];

        if (t->x < b.x || t->x + (int32_t)strlen(t->text) * DX_FONT_W > b.x + b.w ||
            t->y < b.y || t->y + DX_FONT_H > b.y + b.h) {
            return 0;
        }
    }
    return fake_all_points_inside(b);
}

static int tones_of(uint32_t hz)
{
    int n = 0;
    int i;

    for (i = 0; i < fake.tone_count; i++) {
        n += fake.tones[i][0] == hz;
    }
    return n;
}

static void check_hint(const char *want)
{
    const char *h = data->hint(data->st);

    CHECK_STR(h, want);
    CHECK(strlen(h) <= DX_HINT_MAX);
}

/* The page open on its first row, on an empty card of ABI 1.6. */
static void open_page(void)
{
    load_at(NULL, DX_ABI_1_6);
    CHECK_INT(key(DX_UI_SELECT), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_LEVEL);
    CHECK(dx_data_audio_is_open());
}

/* The page open and adjusting its Radio tunes row, under Volume. */
static void adjust_page(void)
{
    open_page();
    key(DX_UI_DOWN);
    CHECK_INT(key(DX_UI_SELECT), DX_UI_HANDLED | DX_UI_DIRTY);
    CHECK(dx_data_audio_adjusting());
}

/* Through the app shell with the radio service, on SETTINGS. */
static const dx_service_t *const radio_only[] = { &dx_service_radio };

static void step(dx_app_t *app)
{
    fake_clear_draws(); /* the draw list keeps one frame */
    dx_app_step(app);
    if (fake.last_timeout != DX_WAIT_FOREVER) {
        fake.ticks = dx_ticks_add(fake.ticks, fake.last_timeout);
    }
}

static void steps(dx_app_t *app, int n)
{
    while (n-- > 0) {
        step(app);
    }
}

static void shell_start(dx_app_t *app)
{
    CHECK_INT(dx_app_init(app, dx_rom_screens, dx_rom_screen_count), 0);
    dx_app_set_tab(app, TAB_DATA);
    CHECK_INT(dx_app_start_services(app, radio_only, 1), 0);
    dx_app_step(app);
}

/* A held key through the shell: one fresh event, then `repeats`
 * repeats, each routed, then one step. */
static void held(dx_app_t *app, int type, int repeats)
{
    dx_ui_event_t ev = { type, 0, 0 };
    int i;

    for (i = 0; i <= repeats; i++) {
        ev.repeat = i > 0;
        dx_app_route(app, &ev);
        step(app);
    }
}

/* ---- Opening and closing ------------------------------------------------ */

TEST(select_opens_the_view_on_1_6)
{
    load_at(NULL, DX_ABI_1_6);
    CHECK(dx_data_audio_there());
    check_hint(HINT_SETTINGS);
    fake.levels[DX_SOUND_RADIO] = 40;
    fake.levels[DX_SOUND_RECORDINGS] = 55;
    CHECK_INT(key(DX_UI_SELECT), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_LEVEL);
    CHECK_INT(fake.level_calls, 4);
    CHECK_INT(fake.level_set_count, 0);
    CHECK_STR(fake.log, "deitrix: audio open volume=80 radio=40 sfx=100 recordings=55 games=100\n");
    check_hint(HINT_ROW);
    /* A further detent of the push leaves the page as it is. */
    CHECK_INT(send(DX_UI_SELECT, 1), DX_UI_HANDLED);
    CHECK_STR(last_log(), "deitrix: audio idle");
    CHECK(dx_data_audio_is_open());
    CHECK(!dx_data_audio_adjusting());
    CHECK_INT(fake.level_calls, 4);
}

TEST(longest_open_line)
{
    load_at(NULL, DX_ABI_1_6);
    fake.volume = 100;
    key(DX_UI_SELECT);
    CHECK_STR(fake.log,
              "deitrix: audio open volume=100 radio=100 sfx=100 recordings=100 games=100\n");
    CHECK_INT(strlen(fake.log), 74);
}

TEST(a_repeat_of_select_does_not_open)
{
    load_at(NULL, DX_ABI_1_6);
    send(DX_UI_SELECT, 1);
    CHECK(!dx_data_audio_is_open());
    CHECK_INT(fake.level_calls, 0);
    check_hint(HINT_SETTINGS);
}

/* With no level calls: the row is as on 1.6, a push opens the page on
 * Volume and UI sounds, and a walk to both ends makes no level call. */
static void opens_without_levels(uint32_t abi)
{
    load_at(SMALL, abi);
    check_hint(HINT_SETTINGS);
    draw();
    CHECK(strstr(fake.draws, "rect 0 48 320 16 fg fill\ntext 12 48 \"Audio\" bg fg s1\n") != NULL);
    CHECK_INT(key(DX_UI_SELECT), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_LEVEL);
    CHECK(dx_data_audio_is_open());
    CHECK_STR(last_log(), "deitrix: audio open volume=80");
    check_hint(HINT_ROW);
    CHECK_INT(key(DX_UI_UP), DX_UI_IGNORED);
    CHECK_STR(last_log(), "deitrix: audio end row=volume");
    CHECK_INT(key(DX_UI_DOWN), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_ROW_MOVED);
    CHECK_STR(last_log(), "deitrix: audio row=sound");
    check_hint(HINT_SOUND);
    CHECK_INT(key(DX_UI_DOWN), DX_UI_IGNORED);
    CHECK_STR(last_log(), "deitrix: audio end row=sound");
    draw();
    CHECK(strstr(fake.draws, "text 12 70 \"Volume\" dim none s1\n") != NULL);
    CHECK(strstr(fake.draws, "rect 0 86 320 16 fg fill\ntext 12 86 \"UI sounds\" bg fg s1\n") !=
          NULL);
    CHECK(strstr(fake.draws, "Radio tunes") == NULL);
    CHECK(inside_body());
    key(DX_UI_UP);
    key(DX_UI_BACK);
    CHECK(!dx_data_audio_is_open());
    CHECK_INT(fake.level_calls, 0);
}

TEST(the_page_opens_without_level_calls)
{
    opens_without_levels(DX_ABI_1_5);
    opens_without_levels(0);
}

TEST(select_and_back_close_left_does_not)
{
    open_page();
    /* The push starts adjusting, the next push ends it. */
    CHECK_INT(key(DX_UI_SELECT), DX_UI_HANDLED | DX_UI_DIRTY);
    CHECK_STR(last_log(), "deitrix: audio adjust volume");
    CHECK(dx_data_audio_adjusting());
    CHECK_INT(key(DX_UI_SELECT), DX_UI_HANDLED | DX_UI_DIRTY);
    CHECK_STR(last_log(), "deitrix: audio done volume");
    CHECK(!dx_data_audio_adjusting());
    /* The long push while adjusting ends it and keeps the page. */
    key(DX_UI_SELECT);
    CHECK_INT(key(DX_UI_BACK), DX_UI_HANDLED | DX_UI_DIRTY);
    CHECK_STR(last_log(), "deitrix: audio done volume");
    CHECK(!dx_data_audio_adjusting());
    CHECK(dx_data_audio_is_open());
    /* A further detent of either does nothing. */
    CHECK_INT(send(DX_UI_BACK, 1), DX_UI_HANDLED);
    CHECK_STR(last_log(), "deitrix: audio idle");
    CHECK_INT(send(DX_UI_SELECT, 1), DX_UI_HANDLED);
    CHECK(dx_data_audio_is_open());
    CHECK(!dx_data_audio_adjusting());
    /* The long push on a row closes the page. */
    CHECK_INT(key(DX_UI_BACK), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_LEVEL);
    CHECK_STR(last_log(), "deitrix: audio closed");
    CHECK(!dx_data_audio_is_open());
    check_hint(HINT_SETTINGS);
    CHECK_INT(fake.level_set_count, 0);
}

TEST(reset_closes_the_view)
{
    adjust_page();
    dx_data_reset();
    CHECK(!dx_data_audio_is_open());
    CHECK(!dx_data_audio_adjusting());
    dx_data_audio_close(); /* closed: nothing */
    CHECK(!dx_data_audio_is_open());
}

/* ---- Drawing --------------------------------------------------------------- */

TEST(view_draw_list)
{
    load_at(NULL, DX_ABI_1_6);
    fake.levels[DX_SOUND_RADIO] = 40;
    fake.levels[DX_SOUND_SFX] = 100;
    fake.levels[DX_SOUND_RECORDINGS] = 55;
    fake.levels[DX_SOUND_GAMES] = 0;
    key(DX_UI_SELECT);
    draw();
    CHECK(strstr(fake.draws, "text 172 23 \"SETTINGS\" fg none s1\n") != NULL);
    CHECK(strstr(fake.draws,
                 "line 0 41 319 41 faint\n"
                 "text 12 46 \"AUDIO\" fg none s1\n"
                 "line 0 64 319 64 faint\n"
                 "rect 0 70 320 16 fg fill\n"
                 "text 12 70 \"Volume\" bg fg s1\n"
                 "text 300 70 \"80\" bg fg s1\n"
                 "rect 108 73 176 10 bg outline\n"
                 "rect 110 75 137 6 bg fill\n"
                 "text 12 86 \"Radio tunes\" dim none s1\n"
                 "text 300 86 \"40\" fg none s1\n"
                 "rect 108 89 176 10 dim outline\n"
                 "rect 110 91 68 6 fg fill\n"
                 "text 12 102 \"Effects\" dim none s1\n"
                 "text 292 102 \"100\" fg none s1\n"
                 "rect 108 105 176 10 dim outline\n"
                 "rect 110 107 172 6 fg fill\n"
                 "text 12 118 \"Recordings\" dim none s1\n"
                 "text 300 118 \"55\" fg none s1\n"
                 "rect 108 121 176 10 dim outline\n"
                 "rect 110 123 94 6 fg fill\n"
                 "text 12 134 \"Games\" dim none s1\n"
                 "text 308 134 \"0\" fg none s1\n"
                 "rect 108 137 176 10 dim outline\n"
                 "text 12 150 \"UI sounds\" dim none s1\n"
                 "text 300 150 \"On\" fg none s1\n"
                 "text 12 174 \"Every sound of the device\" dim none s1\n") != NULL);
    CHECK(inside_body());
    /* The last row selected: its line under the rows. */
    key(DX_UI_DOWN);
    key(DX_UI_DOWN);
    key(DX_UI_DOWN);
    key(DX_UI_DOWN);
    key(DX_UI_DOWN);
    draw();
    CHECK(strstr(fake.draws, "text 12 174 \"Tones and sounds of the controls\" dim none s1\n") !=
          NULL);
    CHECK(strstr(fake.draws, "rect 0 150 320 16 fg fill\n"
                             "text 12 150 \"UI sounds\" bg fg s1\n"
                             "text 300 150 \"On\" bg fg s1\n"
                             "text 12 174") != NULL);
    CHECK(inside_body());
    key(DX_UI_UP);
    draw();
    CHECK(strstr(fake.draws, "text 12 174 \"Holotape games\" dim none s1\n") != NULL);
}

TEST(adjusting_shows_its_mark_and_note)
{
    adjust_page();
    draw();
    CHECK(strstr(fake.draws, "text 2 86 \">\" bg fg s1\n") != NULL);
    CHECK(strstr(fake.draws, "text 12 174 \"" NOTE_ADJUST "\" dim none s1\n") != NULL);
    CHECK(inside_body());
    check_hint(HINT_ADJUST);
    key(DX_UI_SELECT);
    draw();
    CHECK(strstr(fake.draws, "\">\"") == NULL);
    CHECK(strstr(fake.draws, NOTE_ADJUST) == NULL);
    check_hint(HINT_ROW);
}

/* ---- Keys ------------------------------------------------------------------ */

TEST(up_down_move_and_stop_at_both_ends)
{
    open_page();
    CHECK_INT(key(DX_UI_UP), DX_UI_IGNORED);
    CHECK_STR(last_log(), "deitrix: audio end row=volume");
    CHECK_INT(key(DX_UI_DOWN), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_ROW_MOVED);
    CHECK_STR(last_log(), "deitrix: audio row=radio");
    CHECK_INT(send(DX_UI_DOWN, 1), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_ROW_MOVED);
    CHECK_STR(last_log(), "deitrix: audio row=sfx");
    CHECK_INT(key(DX_UI_DOWN), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_ROW_MOVED);
    CHECK_INT(key(DX_UI_DOWN), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_ROW_MOVED);
    CHECK_STR(last_log(), "deitrix: audio row=games");
    CHECK_INT(key(DX_UI_DOWN), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_ROW_MOVED);
    CHECK_STR(last_log(), "deitrix: audio row=sound");
    CHECK_INT(key(DX_UI_DOWN), DX_UI_IGNORED);
    CHECK_STR(last_log(), "deitrix: audio end row=sound");
    CHECK_INT(key(DX_UI_UP), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_ROW_MOVED);
    CHECK_STR(last_log(), "deitrix: audio row=games");
    CHECK_INT(fake.level_set_count, 0);
}

TEST(a_turn_on_a_row_never_sets)
{
    open_page();
    key(DX_UI_DOWN);
    key(DX_UI_DOWN);
    send(DX_UI_DOWN, 1);
    key(DX_UI_UP);
    send(DX_UI_UP, 1);
    key(DX_UI_UP);
    CHECK_INT(fake.level_set_count, 0);
    CHECK_INT(fake.levels[DX_SOUND_RADIO], 100);
    CHECK_INT(fake.levels[DX_SOUND_GAMES], 100);
}

TEST(steps_of_five_by_row_and_kind)
{
    static const uint32_t kinds[] = { DX_SOUND_RADIO, DX_SOUND_SFX, DX_SOUND_RECORDINGS,
                                      DX_SOUND_GAMES };
    static const char *const names[] = { "radio", "sfx", "recordings", "games" };
    char want[64];
    int i;

    load_at(NULL, DX_ABI_1_6);
    for (i = 0; i < 4; i++) {
        fake.levels[kinds[i]] = 83;
    }
    key(DX_UI_SELECT);
    for (i = 0; i < 4; i++) {
        int sets = fake.level_set_count;

        key(DX_UI_DOWN);
        key(DX_UI_SELECT); /* adjust */
        /* Off the grid: the next multiple of 5 each way. Clockwise adds. */
        CHECK_INT(key(DX_UI_DOWN), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_SOUNDED);
        CHECK_INT(fake.levels[kinds[i]], 85);
        tfmt(want, sizeof(want), "deitrix: audio %s=85", names[i]);
        CHECK_STR(last_log(), want);
        CHECK_INT(send(DX_UI_DOWN, 1), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_SOUNDED);
        CHECK_INT(fake.levels[kinds[i]], 90);
        CHECK_INT(key(DX_UI_UP), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_SOUNDED);
        CHECK_INT(send(DX_UI_UP, 1), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_SOUNDED);
        CHECK_INT(fake.levels[kinds[i]], 80);
        CHECK_INT(fake.level_set_count, sets + 4);
        CHECK_INT(fake.level_sets[sets].which, kinds[i]);
        CHECK_INT(fake.level_sets[sets].level, 85);
        CHECK_INT(fake.level_sets[sets + 3].which, kinds[i]);
        CHECK_INT(fake.level_sets[sets + 3].level, 80);
        key(DX_UI_SELECT); /* done */
    }
    /* From 83 down: 80. */
    fake.levels[DX_SOUND_RADIO] = 83;
    key(DX_UI_BACK);
    key(DX_UI_SELECT);
    key(DX_UI_DOWN);
    key(DX_UI_SELECT);
    key(DX_UI_UP);
    CHECK_INT(fake.levels[DX_SOUND_RADIO], 80);
    /* The master never moved. */
    CHECK_INT(fake.volume, 80);
}

TEST(limits_refuse_with_one_deny)
{
    unsigned f = 0;
    int sets;
    int v;

    adjust_page();
    for (v = 100; v > 0; v -= 5) {
        send(DX_UI_UP, 1);
    }
    CHECK_INT(fake.levels[DX_SOUND_RADIO], 0);
    /* The steps store once, after the quiet time. */
    dx_service_autosave.tick(fake.ticks, &f);
    fake.ticks += DX_SAVE_QUIET_MS;
    dx_service_autosave.tick(fake.ticks, &f);
    CHECK_INT(fake.store_count, 1);
    fake.tone_count = 0;
    sets = fake.level_set_count;
    CHECK_INT(key(DX_UI_UP), DX_UI_HANDLED);
    CHECK_STR(last_log(), "deitrix: audio refused radio=0");
    CHECK_INT(tones_of(DENY_HZ), 1);
    CHECK_INT(send(DX_UI_UP, 1), DX_UI_HANDLED);
    CHECK_INT(tones_of(DENY_HZ), 1);
    key(DX_UI_SELECT);
    key(DX_UI_DOWN);
    key(DX_UI_SELECT);
    CHECK_INT(key(DX_UI_DOWN), DX_UI_HANDLED);
    CHECK_STR(last_log(), "deitrix: audio refused sfx=100");
    CHECK_INT(tones_of(DENY_HZ), 2);
    CHECK_INT(send(DX_UI_DOWN, 1), DX_UI_HANDLED);
    CHECK_INT(tones_of(DENY_HZ), 2);
    CHECK_INT(fake.level_set_count, sets);
    /* No change counted: no second store. */
    fake.ticks += DX_SAVE_MAX_MS + 1;
    CHECK_INT(dx_service_autosave.tick(fake.ticks, &f), 0);
    CHECK_INT(fake.store_count, 1);
    draw();
    /* An empty bar: the outline only. */
    CHECK(strstr(fake.draws, "text 308 86 \"0\" fg none s1\nrect 108 89 176 10 dim outline\n"
                             "rect 0 102") != NULL);
}

TEST(held_left_in_the_view_never_changes_the_tab)
{
    dx_app_t app;

    load_at(NULL, DX_ABI_1_6);
    shell_start(&app);
    steps(&app, fake_tap(FAKE_SELECT));
    CHECK(dx_data_audio_is_open());
    steps(&app, fake_tap(FAKE_DOWN));
    steps(&app, fake_tap(FAKE_SELECT));
    CHECK(dx_data_audio_adjusting());
    held(&app, DX_UI_UP, 30);
    CHECK_INT(app.tab, TAB_DATA);
    CHECK(dx_data_audio_is_open());
    CHECK(dx_data_audio_adjusting());
    CHECK_INT(fake.levels[DX_SOUND_RADIO], 0);
    CHECK_STR(data->hint(data->st), HINT_ADJUST);
    CHECK(strstr(fake.log, "deitrix: tab=") == NULL);
}

/* ---- The sound of a step ------------------------------------------------- */

/* A step as the shell routes it: the screen, then the shell's sound. */
static unsigned step_as_shell(int type)
{
    dx_ui_event_t ev = { type, 0, 0 };
    unsigned r = data->event(data->st, &ev);

    dx_ui_sound_event(dx_ui_sound_for(&ev, r, 0), r, 0);
    return r;
}

TEST(a_step_plays_the_move_tone_as_its_kind)
{
    static const uint32_t kinds[] = { DX_SOUND_RADIO, DX_SOUND_SFX, DX_SOUND_RECORDINGS,
                                      DX_SOUND_GAMES };
    int i;

    open_page();
    for (i = 0; i < 4; i++) {
        int at, set;

        key(DX_UI_DOWN);
        key(DX_UI_SELECT);
        at = fake.audio_count;
        set = fake.level_set_count;
        step_as_shell(DX_UI_UP);
        /* One tone, after the set, and nothing from the shell. */
        CHECK_INT(fake.audio_count, at + 1);
        CHECK_INT(fake.level_set_count, set + 1);
        CHECK_INT(fake.level_sets[set].audio_at, at);
        CHECK_INT(fake.audio[at].op, FAKE_AU_TONE);
        CHECK_INT(fake.audio[at].n, MOVE_HZ);
        CHECK_INT(fake.audio[at].first, 12);
        CHECK_INT(fake.audio[at].kind, kinds[i]);
        key(DX_UI_SELECT);
    }
}

TEST(no_tone_with_ui_sounds_off)
{
    adjust_page();
    fake.audio_count = 0;
    dx_ui_sound_enable(DX_UI_SOUND_OFF);
    CHECK_INT(step_as_shell(DX_UI_UP), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_SOUNDED);
    CHECK_INT(fake.level_set_count, 1);
    CHECK_INT(fake.audio_count, 0);
}

TEST(a_tone_not_a_table_on_full)
{
    adjust_page();
    fake.audio_count = 0;
    fake.sysinfo.hw_flags = DX_HW_AUDIO | DX_HW_AUDIO_MID;
    dx_ui_sound_enable(DX_UI_SOUND_FULL);
    step_as_shell(DX_UI_UP);
    CHECK_INT(fake.audio_count, 1);
    CHECK_INT(fake.audio[0].op, FAKE_AU_TONE);
    CHECK_INT(fake.audio[0].n, MOVE_HZ);
    CHECK_INT(fake.audio[0].kind, DX_SOUND_RADIO);
    dx_ui_sound_enable(DX_UI_SOUND_ON);
}

TEST(no_tone_while_a_station_plays)
{
    load_at(SMALL, DX_ABI_1_6);
    /* Start the recorded station. */
    CHECK_INT(dx_radio_play(1, 0), 0);
    CHECK_INT(dx_radio_current(), 1);
    CHECK_INT(key(DX_UI_SELECT), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_LEVEL);
    key(DX_UI_DOWN);
    key(DX_UI_DOWN);
    key(DX_UI_DOWN);
    key(DX_UI_SELECT);
    fake.audio_count = 0;
    fake.tone_count = 0;
    CHECK_INT(step_as_shell(DX_UI_UP), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_SOUNDED);
    CHECK_INT(fake.levels[DX_SOUND_RECORDINGS], 95);
    CHECK_INT(fake.tone_count, 0);
    CHECK_INT(fake.audio_count, 0);
    CHECK_INT(dx_radio_current(), 1);
    dx_radio_stop();
}

/* ---- The wheel and the mode selector ------------------------------------- */

TEST(the_wheel_closes_the_page_and_pages)
{
    dx_app_t app;
    dx_event_t ev = { DX_EV_DIAL, DX_DIAL_SUB, 2 };

    /* From a row. */
    open_page();
    CHECK_INT(key(DX_UI_PAGE_NEXT), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_TAB_MOVED);
    CHECK(!dx_data_audio_is_open());
    check_hint(DX_HINT_PAGE); /* NOTES on an empty card */
    /* From adjusting: the level keeps its last value. */
    adjust_page();
    key(DX_UI_UP);
    CHECK_INT(key(DX_UI_PAGE_NEXT), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_TAB_MOVED);
    CHECK(!dx_data_audio_is_open());
    CHECK(!dx_data_audio_adjusting());
    CHECK_INT(fake.levels[DX_SOUND_RADIO], 95);
    /* Two detents through the shell: NOTES, then TAPES. */
    load_at(NULL, DX_ABI_1_6);
    shell_start(&app);
    steps(&app, fake_tap(FAKE_SELECT));
    CHECK(dx_data_audio_is_open());
    fake.log[0] = '\0';
    dx_app_input(&app, &ev);
    dx_app_step(&app);
    CHECK(!dx_data_audio_is_open());
    CHECK(strstr(fake.log, "deitrix: data tapes") != NULL);
    CHECK_INT(app.tab, TAB_DATA);
}

TEST(the_dial_changes_the_tab_and_closes_the_view)
{
    dx_app_t app;
    int n;

    load_at(NULL, DX_ABI_1_6);
    shell_start(&app);
    n = fake_tap(FAKE_SELECT);
    n += fake_tap(FAKE_DOWN);
    n += fake_tap(FAKE_SELECT);
    n += fake_tap(FAKE_UP);
    steps(&app, n);
    CHECK(dx_data_audio_is_open());
    CHECK_INT(fake.levels[DX_SOUND_RADIO], 95);
    steps(&app, fake_tab(&app, 0));
    CHECK(app.tab != TAB_DATA);
    CHECK(!dx_data_audio_is_open());
    steps(&app, fake_tab(&app, TAB_DATA));
    CHECK_INT(app.tab, TAB_DATA);
    CHECK(!dx_data_audio_is_open());
    CHECK(!dx_data_audio_adjusting());
    CHECK_STR(data->hint(data->st), HINT_SETTINGS);
    CHECK_INT(fake.levels[DX_SOUND_RADIO], 95);
}

/* ---- RADIO's Volume row -------------------------------------------------- */

TEST(radio_volume_push_opens_nothing)
{
    dx_ui_event_t ev = { DX_UI_SELECT, 0, 0 };

    load_at(NULL, DX_ABI_1_6);
    fake.level_calls = 0;
    fake.log[0] = '\0';
    /* With no station the cursor starts on the Volume row. */
    CHECK_INT(radio->event(radio->st, &ev), DX_UI_IGNORED);
    CHECK_STR(fake.log, "deitrix: radio idle\n");
    CHECK_INT(fake.level_calls, 0);
    CHECK(!dx_data_audio_is_open());
    CHECK_STR(radio->hint(radio->st), HINT_VOLUME);
}

/* ---- Failed calls ---------------------------------------------------------- */

TEST(a_failed_read_opens_two_rows)
{
    load_at(NULL, DX_ABI_1_6);
    fake.level_rc = DX_EIO;
    CHECK_INT(key(DX_UI_SELECT), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_LEVEL);
    CHECK(dx_data_audio_is_open());
    CHECK_STR(fake.log, "deitrix: audio open volume=80\n");
    key(DX_UI_DOWN);
    CHECK_STR(last_log(), "deitrix: audio row=sound");
    fake.level_rc = 0;
}

TEST(a_failed_set_keeps_the_row)
{
    uint32_t f = 0;

    adjust_page();
    fake.level_rc = DX_EIO;
    fake.tone_count = 0;
    CHECK_INT(key(DX_UI_UP), DX_UI_HANDLED);
    CHECK_STR(last_log(), "deitrix: audio failed radio rc=-5");
    CHECK_INT(tones_of(DENY_HZ), 1);
    CHECK_INT(send(DX_UI_UP, 1), DX_UI_HANDLED);
    CHECK_INT(tones_of(DENY_HZ), 1);
    CHECK_INT(tones_of(MOVE_HZ), 0);
    CHECK_INT(fake.level_set_count, 0);
    draw();
    CHECK(strstr(fake.draws, "text 292 86 \"100\" bg fg s1\n") != NULL);
    fake.ticks += DX_SAVE_MAX_MS + 1;
    CHECK_INT(dx_service_autosave.tick(fake.ticks, &f), 0);
    CHECK_INT(fake.level_calls, 4 + 2);
    fake.level_rc = 0;
}

/* ---- Volume and UI sounds ------------------------------------------------- */

static int volume_calls(void)
{
    int n = 0;
    int i;

    for (i = 0; i < fake.audio_count; i++) {
        n += fake.audio[i].op == FAKE_AU_VOLUME;
    }
    return n;
}

static uint32_t changes(void)
{
    return dx_content_settings()->changes;
}

/* The autosave past its quiet time. */
static void quiet(void)
{
    unsigned f = 0;

    dx_service_autosave.tick(fake.ticks, &f);
    fake.ticks += DX_SAVE_MAX_MS + 1;
    dx_service_autosave.tick(fake.ticks, &f);
}

TEST(six_rows_in_order)
{
    static const char *const keys_down[] = { "radio", "sfx", "recordings", "games", "sound" };
    static const char *const keys_up[] = { "games", "recordings", "sfx", "radio", "volume" };
    char want[64];
    int i;

    load_at(NULL, DX_ABI_1_6);
    fake.levels[DX_SOUND_RADIO] = 40;
    fake.levels[DX_SOUND_RECORDINGS] = 50;
    fake.levels[DX_SOUND_GAMES] = 30;
    key(DX_UI_SELECT);
    CHECK_STR(fake.log, "deitrix: audio open volume=80 radio=40 sfx=100 recordings=50 games=30\n");
    for (i = 0; i < 5; i++) {
        key(DX_UI_DOWN);
        tfmt(want, sizeof(want), "deitrix: audio row=%s", keys_down[i]);
        CHECK_STR(last_log(), want);
    }
    CHECK_INT(key(DX_UI_DOWN), DX_UI_IGNORED);
    CHECK_STR(last_log(), "deitrix: audio end row=sound");
    for (i = 0; i < 5; i++) {
        key(DX_UI_UP);
        tfmt(want, sizeof(want), "deitrix: audio row=%s", keys_up[i]);
        CHECK_STR(last_log(), want);
    }
    CHECK_INT(key(DX_UI_UP), DX_UI_IGNORED);
    CHECK_STR(last_log(), "deitrix: audio end row=volume");
    draw();
    CHECK(strstr(fake.draws, "text 12 70 \"Volume\" bg fg s1\n") != NULL);
    CHECK(strstr(fake.draws, "text 12 86 \"Radio tunes\" dim none s1\n") != NULL);
    CHECK(strstr(fake.draws, "text 12 102 \"Effects\" dim none s1\n") != NULL);
    CHECK(strstr(fake.draws, "text 12 118 \"Recordings\" dim none s1\n") != NULL);
    CHECK(strstr(fake.draws, "text 12 134 \"Games\" dim none s1\n") != NULL);
    CHECK(strstr(fake.draws, "text 12 150 \"UI sounds\" dim none s1\n") != NULL);
    CHECK(inside_body());
}

TEST(volume_steps_of_five_to_both_limits)
{
    dx_settings_t *st;
    uint32_t c;
    int v;

    load_at(NULL, DX_ABI_1_6);
    st = dx_content_settings();
    fake.volume = 83;
    dx_settings_set_volume(st, 83);
    key(DX_UI_SELECT);
    CHECK_INT(key(DX_UI_SELECT), DX_UI_HANDLED | DX_UI_DIRTY);
    CHECK_STR(last_log(), "deitrix: audio adjust volume");
    c = changes();
    CHECK_INT(key(DX_UI_DOWN), DX_UI_HANDLED | DX_UI_DIRTY);
    CHECK_STR(last_log(), "deitrix: audio volume=85");
    CHECK_INT(fake.volume, 85);
    CHECK_INT(st->volume, 85);
    CHECK_INT(changes(), c + 1);
    CHECK_INT(send(DX_UI_DOWN, 1), DX_UI_HANDLED | DX_UI_DIRTY);
    CHECK_STR(last_log(), "deitrix: audio volume=90");
    CHECK_INT(fake.volume, 90);
    CHECK_INT(st->volume, 90);
    CHECK_INT(changes(), c + 2);
    key(DX_UI_DOWN);
    key(DX_UI_DOWN);
    CHECK_INT(fake.volume, 100);
    quiet();
    c = changes();
    fake.tone_count = 0;
    CHECK_INT(key(DX_UI_DOWN), DX_UI_HANDLED);
    CHECK_STR(last_log(), "deitrix: audio refused volume=100");
    CHECK_INT(tones_of(DENY_HZ), 1);
    CHECK_INT(send(DX_UI_DOWN, 1), DX_UI_HANDLED);
    CHECK_INT(tones_of(DENY_HZ), 1);
    CHECK_INT(changes(), c);
    for (v = 100; v > 0; v -= 5) {
        send(DX_UI_UP, 1);
    }
    CHECK_INT(fake.volume, 0);
    CHECK_INT(st->volume, 0);
    quiet();
    c = changes();
    fake.tone_count = 0;
    CHECK_INT(key(DX_UI_UP), DX_UI_HANDLED);
    CHECK_STR(last_log(), "deitrix: audio refused volume=0");
    CHECK_INT(tones_of(DENY_HZ), 1);
    CHECK_INT(send(DX_UI_UP, 1), DX_UI_HANDLED);
    CHECK_INT(tones_of(DENY_HZ), 1);
    CHECK_INT(changes(), c);
    /* No change counted: nothing more to store. */
    fake.ticks += DX_SAVE_MAX_MS + 1;
    {
        unsigned f = 0;

        CHECK_INT(dx_service_autosave.tick(fake.ticks, &f), 0);
    }
    CHECK_INT(fake.level_set_count, 0);
}

TEST(a_volume_step_reaches_both_saves)
{
    int writes;

    open_page();
    key(DX_UI_SELECT);
    writes = fake.save_writes;
    key(DX_UI_UP);
    CHECK_STR(last_log(), "deitrix: audio volume=75");
    quiet();
    CHECK_INT(fake.save_writes, writes + 1);
    CHECK_INT(fake.store_count, 1);
    CHECK_INT(fake.stored[4], 75);
    /* A refused step asks for neither. */
    fake.volume = 0;
    key(DX_UI_UP);
    CHECK_STR(last_log(), "deitrix: audio refused volume=0");
    quiet();
    CHECK_INT(fake.save_writes, writes + 1);
    CHECK_INT(fake.store_count, 1);
}

TEST(the_volume_row_follows_the_kernel)
{
    open_page();
    CHECK_STR(fake.log, "deitrix: audio open volume=80 radio=100 sfx=100 recordings=100 games=100\n");
    /* The wheel moves the master; the page keeps no copy. */
    fake.volume = 70;
    draw();
    CHECK(strstr(fake.draws, "text 300 70 \"70\" bg fg s1\n") != NULL);
    key(DX_UI_SELECT);
    CHECK_INT(key(DX_UI_DOWN), DX_UI_HANDLED | DX_UI_DIRTY);
    CHECK_STR(last_log(), "deitrix: audio volume=75");
    CHECK_INT(fake.volume, 75);
    CHECK_INT(dx_content_settings()->volume, 75);
}

TEST(a_step_onto_the_copy_still_counts)
{
    open_page();
    fake.volume = 75;
    CHECK_INT(dx_content_settings()->volume, 80);
    key(DX_UI_SELECT);
    CHECK_INT(key(DX_UI_DOWN), DX_UI_HANDLED | DX_UI_DIRTY);
    CHECK_STR(last_log(), "deitrix: audio volume=80");
    CHECK_INT(fake.volume, 80);
    quiet();
    CHECK_INT(fake.store_count, 1);
    CHECK_INT(fake.stored[4], 80);
}

TEST(volume_before_1_6)
{
    load_at(NULL, 0);
    key(DX_UI_SELECT);
    CHECK_STR(fake.log, "deitrix: audio open volume=80\n");
    /* The copy is the only number there: the fake's master reads -1. */
    dx_settings_set_volume(dx_content_settings(), 60);
    draw();
    CHECK(strstr(fake.draws, "text 300 70 \"60\" bg fg s1\n") != NULL);
    key(DX_UI_SELECT);
    fake.audio_count = 0;
    CHECK_INT(key(DX_UI_DOWN), DX_UI_HANDLED | DX_UI_DIRTY);
    CHECK_STR(last_log(), "deitrix: audio volume=65");
    CHECK_INT(volume_calls(), 1);
    CHECK_INT(fake.volume, 65);
    CHECK_INT(dx_content_settings()->volume, 65);
    quiet();
    CHECK_INT(fake.level_calls, 0);
    CHECK_INT(fake.store_count, 0);
}

/* The page open on its UI sounds row. */
static void on_sound_row(uint32_t abi, uint32_t hw)
{
    int n;

    load_at(NULL, abi);
    fake.sysinfo.hw_flags = hw;
    key(DX_UI_SELECT);
    for (n = 0; n < 6 && strcmp(last_log(), "deitrix: audio row=sound") != 0; n++) {
        key(DX_UI_DOWN);
    }
    CHECK_STR(last_log(), "deitrix: audio row=sound");
}

TEST(ui_sounds_steps_on_a_push)
{
    static const int plain[] = { 0, 1 };
    static const int full[] = { 2, 3, 0, 1 };
    dx_settings_t *st;
    char want[64];
    uint32_t c;
    int i;

    on_sound_row(DX_ABI_1_6, 0);
    st = dx_content_settings();
    CHECK_INT(st->ui_sound, 1);
    for (i = 0; i < 2; i++) {
        c = changes();
        CHECK_INT(key(DX_UI_SELECT), DX_UI_HANDLED | DX_UI_DIRTY);
        tfmt(want, sizeof(want), "deitrix: audio sound=%d", plain[i]);
        CHECK_STR(last_log(), want);
        CHECK_INT(st->ui_sound, plain[i]);
        CHECK_INT(dx_ui_sound_enabled(), plain[i]);
        CHECK_INT(changes(), c + 1);
        CHECK(!dx_data_audio_adjusting());
        /* A further detent does nothing. */
        CHECK_INT(send(DX_UI_SELECT, 1), DX_UI_HANDLED);
        CHECK_INT(st->ui_sound, plain[i]);
    }
    on_sound_row(DX_ABI_1_6, DX_HW_AUDIO | DX_HW_AUDIO_MID);
    st = dx_content_settings();
    dx_settings_set_ui_sound(st, 1);
    for (i = 0; i < 4; i++) {
        c = changes();
        key(DX_UI_SELECT);
        tfmt(want, sizeof(want), "deitrix: audio sound=%d", full[i]);
        CHECK_STR(last_log(), want);
        CHECK_INT(st->ui_sound, full[i]);
        CHECK_INT(changes(), c + 1);
        send(DX_UI_SELECT, 1);
        CHECK_INT(st->ui_sound, full[i]);
    }
    /* A turn moves the row and changes nothing. */
    c = changes();
    CHECK_INT(key(DX_UI_UP), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_ROW_MOVED);
    CHECK_STR(last_log(), "deitrix: audio row=games");
    key(DX_UI_DOWN);
    CHECK_INT(key(DX_UI_DOWN), DX_UI_IGNORED);
    send(DX_UI_DOWN, 1);
    CHECK_INT(st->ui_sound, 1);
    CHECK_INT(changes(), c);
    dx_ui_sound_enable(DX_UI_SOUND_ON);
}

TEST(the_three_hints)
{
    int n;

    open_page();
    check_hint(HINT_ROW);
    key(DX_UI_SELECT);
    check_hint(HINT_ADJUST);
    key(DX_UI_SELECT);
    for (n = 0; n < 6 && strcmp(last_log(), "deitrix: audio row=sound") != 0; n++) {
        key(DX_UI_DOWN);
    }
    CHECK_STR(last_log(), "deitrix: audio row=sound");
    check_hint(HINT_SOUND);
}

TEST(zz_no_leaks)
{
    fake_reset();
    CHECK_INT(fake_live_blocks(), 0);
}
