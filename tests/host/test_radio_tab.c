/* The RADIO tab against the fake platform and the radio service. */
#include "rc_test.h"
#include "tfmt.h"

#include <string.h>

#include "app.h"
#include "content.h"
#include "fake_platform.h"
#include "screens/radio_screen.h"
#include "screens/screens.h"
#include "services/services.h"
#include "services/sfx_table.h"
#include "ui/frame.h"

#define CHECK_INT(a, b) CHECK_EQ((int64_t)(a), (int64_t)(b))

#define INI_PATH  "/PIPBOY/DATA/RADIO.INI"
#define TAB_RADIO 4
#define DENY_HZ   180

static const dx_screen_t *const radio = &dx_screen_radio;
static char text[DX_RADIO_LIMIT];

/* 1 a tune, 2 a looping track of two chunks, 3 a track played once,
 * 4 a track whose file is missing. */
static const char SMALL[] =
    "version = 1\n"
    "[station.1]\nname = Morning\nkind = tune\nfile = MORN.TUN\n"
    "[station.2]\nname = Hearth\nkind = pcm\nfile = HEARTH.PCM\n"
    "[station.3]\nname = Once\nkind = pcm\nfile = ONCE.PCM\nloop = no\n"
    "[station.4]\nname = Gone\nkind = pcm\nfile = GONE.PCM\n";

/* Loads `ini` (NULL: no file) as the card's RADIO.INI, with the files
 * of SMALL, and starts the radio as dx_main does. */
static void load_at(const char *ini, uint8_t volume)
{
    fake_reset();
    if (ini != NULL) {
        fake_add_text(INI_PATH, ini);
    }
    fake_add_text("/PIPBOY/DATA/RADIO/MORN.TUN", "version 1\nC4 D4 R/8\n");
    fake_add_fill("/PIPBOY/DATA/RADIO/HEARTH.PCM", 2 * DX_RADIO_CHUNK, 128);
    fake_add_fill("/PIPBOY/DATA/RADIO/ONCE.PCM", 2 * DX_RADIO_CHUNK + 500, 128);
    dx_ui_sound_block(0);
    dx_content_load();
    dx_content_load_saves(volume);
    dx_radio_attach(dx_content_radio());
    dx_service_radio.init(fake.ticks);
    dx_radio_screen_reset();
    fake.log[0] = '\0';
}

static void load(const char *ini)
{
    load_at(ini, 80);
}

static unsigned send(int type, int repeat)
{
    dx_ui_event_t ev = { type, repeat, 0 };

    return radio->event(radio->st, &ev);
}

static unsigned key(int type)
{
    return send(type, 0);
}

static void draw(void)
{
    dx_ctx_t c = fake_ctx();

    fake_clear_draws();
    radio->draw(radio->st, &c, dx_frame_body());
}

static int has_text(const char *t)
{
    return fake_find_text(t) != NULL;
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

/* Every point inside the body, and every text inside it too. */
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
    return fake_points_inside(b);
}

/* The y of the row of text t, or -1. */
static int text_y(const char *t)
{
    const fake_text_t *f = fake_find_text(t);

    return f == NULL ? -1 : f->y;
}

static int deny_tones(void)
{
    int n = 0;
    int i;

    for (i = 0; i < fake.tone_count; i++) {
        n += fake.tones[i][0] == DENY_HZ;
    }
    return n;
}

static void check_hint(const char *want)
{
    const char *h = radio->hint(radio->st);

    CHECK_STR(h, want);
    CHECK(strlen(h) <= DX_HINT_MAX);
}

TEST(first_view_draw_list)
{
    load(SMALL);
    draw();
    CHECK_STR(fake.draws,
              "rect 0 28 320 16 fg fill\n"
              "text 12 28 \"Morning\" bg fg s1\n"
              "text 12 44 \"Hearth\" fg none s1\n"
              "text 12 60 \"Once\" fg none s1\n"
              "text 12 76 \"Gone\" dim none s1\n"
              "line 0 128 319 128 faint\n"
              "text 12 134 \"Radio off.\" dim none s1\n");
    CHECK(inside_body());
    check_hint("TURN: move  TUNER: tune  PUSH: play");
    /* Off at start: no line until what is shown changes. */
    CHECK_STR(fake.log, "");
}

TEST(start_stop_and_switch)
{
    dx_settings_t *set = dx_content_settings();
    uint32_t changes;

    load(SMALL);
    changes = set->changes;
    CHECK_INT(key(DX_UI_SELECT), DX_UI_HANDLED | DX_UI_DIRTY);
    CHECK_STR(fake.log, "deitrix: radio station=1\n");
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNE);
    CHECK_INT(fake.seq_count, 1);
    CHECK_INT(set->last_station, 1);
    CHECK_INT(set->changes, changes + 1);
    draw();
    CHECK_STR(strstr(fake.draws, "rect 0 28"),
              "rect 0 28 320 16 fg fill\n"
              "text 268 28 \"ON AIR\" bg fg s1\n"
              "text 12 28 \"Morning\" bg fg s1\n"
              "text 12 44 \"Hearth\" fg none s1\n"
              "text 12 60 \"Once\" fg none s1\n"
              "text 12 76 \"Gone\" dim none s1\n"
              "line 0 128 319 128 faint\n"
              "text 12 134 \"Playing Morning\" fg none s1\n"
              "text 12 150 \"tune\" dim none s1\n");
    CHECK(inside_body());
    check_hint("TURN: move  TUNER: tune  PUSH: stop");
    /* A SELECT with repeats does nothing more. */
    CHECK_INT(send(DX_UI_SELECT, 1), DX_UI_IGNORED);
    CHECK_INT(fake.seq_count, 1);
    /* Another station switches: the tune stops, the stream starts. */
    CHECK_INT(key(DX_UI_DOWN), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_ROW_MOVED);
    CHECK_STR(last_log(), "deitrix: radio row=1");
    check_hint("TURN: move  TUNER: tune  PUSH: play");
    CHECK_INT(key(DX_UI_SELECT), DX_UI_HANDLED | DX_UI_DIRTY);
    CHECK_STR(last_log(), "deitrix: radio station=2");
    CHECK_INT(dx_radio_state(), DX_RADIO_PCM);
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), 1);
    CHECK_INT(fake_audio_ops(FAKE_AU_SAMPLE), 1);
    CHECK_INT(set->last_station, 2);
    draw();
    CHECK_INT(text_y("ON AIR"), 44);
    CHECK(has_text("Playing Hearth"));
    CHECK(has_text("recording"));
    CHECK(!has_text("HEARTH"));
    CHECK(strstr(fake.log, "deitrix: radio shows Playing Hearth\n") != NULL);
    /* SELECT on the playing station stops it; the station stays picked. */
    changes = set->changes;
    CHECK_INT(key(DX_UI_SELECT), DX_UI_HANDLED | DX_UI_DIRTY);
    CHECK_STR(last_log(), "deitrix: radio off");
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), 2);
    CHECK_INT(set->last_station, 2);
    CHECK_INT(set->changes, changes);
    draw();
    CHECK(!has_text("ON AIR"));
    CHECK(has_text("Radio off."));
    CHECK_STR(last_log(), "deitrix: radio shows Off");
    /* UI tones come back once the radio stops. */
    fake.tone_count = 0;
    dx_ui_sound(DX_SND_MOVE);
    CHECK_INT(fake.tone_count, 1);
}

/* Through the app shell with the radio service: one step, then the
 * clock moves to the wait's end, as the board would. */
static const dx_service_t *const radio_only[] = { &dx_service_radio };

static void shell_start(dx_app_t *app)
{
    CHECK_INT(dx_app_init(app, dx_rom_screens, dx_rom_screen_count), 0);
    dx_app_set_tab(app, TAB_RADIO);
    CHECK_INT(dx_app_start_services(app, radio_only, 1), 0);
    dx_app_step(app);
}

static void step(dx_app_t *app)
{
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

/* One fresh event through the shell, then `repeats`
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

TEST(block_follows_the_track_and_its_wrap)
{
    dx_app_t app;
    int i, n;

    load(SMALL);
    shell_start(&app);
    n = fake_tap(FAKE_DOWN);
    n += fake_tap(FAKE_SELECT);
    steps(&app, n + 1); /* one more step draws the click */
    CHECK_INT(dx_radio_current(), 1);
    CHECK(fake_find_text("Playing Hearth") != NULL);
    CHECK(fake_find_text("recording") != NULL);
    CHECK(fake_find_text("track 1 of 1") == NULL);
    /* The track is two chunks long: 6 s of play wrap it three times.
     * Nothing shown changes, so no frame. */
    fake_clear_draws();
    fake.presents = 0;
    for (i = 0; i < 24; i++) {
        step(&app);
    }
    CHECK(fake.au_bytes >= 6 * DX_RADIO_CHUNK);
    CHECK_INT(dx_radio_current(), 1);
    CHECK_INT(fake.presents, 0);
    CHECK_INT(dx_radio_underruns(), 0);
    /* The track played once ends: the mark and the block go, in the
     * step that saw it end. */
    n = fake_tap(FAKE_DOWN);
    n += fake_tap(FAKE_SELECT);
    steps(&app, n + 1); /* one more step draws the click */
    CHECK(fake_find_text("Playing Once") != NULL);
    for (i = 0; i < 40 && dx_radio_state() != DX_RADIO_OFF; i++) {
        fake_clear_draws();
        step(&app);
    }
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK(fake_find_text("Radio off.") != NULL);
    CHECK(fake_find_text("ON AIR") == NULL);
    CHECK(strstr(fake.log, "deitrix: radio shows Playing Once\n"
                           "deitrix: radio shows Off\n") != NULL);
    CHECK(fake_find_text("TURN: move  TUNER: tune  PUSH: play") != NULL);
}

TEST(station_with_nothing_to_play)
{
    load(SMALL);
    key(DX_UI_DOWN);
    key(DX_UI_DOWN);
    key(DX_UI_DOWN);
    CHECK_INT(key(DX_UI_SELECT), DX_UI_HANDLED | DX_UI_DIRTY);
    CHECK_STR(fake.log, "deitrix: radio row=1\ndeitrix: radio row=2\ndeitrix: radio row=3\n"
                        "deitrix: radio station=4\ndeitrix: radio cannot play\n");
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(dx_content_settings()->last_station, 4);
    draw();
    CHECK_INT(text_y("Station has nothing to play."), 134);
    CHECK_INT(text_y("GONE.PCM missing"), 150);
    CHECK(!has_text("ON AIR"));
    CHECK(inside_body());
    CHECK_STR(last_log(), "deitrix: radio shows Cannot play Gone");
    check_hint("TURN: move  TUNER: tune  PUSH: play");
    /* A file that breaks while it streams says the same. */
    key(DX_UI_UP);
    key(DX_UI_UP);
    key(DX_UI_SELECT);
    CHECK_INT(dx_radio_state(), DX_RADIO_PCM);
    fake.read_fail = 1;
    while (dx_radio_state() == DX_RADIO_PCM && fake.ticks < 10000) {
        unsigned flags = 0;

        fake.ticks += DX_RADIO_POLL_MS;
        dx_service_radio.tick(fake.ticks, &flags);
    }
    fake.read_fail = 0;
    draw();
    CHECK(has_text("Station has nothing to play."));
    CHECK(has_text("HEARTH.PCM did not play"));
    CHECK_STR(last_log(), "deitrix: radio shows Cannot play Hearth");
    /* A start that works clears it. */
    key(DX_UI_UP);
    key(DX_UI_SELECT);
    draw();
    CHECK(has_text("Playing Morning"));
    dx_radio_stop();
}

/* A SELECT with repeats on a station starts it once, and a SELECT with repeats on the
 * station on air stops it once. BACK with repeats does nothing. */
TEST(a_repeat_of_select_starts_and_stops_once)
{
    dx_settings_t *set = dx_content_settings();
    uint32_t changes;
    int i;

    load(SMALL);
    changes = set->changes;
    CHECK_INT(key(DX_UI_SELECT), DX_UI_HANDLED | DX_UI_DIRTY);
    for (i = 0; i < 5; i++) {
        CHECK_INT(send(DX_UI_SELECT, 1), DX_UI_IGNORED);
        CHECK_INT(send(DX_UI_BACK, 1), DX_UI_IGNORED);
    }
    CHECK_INT(dx_radio_current(), 0);
    CHECK_INT(fake.seq_count, 1);
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), 0);
    CHECK_INT(set->changes, changes + 1);
    CHECK(strstr(fake.log, "deitrix: radio station=1\n") == fake.log);
    CHECK(strstr(fake.log + 1, "deitrix: radio station=") == NULL);
    CHECK_STR(last_log(), "deitrix: radio idle");
    fake.log[0] = '\0';
    CHECK_INT(key(DX_UI_SELECT), DX_UI_HANDLED | DX_UI_DIRTY);
    for (i = 0; i < 5; i++) {
        CHECK_INT(send(DX_UI_SELECT, 1), DX_UI_IGNORED);
    }
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(fake.seq_count, 1);
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), 1);
    CHECK(strstr(fake.log, "deitrix: radio off\n") == fake.log);
    CHECK(strstr(fake.log, "station=") == NULL);
}

TEST(page_keys_on_a_station_deny)
{
    dx_app_t app;

    load(SMALL);
    shell_start(&app);
    CHECK_INT(app.tab, TAB_RADIO);
    /* On a station: the screen ignores them, the tab stays, nothing
     * logs, and no setting changes. */
    fake.log[0] = '\0';
    {
        uint32_t changes = dx_content_settings()->changes;
        uint32_t volume = fake.volume;

        CHECK_INT(key(DX_UI_PAGE_NEXT), DX_UI_IGNORED);
        CHECK_INT(key(DX_UI_PAGE_PREV), DX_UI_IGNORED);
        CHECK_INT(dx_content_settings()->changes, changes);
        CHECK_INT(fake.volume, volume);
    }
    CHECK_STR(fake.log, "");
    /* Through the shell each fresh tap plays one deny tone. */
    {
        int tones = fake.tone_count;

        steps(&app, fake_tap(FAKE_PAGE_NEXT));
        CHECK_INT(app.tab, TAB_RADIO);
        CHECK(strstr(fake.log, "tab=") == NULL);
        CHECK_INT(fake.tone_count, tones + 1);
        CHECK_INT(fake.tones[tones][0], 180);
        steps(&app, fake_tap(FAKE_PAGE_PREV));
        CHECK_INT(app.tab, TAB_RADIO);
        CHECK(strstr(fake.log, "tab=") == NULL);
        CHECK_INT(fake.tone_count, tones + 2);
        CHECK_INT(fake.tones[tones + 1][0], 180);
    }
    /* Leaving the tab does not stop the radio. */
    dx_settings_set_station(dx_content_settings(), 2);
    dx_radio_screen_reset();
    {
        int n;

        n = fake_tap(FAKE_SELECT);
        n += fake_tab(&app, 0);
        steps(&app, n);
    }
    CHECK_INT(app.tab, 0);
    CHECK_INT(dx_radio_state(), DX_RADIO_PCM);
    dx_radio_stop();
}

TEST(cursor_starts_at_the_last_station)
{
    load(SMALL);
    dx_settings_set_station(dx_content_settings(), 3);
    dx_radio_screen_reset();
    draw();
    CHECK(strstr(fake.draws, "text 12 60 \"Once\" bg fg s1\n") != NULL);
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF); /* picked, not playing */
    /* A number with no station: the first row. */
    dx_settings_set_station(dx_content_settings(), 6);
    dx_radio_screen_reset();
    draw();
    CHECK(strstr(fake.draws, "text 12 28 \"Morning\" bg fg s1\n") != NULL);
}

TEST(no_file)
{
    dx_settings_t *set = dx_content_settings();
    uint32_t changes;
    int calls, sound, volume;

    load(NULL);
    calls = fake.audio_count;
    changes = set->changes;
    sound = set->ui_sound;
    volume = set->volume;
    draw();
    CHECK(has_text("No stations on the card."));
    CHECK(has_text("RADIO.INI missing"));
    CHECK(has_text("Radio off."));
    CHECK(inside_body());
    /* No control of its own: the shell's hint, and every event ignored. */
    CHECK(radio->hint(radio->st) == NULL);
    fake.log[0] = '\0';
    CHECK_INT(key(DX_UI_UP), DX_UI_IGNORED);
    CHECK_STR(last_log(), "deitrix: radio idle");
    CHECK_INT(key(DX_UI_DOWN), DX_UI_IGNORED);
    CHECK_STR(last_log(), "deitrix: radio idle");
    CHECK_INT(key(DX_UI_SELECT), DX_UI_IGNORED);
    CHECK_STR(last_log(), "deitrix: radio idle");
    CHECK_INT(key(DX_UI_BACK), DX_UI_IGNORED);
    CHECK_STR(fake.log, "deitrix: radio idle\ndeitrix: radio idle\ndeitrix: radio idle\n"
                        "deitrix: radio idle\n");
    fake.log[0] = '\0';
    CHECK_INT(key(DX_UI_PAGE_PREV), DX_UI_IGNORED);
    CHECK_INT(key(DX_UI_PAGE_NEXT), DX_UI_IGNORED);
    CHECK_STR(fake.log, "");
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(fake.audio_count, calls);
    CHECK_INT(set->changes, changes);
    CHECK_INT(set->ui_sound, sound);
    CHECK_INT(set->volume, volume);
}

/* Through the shell with no RADIO.INI: the footer shows the shell's
 * hint, and the body still says why the list is empty. */
TEST(no_stations_shows_the_shell_hint)
{
    dx_app_t app;

    load(NULL);
    shell_start(&app);
    CHECK(fake_find_text("MODE: change tab") != NULL);
    CHECK(fake_find_text("No stations on the card.") != NULL);
    CHECK(fake_find_text("Radio off.") != NULL);
    CHECK(fake_find_text("TURN: move") == NULL);
}

/* On the card of four stations the pointer walks the stations only. */
TEST(the_pointer_covers_stations_only)
{
    dx_app_t app;
    int i;

    load(SMALL);
    for (i = 0; i < 3; i++) {
        CHECK_INT(key(DX_UI_DOWN), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_ROW_MOVED);
    }
    CHECK_STR(last_log(), "deitrix: radio row=3");
    CHECK_INT(key(DX_UI_DOWN), DX_UI_IGNORED);
    CHECK_STR(last_log(), "deitrix: radio end row=3");
    check_hint("TURN: move  TUNER: tune  PUSH: play");
    draw();
    CHECK(!has_text("Volume"));
    CHECK(!has_text("UI sounds"));
    CHECK(strstr(fake.draws, "line ") != NULL);
    CHECK(strstr(strstr(fake.draws, "line ") + 1, "line ") == NULL);
    /* Through the shell: one deny tone for the turn past the last. */
    load(SMALL);
    shell_start(&app);
    dx_settings_set_station(dx_content_settings(), 4);
    dx_radio_screen_reset();
    step(&app);
    fake.tone_count = 0;
    fake.log[0] = '\0';
    steps(&app, fake_tap(FAKE_DOWN) + 1);
    CHECK(strstr(fake.log, "deitrix: radio end row=3\n") != NULL);
    CHECK_INT(deny_tones(), 1);
    CHECK_INT(app.tab, TAB_RADIO);
}

TEST(broken_file_and_no_station)
{
    load("version = 1\n[station.1]\nname = A\nkind = tune\nfile = A.TUN\nbad line\n");
    draw();
    CHECK(has_text("No stations on the card."));
    CHECK(has_text("RADIO.INI line 6"));
    CHECK(inside_body());
    load("version = 1\n");
    draw();
    CHECK(has_text("No stations on the card."));
    CHECK(!has_text("RADIO.INI missing"));
    CHECK(inside_body());
}

/* Six stations with names of 20 wide letters, each a missing file but
 * the first, a tune. */
TEST(limits_stay_inside_the_body)
{
    int n = 0;
    int i;

    n += tfmt(text + n, sizeof(text) - (size_t)n, "version = 1\n");
    for (i = 1; i <= 6; i++) {
        n += tfmt(text + n, sizeof(text) - (size_t)n,
                  "[station.%d]\nname = WWWWWWWWWWWWWWWWWWW%d\nkind = %s\nfile = %s\n", i, i,
                  i == 1 ? "tune" : "pcm", i == 1 ? "MORN.TUN" : "ABCDEFGH.PCM");
    }
    load(text);
    CHECK_INT(dx_content_radio()->count, 6);
    key(DX_UI_SELECT);
    draw();
    CHECK(inside_body());
    CHECK(has_text("WWWWWWWWWWWWWWWWWWW1"));
    CHECK(has_text("ON AIR"));
    CHECK_INT(text_y("WWWWWWWWWWWWWWWWWWW6"), 108);
    CHECK(text_y("WWWWWWWWWWWWWWWWWWW6") + DX_ROW_H <= text_y("Playing WWWWWWWWWWWWWWWWWWW1"));
    for (i = 1; i < 6; i++) {
        key(DX_UI_DOWN);
        key(DX_UI_SELECT);
        draw();
        CHECK(inside_body());
        CHECK(has_text("ABCDEFGH.PCM missing"));
    }
    /* Past the sixth station: ignored. */
    CHECK_INT(key(DX_UI_DOWN), DX_UI_IGNORED);
    CHECK_STR(last_log(), "deitrix: radio end row=5");
    draw();
    CHECK(inside_body());
    CHECK_INT(key(DX_UI_DOWN), DX_UI_IGNORED);
    draw();
    CHECK(inside_body());
    CHECK(strstr(fake.log, "deitrix: radio shows Cannot play WWWWWWWWWWWWWWWWWWW6\n") != NULL);
}

/* Repeats through the shell. RADIO has no nested view: a wheel
 * turn back on a station does nothing. */
TEST(a_wheel_turn_on_a_station_does_nothing)
{
    dx_app_t app;

    load(SMALL);
    shell_start(&app);
    fake.log[0] = '\0';
    held(&app, DX_UI_PAGE_PREV, 12);
    CHECK_INT(app.tab, TAB_RADIO);
    CHECK_STR(fake.log, "");
}

/* ---- The tuner sound ------------------------------------------------------ */

/* SELECT on the RADIO tab as the shell routes it: the screen, then the
 * shell's sound for the result. */
static unsigned select_as_shell(void)
{
    dx_ui_event_t ev = { DX_UI_SELECT, 0, 0 };
    unsigned r = radio->event(radio->st, &ev);

    dx_ui_sound_event(dx_ui_sound_for(&ev, r, 0), r, 0);
    return r;
}

static void load_level(int level)
{
    load(SMALL);
    fake.sysinfo.abi_version = DX_ABI_1_5;
    fake.sysinfo.hw_flags = DX_HW_AUDIO | DX_HW_AUDIO_MID;
    dx_ui_sound_enable(level);
}

/* The sample plays since the last clear: their count, the last one's
 * length in *len. */
static int sample_plays(uint32_t *len)
{
    int i, n = 0;

    for (i = 0; i < fake.audio_count; i++) {
        if (fake.audio[i].op == FAKE_AU_SAMPLE) {
            *len = fake.audio[i].n;
            n++;
        }
    }
    return n;
}

static void clear_sounds(void)
{
    fake.audio_count = 0;
    fake.tone_count = 0;
}

TEST(tuner_on_full_starts_late_and_stops)
{
    unsigned flags = 0;
    uint32_t len = 0, t0;

    load_level(DX_UI_SOUND_FULL);
    clear_sounds();
    t0 = fake.ticks;
    CHECK_INT(select_as_shell(), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_SOUNDED);
    CHECK_STR(fake.log, "deitrix: radio station=1\n");
    /* The tuner and nothing else: no select sound, no station yet. */
    CHECK_INT(sample_plays(&len), 1);
    CHECK_INT(len, DX_SFX_TUNER_LEN);
    CHECK_INT(fake.tone_count, 0);
    CHECK_INT(fake.seq_count, 0);
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNING);
    CHECK_INT(dx_radio_current(), 0);
    check_hint("TURN: move  TUNER: tune  PUSH: stop");
    /* UI sounds stay blocked while it tunes. */
    dx_ui_sound(DX_SND_MOVE);
    CHECK_INT(fake.tone_count, 0);
    /* 99 ms: still tuning. The wake asks for the 100 ms mark. */
    fake.ticks = t0 + 99;
    CHECK_INT(dx_service_radio.tick(fake.ticks, &flags), t0 + 100);
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNING);
    CHECK_INT(fake.seq_count, 0);
    /* 100 ms: the station starts, with no stop before it. */
    fake.ticks = t0 + 100;
    CHECK(dx_service_radio.tick(fake.ticks, &flags) != 0);
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNE);
    CHECK_INT(fake.seq_count, 1);
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), 0);
    CHECK(flags & DX_UI_DIRTY);
    /* SELECT again stops it, and the tuner plays once more. */
    clear_sounds();
    CHECK_INT(select_as_shell(), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_SOUNDED);
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), 1);
    CHECK_INT(sample_plays(&len), 1);
    CHECK_INT(len, DX_SFX_TUNER_LEN);
    CHECK_INT(fake.tone_count, 0);
    dx_ui_sound_enable(DX_UI_SOUND_ON);
}

TEST(tuner_stop_while_tuning)
{
    uint32_t len = 0;

    load_level(DX_UI_SOUND_FULL);
    select_as_shell();
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNING);
    clear_sounds();
    CHECK_INT(select_as_shell(), DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_SOUNDED);
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(dx_radio_current(), -1);
    CHECK_INT(sample_plays(&len), 1);
    CHECK_INT(len, DX_SFX_TUNER_LEN);
    /* Nothing starts later. */
    fake.ticks += 200;
    {
        unsigned flags = 0;

        CHECK_INT(dx_service_radio.tick(fake.ticks, &flags), 0);
    }
    CHECK_INT(fake.seq_count, 0);
    dx_ui_sound_enable(DX_UI_SOUND_ON);
}

TEST(tuner_waits_for_the_sound_to_end)
{
    unsigned flags = 0;
    uint32_t t0;

    load_level(DX_UI_SOUND_FULL);
    t0 = fake.ticks;
    select_as_shell();
    /* At 100 ms the tuner still plays: the station waits for idle. */
    fake.ticks = t0 + 50;
    dx_plat_audio_stop();
    clear_sounds();
    CHECK_INT(dx_plat_play_seq(DX_SOUND_RADIO, (const dx_note_t[]){ { 440, 200 } }, 1), 0);
    fake.ticks = t0 + 100;
    CHECK_INT(dx_service_radio.tick(fake.ticks, &flags), t0 + 100 + DX_RADIO_TUNING_POLL_MS);
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNING);
    /* A status that stays busy: the limit starts the station. */
    fake.ticks = t0 + DX_RADIO_TUNING_MAX_MS;
    CHECK(dx_service_radio.tick(fake.ticks, &flags) != 0);
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNE);
    dx_ui_sound_enable(DX_UI_SOUND_ON);
}

/* The file goes between the tuner and the start: the same line and the
 * same end as a failed immediate start. */
TEST(tuner_failed_delayed_start)
{
    unsigned flags = 0;
    uint32_t t0;

    load_level(DX_UI_SOUND_FULL);
    key(DX_UI_DOWN);
    t0 = fake.ticks;
    select_as_shell();
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNING);
    fake_remove_file("/PIPBOY/DATA/RADIO/HEARTH.PCM");
    fake.log[0] = '\0';
    fake.ticks = t0 + DX_RADIO_TUNING_MAX_MS;
    CHECK_INT(dx_service_radio.tick(fake.ticks, &flags), 0);
    CHECK_STR(fake.log, "deitrix: radio cannot play\n");
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(dx_radio_current(), -1);
    CHECK_INT(dx_radio_failed(), 1);
    CHECK(flags & DX_UI_DIRTY);
    draw();
    CHECK_STR(last_log(), "deitrix: radio shows Cannot play Hearth");
    check_hint("TURN: move  TUNER: tune  PUSH: play");
    /* UI sounds play again. */
    clear_sounds();
    dx_ui_sound(DX_SND_MOVE);
    CHECK(fake.tone_count + fake.audio_count > 0);
    /* The immediate start of the same station ends the same way. */
    load_level(DX_UI_SOUND_ON);
    key(DX_UI_DOWN);
    fake_remove_file("/PIPBOY/DATA/RADIO/HEARTH.PCM");
    fake.log[0] = '\0';
    key(DX_UI_SELECT);
    CHECK_STR(fake.log, "deitrix: radio station=2\ndeitrix: radio cannot play\n");
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(dx_radio_current(), -1);
    CHECK_INT(dx_radio_failed(), 1);
    draw();
    CHECK_STR(last_log(), "deitrix: radio shows Cannot play Hearth");
    dx_ui_sound_enable(DX_UI_SOUND_ON);
}

TEST(station_sounds_on_and_off_keep_today)
{
    uint32_t len = 0;

    /* On: the start plays no UI sound, since the radio blocks it at once.
     * The stop plays the select tone. The station starts at once. */
    load_level(DX_UI_SOUND_ON);
    clear_sounds();
    CHECK_INT(select_as_shell(), DX_UI_HANDLED | DX_UI_DIRTY);
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNE);
    CHECK_INT(sample_plays(&len), 0);
    CHECK_INT(fake.tone_count, 0);
    CHECK_INT(select_as_shell(), DX_UI_HANDLED | DX_UI_DIRTY);
    CHECK_INT(fake.tone_count, 1);
    CHECK_INT(fake.tones[0][0], 1900);
    CHECK_INT(sample_plays(&len), 0);
    /* Off: nothing at all. */
    load_level(DX_UI_SOUND_OFF);
    clear_sounds();
    select_as_shell();
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNE);
    select_as_shell();
    CHECK_INT(fake.tone_count, 0);
    CHECK_INT(sample_plays(&len), 0);
    dx_ui_sound_enable(DX_UI_SOUND_ON);
}

/* ---- The tuner ------------------------------------------------------------ */

static unsigned tune(int dir)
{
    return key(dir < 0 ? DX_UI_TUNE_DOWN : DX_UI_TUNE_UP);
}

/* One tuner event of n detents through the shell. */
static void tuner_input(dx_app_t *app, int32_t n)
{
    dx_event_t ev = { DX_EV_DIAL, DX_DIAL_TUNE, n };

    dx_app_input(app, &ev);
}

/* The radio's tick at `ms` after t0. */
static void tick_at(uint32_t t0, uint32_t ms)
{
    unsigned flags = 0;

    fake.ticks = t0 + ms;
    dx_service_radio.tick(fake.ticks, &flags);
}

TEST(a_tuner_step_moves_and_tunes)
{
    uint32_t len = 0, t0;

    load(SMALL);
    clear_sounds();
    t0 = fake.ticks;
    CHECK_INT(tune(1), DX_UI_HANDLED | DX_UI_DIRTY);
    CHECK_STR(fake.log, "deitrix: radio station=2\n");
    check_hint("TURN: move  TUNER: tune  PUSH: stop");
    CHECK_INT(dx_content_settings()->last_station, 2);
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNING);
    CHECK_INT(dx_radio_current(), 1);
    CHECK_INT(sample_plays(&len), 0);
    CHECK_INT(fake.seq_count, 0);
    tick_at(t0, DX_RADIO_TUNING_MS);
    CHECK_INT(dx_radio_state(), DX_RADIO_PCM);
    CHECK_INT(sample_plays(&len), 1);
    /* One step back: the tune, after one stop of the track. */
    clear_sounds();
    fake.log[0] = '\0';
    t0 = fake.ticks;
    CHECK_INT(tune(-1), DX_UI_HANDLED | DX_UI_DIRTY);
    CHECK_STR(fake.log, "deitrix: radio station=1\n");
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), 1);
    CHECK_INT(fake.seq_count, 0);
    tick_at(t0, DX_RADIO_TUNING_MS);
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNE);
    CHECK_INT(dx_radio_current(), 0);
    CHECK_INT(fake.seq_count, 1);
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), 1);
    dx_radio_stop();
}

TEST(a_tuner_spin_starts_one_station)
{
    dx_app_t app;
    uint32_t len = 0, t0;

    load(SMALL);
    shell_start(&app);
    clear_sounds();
    fake.log[0] = '\0';
    t0 = fake.ticks;
    tuner_input(&app, 2);
    CHECK(strstr(fake.log, "deitrix: radio station=2\ndeitrix: radio station=3\n") != NULL);
    CHECK_INT(sample_plays(&len), 0);
    CHECK_INT(fake.seq_count, 0);
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNING);
    tick_at(t0, DX_RADIO_TUNING_MS - 1);
    CHECK_INT(sample_plays(&len), 0);
    tick_at(t0, DX_RADIO_TUNING_MS);
    CHECK_INT(dx_radio_state(), DX_RADIO_PCM);
    CHECK_INT(dx_radio_current(), 2);
    CHECK_INT(sample_plays(&len), 1);
    CHECK_INT(fake.seq_count, 0);
    dx_radio_stop();
}

TEST(the_tuner_stops_at_both_ends)
{
    dx_app_t app;

    load(SMALL);
    CHECK_INT(tune(-1), DX_UI_IGNORED);
    CHECK_STR(fake.log, "deitrix: radio end row=0\n");
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    /* Through the shell: one deny tone for the fresh step only. */
    load(SMALL);
    shell_start(&app);
    clear_sounds();
    tuner_input(&app, -1);
    CHECK_INT(deny_tones(), 1);
    {
        dx_ui_event_t ev = { DX_UI_TUNE_DOWN, 1, 0 };

        dx_app_route(&app, &ev);
    }
    CHECK_INT(deny_tones(), 1);
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    /* A spin of 8 ends on the last station. */
    fake.log[0] = '\0';
    tuner_input(&app, 8);
    CHECK(strstr(fake.log, "deitrix: radio station=4\n") != NULL);
    CHECK(strstr(fake.log, "deitrix: radio end row=3\n") != NULL);
    CHECK_INT(dx_content_settings()->last_station, 4);
    dx_radio_stop();
}

TEST(a_tuner_step_onto_a_dead_station)
{
    load(SMALL);
    key(DX_UI_DOWN);
    key(DX_UI_DOWN);
    key(DX_UI_SELECT);
    CHECK_INT(dx_radio_state(), DX_RADIO_PCM);
    CHECK_INT(dx_radio_current(), 2);
    clear_sounds();
    fake.log[0] = '\0';
    CHECK_INT(tune(1), DX_UI_HANDLED | DX_UI_DIRTY);
    CHECK_STR(fake.log, "deitrix: radio station=4\ndeitrix: radio cannot play\n");
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), 1);
    CHECK_INT(dx_radio_failed(), 3);
    draw();
    CHECK(has_text("Station has nothing to play."));
    CHECK(has_text("GONE.PCM missing"));
}

TEST(a_tuner_step_onto_the_station_on_air)
{
    load(SMALL);
    key(DX_UI_SELECT);
    CHECK_INT(dx_radio_current(), 0);
    key(DX_UI_DOWN);
    clear_sounds();
    fake.log[0] = '\0';
    CHECK_INT(tune(-1), DX_UI_HANDLED | DX_UI_DIRTY);
    CHECK_STR(fake.log, "deitrix: radio row=0\n");
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), 0);
    CHECK_INT(fake.seq_count, 1); /* the push's start only */
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNE);
    check_hint("TURN: move  TUNER: tune  PUSH: stop");
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: radio off");
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
}

TEST(the_tuner_sound_follows_the_setting)
{
    dx_ui_event_t ev = { DX_UI_TUNE_UP, 0, 0 };
    uint32_t len = 0;
    unsigned r;
    int level;

    load_level(DX_UI_SOUND_FULL);
    clear_sounds();
    r = radio->event(radio->st, &ev);
    dx_ui_sound_event(dx_ui_sound_for(&ev, r, 0), r, 0);
    CHECK_INT(r, DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_SOUNDED);
    CHECK_INT(sample_plays(&len), 1);
    CHECK_INT(len, DX_SFX_TUNER_LEN);
    CHECK_INT(fake.tone_count, 0);
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNING);
    for (level = DX_UI_SOUND_OFF; level <= DX_UI_SOUND_ON; level++) {
        load_level(level);
        clear_sounds();
        r = radio->event(radio->st, &ev);
        dx_ui_sound_event(dx_ui_sound_for(&ev, r, 0), r, 0);
        CHECK_INT(r, DX_UI_HANDLED | DX_UI_DIRTY);
        CHECK_INT(sample_plays(&len), 0);
        CHECK_INT(fake.tone_count, 0);
        CHECK_INT(dx_radio_state(), DX_RADIO_TUNING);
    }
    dx_radio_stop();
    dx_ui_sound_enable(DX_UI_SOUND_ON);
}

TEST(the_tuner_off_radio_denies)
{
    dx_app_t app;
    int tab;

    load(SMALL);
    shell_start(&app);
    for (tab = 0; tab < TAB_RADIO; tab++) {
        dx_app_set_tab(&app, tab);
        dx_app_step(&app);
        clear_sounds();
        tuner_input(&app, 1);
        CHECK_INT(app.tab, tab);
        CHECK_INT(fake.tone_count, 1);
        CHECK_INT(deny_tones(), 1);
    }
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    /* A station on air stays as it is. */
    dx_app_set_tab(&app, TAB_RADIO);
    key(DX_UI_SELECT);
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNE);
    dx_app_set_tab(&app, 0);
    tuner_input(&app, 1);
    tuner_input(&app, -2);
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNE);
    CHECK_INT(dx_radio_current(), 0);
    dx_radio_stop();
}

TEST(the_tuner_with_no_stations)
{
    load(NULL);
    CHECK_INT(tune(1), DX_UI_IGNORED);
    CHECK_INT(tune(-1), DX_UI_IGNORED);
    CHECK_STR(last_log(), "deitrix: radio idle");
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
}

/* ---- An audio item ------------------------------------------------------ */

/* Plays `file`, an audio item of six seconds on the boot card. */
static void play_item(const char *file, const char *title)
{
    int i;

    fake_add_item(file, DX_HOLO_AUDIO, title, 0, DX_RATE_LO, 0, 48000);
    for (i = 0; i < fake.holo_count; i++) {
        if (strcmp(fake.holos[i].file, file) == 0) {
            CHECK_INT(dx_voice_play(&fake.holos[i]), 0);
        }
    }
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
}

TEST(an_item_shows_as_playing_tape)
{
    const fake_text_t *f;

    load(SMALL);
    draw();
    play_item("VOICE.HTP", "Field recording");
    draw();
    f = fake_find_text("Playing tape");
    CHECK(f != NULL && f->y == 134 && f->fg == fake.theme.fg);
    f = fake_find_text("Field recording");
    CHECK(f != NULL && f->y == 150 && f->fg == fake.theme.dim);
    CHECK(!has_text("ON AIR"));
    CHECK(!has_text("Radio off."));
    CHECK(inside_body());
    CHECK(strstr(fake.log, "deitrix: radio shows Playing tape VOICE.HTP\n") != NULL);
    check_hint("TURN: move  TUNER: tune  PUSH: play");
    dx_voice_pause();
    draw();
    CHECK(has_text("Radio off."));
    CHECK_STR(last_log(), "deitrix: radio shows Off");
    dx_voice_stop();
}

TEST(a_long_title_shows_cut)
{
    static const char title[] =
        "A field recording with a title that runs on past the row's end.";
    int i;

    CHECK_INT((int)strlen(title), 63);
    load(SMALL);
    play_item("LONG.HTP", title);
    draw();
    CHECK(has_text("Playing tape"));
    for (i = 0; i < fake.text_count; i++) {
        if (fake.texts[i].y == 150) {
            CHECK((int)strlen(fake.texts[i].text) <= 38);
        }
    }
    CHECK(inside_body());
    dx_voice_stop();
}

TEST(a_push_on_a_station_pauses_the_item)
{
    const char *pause, *station;

    load(SMALL);
    draw();
    play_item("VOICE.HTP", "Field recording");
    fake.log[0] = '\0';
    CHECK_INT(key(DX_UI_SELECT), DX_UI_HANDLED | DX_UI_DIRTY);
    pause = strstr(fake.log, "deitrix: item pause VOICE.HTP");
    station = strstr(fake.log, "deitrix: radio station=1\n");
    /* The station's line goes out first, then dx_radio_stop pauses. */
    CHECK(pause != NULL && station != NULL && station < pause);
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNE);
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    dx_radio_stop();
}

TEST(the_tuner_pauses_the_item)
{
    const char *pause, *station;
    uint32_t t0;

    load(SMALL);
    draw();
    play_item("VOICE.HTP", "Field recording");
    fake.log[0] = '\0';
    t0 = fake.ticks;
    CHECK_INT(tune(1), DX_UI_HANDLED | DX_UI_DIRTY);
    pause = strstr(fake.log, "deitrix: item pause VOICE.HTP");
    station = strstr(fake.log, "deitrix: radio station=2\n");
    /* The station's line goes out first, then dx_radio_stop pauses. */
    CHECK(pause != NULL && station != NULL && station < pause);
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNING);
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    tick_at(t0, DX_RADIO_TUNING_MS);
    CHECK_INT(dx_radio_state(), DX_RADIO_PCM);
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    dx_radio_stop();
}

TEST(another_item_logs_again)
{
    load(SMALL);
    draw();
    play_item("A.HTP", "Alpha");
    draw();
    CHECK(strstr(fake.log, "deitrix: radio shows Playing tape A.HTP\n") != NULL);
    play_item("B.HTP", "Bravo");
    draw();
    CHECK_STR(last_log(), "deitrix: radio shows Playing tape B.HTP");
    CHECK(has_text("Bravo"));
    dx_voice_stop();
}
