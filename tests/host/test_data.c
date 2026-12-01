/* The DATA tab: NOTES, TAPES and CLOCK through the app shell and the fake. */
#include "rc_test.h"
#include "tfmt.h"

#include <string.h>

#include "app.h"
#include "content.h"
#include "fake_platform.h"
#include "model/data_time.h"
#include "screens/data_view.h"
#include "screens/screens.h"
#include "services/services.h"
#include "services/sfx_table.h"
#include "ui/frame.h"
#include "ui/text.h"

#define CHECK_INT(a, b) CHECK_EQ((int64_t)(a), (int64_t)(b))
#define NOTES_DIR "/PIPBOY/DATA/NOTES/"
#define DATA_TAB 2

static dx_app_t app;

/* Boots the shell on DATA with whatever the card holds. */
static void boot(void)
{
    dx_content_load();
    dx_data_reset();
    CHECK_INT(dx_app_init(&app, dx_rom_screens, dx_rom_screen_count), 0);
    dx_app_set_tab(&app, DATA_TAB);
    fake.log[0] = '\0';
    dx_app_step(&app);
}

static const char *last_log(void);
static const char *last_list(void);

static void key_ev(int type, int repeat)
{
    dx_ui_event_t ev = { type, repeat, 0 };

    /* Long walks: keep only the last line of the screen's log. */
    if (strlen(fake.log) > FAKE_LOG_SIZE / 2) {
        char keep[256];

        tfmt(keep, sizeof(keep), "%s", last_log());
        tfmt(fake.log, sizeof(fake.log), "%s\n", keep);
    }

    fake_clear_draws();
    dx_app_route(&app, &ev);
    dx_app_step(&app);
}

static void key(int type)
{
    key_ev(type, 0);
}

/* Moves the mode selector to tab `n`, then runs a step. */
static void tab(int n)
{
    dx_ui_event_t ev = { DX_UI_MODE, 0, n };

    fake.mode = n;
    fake_clear_draws();
    dx_app_route(&app, &ev);
    dx_app_step(&app);
}

static void draw_body(void)
{
    dx_ctx_t c = fake_ctx();

    fake_clear_draws();
    dx_screen_data.draw(NULL, &c, dx_frame_body());
}

static int body_inside(void)
{
    return fake_points_inside(dx_frame_body());
}

static const char *hint(void)
{
    return dx_screen_data.hint(NULL);
}

static void add_note(const char *file, const char *text)
{
    char path[FAKE_PATH_MAX];

    tfmt(path, sizeof(path), NOTES_DIR "%s", file);
    fake_add_copy(path, text, (uint32_t)strlen(text));
}

/* The last "deitrix: data" line of the log, without its newline, or "". */
static const char *last_log(void)
{
    static char line[256];
    const char *p = fake.log, *last = NULL, *end;

    while ((p = strstr(p, "deitrix: data ")) != NULL) {
        if (p == fake.log || p[-1] == '\n') {
            last = p;
        }
        p++;
    }
    if (last == NULL) {
        return "";
    }
    end = strchr(last, '\n');
    tfmt(line, sizeof(line), "%.*s", (int)(end != NULL ? end - last : (long)strlen(last)), last);
    return line;
}

/* ---- NOTES -------------------------------------------------------------- */

TEST(notes_none)
{
    fake_reset();
    boot();
    CHECK_INT(app.tab, DATA_TAB);
    CHECK_STR(last_log(), "deitrix: data notes sel=0 top=0 count=0");
    draw_body();
    CHECK(fake_find_text("No notes on the card.") != NULL);
    CHECK(body_inside());
    CHECK_STR(hint(), "WHEEL: page");
    /* SELECT, UP, DOWN and Back do nothing. */
    fake.log[0] = '\0';
    key(DX_UI_SELECT);
    key(DX_UI_DOWN);
    key(DX_UI_UP);
    key(DX_UI_BACK);
    CHECK_STR(fake.log, "");
    CHECK_INT(app.tab, DATA_TAB);
    /* PAGE_PREV at the first sub-tab lands on the last: SETTINGS. */
    key(DX_UI_PAGE_PREV);
    CHECK_INT(app.tab, DATA_TAB);
    CHECK_STR(last_log(), "deitrix: data settings sel=0 count=2");
}

TEST(notes_folder_error)
{
    fake_reset();
    add_note("A.TXT", "Title\nBody\n");
    fake.read_fail = 1;
    boot();
    fake.read_fail = 0;
    draw_body();
    CHECK(fake_find_text("The notes were not read.") != NULL);
    CHECK(fake_find_text("No notes on the card.") == NULL);
    CHECK(fake_find_text("NOTES read error") != NULL);
    CHECK_STR(hint(), "WHEEL: page");
    CHECK(body_inside());
}

TEST(notes_one_open_and_back)
{
    const fake_text_t *t;

    fake_reset();
    add_note("ONLY.TXT", "A single note\nFirst line of the body.\nSecond line.\n");
    boot();
    CHECK_STR(hint(), "TURN: move  PUSH: open");
    draw_body();
    t = fake_find_text("A single note");
    CHECK(t != NULL && t->y == 42 + 6 && t->bg == fake.theme.fg);
    /* DOWN at the only row: the list stays. */
    fake.log[0] = '\0';
    key(DX_UI_DOWN);
    CHECK_STR(fake.log, "");
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data note ONLY.TXT top=0 lines=2");
    CHECK_STR(hint(), "HOLD: list");
    draw_body();
    t = fake_find_text("A single note");
    CHECK(t != NULL && t->x == 4 && t->y == 42 + 4 && t->bg == DX_COLOR_NONE);
    t = fake_find_text("First line of the body.");
    CHECK(t != NULL && t->x == 4 && t->y == 42 + 26);
    CHECK(fake_find_text("Second line.") != NULL);
    CHECK(body_inside());
    /* In the note: UP, DOWN and SELECT do not leave it or the tab. */
    key(DX_UI_DOWN);
    key(DX_UI_UP);
    key(DX_UI_SELECT);
    CHECK_INT(app.tab, DATA_TAB);
    CHECK_STR(last_log(), "deitrix: data note ONLY.TXT top=0 lines=2");
    /* PAGE_PREV closes the note and pages back to SETTINGS; PAGE_NEXT shows the list. */
    key(DX_UI_PAGE_PREV);
    CHECK_INT(app.tab, DATA_TAB);
    CHECK_STR(last_log(), "deitrix: data settings sel=0 count=2");
    key(DX_UI_PAGE_NEXT);
    CHECK_STR(last_log(), "deitrix: data notes sel=0 top=0 count=1");
    /* So does Back. */
    key(DX_UI_SELECT);
    key(DX_UI_BACK);
    CHECK_STR(last_log(), "deitrix: data notes sel=0 top=0 count=1");
}

static void add_32(void)
{
    char file[16], text[64];
    int i;

    for (i = 0; i < 32; i++) {
        tfmt(file, sizeof(file), "N%02d.TXT", i);
        tfmt(text, sizeof(text), "%s %02d%s\nBody %d\n", i == 31 ? "Thirty chars note title" : "Note", i,
             i == 31 ? "xxxxx" : "", i);
        add_note(file, text);
    }
}

TEST(notes_32_scroll_and_back_keeps_the_selection)
{
    int i;

    fake_reset();
    add_32();
    boot();
    CHECK_STR(last_log(), "deitrix: data notes sel=0 top=0 count=32");
    draw_body();
    CHECK(body_inside());
    /* Ten rows fit under the sub-tabs. */
    CHECK(fake_find_text("Note 09") != NULL);
    CHECK(fake_find_text("Note 10") == NULL);
    for (i = 1; i < 32; i++) {
        key(DX_UI_DOWN);
    }
    CHECK_STR(last_log(), "deitrix: data notes sel=31 top=22 count=32");
    draw_body();
    CHECK(body_inside());
    CHECK(fake_find_text("Thirty chars note title 31xxxxx") == NULL);
    /* The title is cut at 30 characters by the model. */
    CHECK(fake_find_text("Thirty chars note title 31xxxx") != NULL);
    key(DX_UI_DOWN);
    CHECK_STR(last_log(), "deitrix: data notes sel=31 top=22 count=32");
    key(DX_UI_UP);
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data note N30.TXT top=0 lines=1");
    key(DX_UI_BACK);
    CHECK_STR(last_log(), "deitrix: data notes sel=30 top=22 count=32");
    /* A tab change keeps the selection and closes the note. */
    key(DX_UI_SELECT);
    tab(DATA_TAB + 1);
    CHECK_INT(app.tab, DATA_TAB + 1);
    dx_app_set_tab(&app, DATA_TAB);
    dx_app_step(&app);
    CHECK_STR(last_log(), "deitrix: data notes sel=30 top=22 count=32");
}

/* A body of `lines` wrapped lines of 38 characters. */
static void long_note(const char *file, int lines)
{
    static char text[DX_NOTE_FILE_MAX + 1];
    int n, i;

    n = tfmt(text, sizeof(text), "Long note\n");
    for (i = 0; i < lines && n + 39 < (int)sizeof(text); i++) {
        memset(text + n, 'a' + i % 26, 38);
        text[n + 38] = '\n';
        n += 39;
    }
    text[n] = '\0';
    add_note(file, text);
}

TEST(note_scrolls_and_is_cut)
{
    int i;

    fake_reset();
    /* 4096 bytes: 10 + 104 lines of 39 = 4066; fits the 128 lines. */
    long_note("A.TXT", 104);
    /* 128 short lines and more: over the wrapped-line limit. */
    {
        static char text[DX_NOTE_FILE_MAX];
        int n = tfmt(text, sizeof(text), "Many lines\n");

        for (i = 0; i < 140; i++) {
            n += tfmt(text + n, sizeof(text) - (size_t)n, "%d\n", i);
        }
        add_note("B.TXT", text);
    }
    boot();
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data note A.TXT top=0 lines=104");
    CHECK_STR(hint(), "TURN: scroll  HOLD: list");
    draw_body();
    CHECK(body_inside());
    for (i = 0; i < 200; i++) {
        key_ev(DX_UI_DOWN, 1);
    }
    CHECK_STR(last_log(), "deitrix: data note A.TXT top=95 lines=104");
    draw_body();
    CHECK(body_inside());
    key(DX_UI_BACK);
    key(DX_UI_DOWN);
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data note B.TXT top=0 lines=128 cut");
    for (i = 0; i < 200; i++) {
        key_ev(DX_UI_DOWN, 1);
    }
    draw_body();
    CHECK(fake_find_text(DX_TEXT_CUT_MARK) != NULL);
    CHECK(body_inside());
}

TEST(note_read_error)
{
    fake_reset();
    add_note("A.TXT", "Gone soon\nBody\n");
    boot();
    fake_remove_file(NOTES_DIR "A.TXT");
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data note A.TXT error top=0 lines=0");
    draw_body();
    CHECK(fake_find_text("Gone soon") != NULL);
    CHECK(fake_find_text("The note could not be read.") != NULL);
    CHECK(body_inside());
    key(DX_UI_BACK);
    CHECK_STR(last_log(), "deitrix: data notes sel=0 top=0 count=1");
}

TEST(notes_body_draw_list)
{
    fake_reset();
    add_note("A.TXT", "Walk\nCool morning.\n");
    boot();
    key(DX_UI_SELECT);
    draw_body();
    CHECK(strstr(fake.draws, "text 4 23 \"NOTES\" fg none s1\n") != NULL);
    CHECK(strstr(fake.draws, "text 4 46 \"Walk\" fg none s1\n"
                             "line 4 64 315 64 faint\n"
                             "text 4 68 \"Cool morning.\" fg none s1\n") != NULL);
    /* RADIO, two detents on, shows nothing on air and no failure. */
    fake.log[0] = '\0';
    tab(DATA_TAB + 2);
    CHECK_INT(app.tab, DATA_TAB + 2);
    CHECK(strstr(fake.log, "radio shows Cannot play") == NULL);
    {
        dx_ctx_t c = fake_ctx();

        fake_clear_draws();
        dx_screen_radio.draw(NULL, &c, dx_frame_body());
        CHECK(fake_find_text("Radio off.") != NULL);
        CHECK(fake_find_text("Station has nothing to play.") == NULL);
    }
}

/* ---- SETTINGS ----------------------------------------------------------- */

/* Boots DATA on SETTINGS, one detent back from NOTES, on ABI `abi`. */
static void boot_settings(uint32_t abi)
{
    fake_reset();
    /* The settings of this program start as zero bytes. */
    dx_content_settings()->tape_autorun = 1;
    fake.sysinfo.abi_version = abi;
    boot();
    key(DX_UI_PAGE_PREV);
}

TEST(settings_list)
{
    boot_settings(DX_ABI_1_6);
    CHECK_STR(last_log(), "deitrix: data settings sel=0 count=2");
    draw_body();
    CHECK(strstr(fake.draws, "text 4 23 \"NOTES\" dim none s1\n"
                             "text 60 23 \"TAPES\" dim none s1\n"
                             "text 116 23 \"CLOCK\" dim none s1\n"
                             "text 172 23 \"SETTINGS\" fg none s1\n"
                             "rect 172 39 64 2 fg fill\n"
                             "line 0 41 319 41 faint\n"
                             "rect 0 48 320 16 fg fill\n"
                             "text 12 48 \"Audio\" bg fg s1\n") != NULL);
    CHECK(body_inside());
    CHECK_STR(hint(), "TURN: move  PUSH: open");
    /* A turn back and the long push do nothing on row 0. */
    fake.log[0] = '\0';
    key(DX_UI_UP);
    key(DX_UI_BACK);
    CHECK_STR(fake.log, "");
    /* A push opens the page; a further detent leaves it as it is. */
    key(DX_UI_SELECT);
    CHECK(dx_data_audio_is_open());
    key_ev(DX_UI_SELECT, 1);
    CHECK(dx_data_audio_is_open());
    CHECK(!dx_data_audio_adjusting());
    CHECK_INT(app.tab, DATA_TAB);
    /* No level calls: the row is the same and the push opens the page. */
    boot_settings(0);
    CHECK_STR(hint(), "TURN: move  PUSH: open");
    draw_body();
    CHECK(strstr(fake.draws, "rect 0 48 320 16 fg fill\ntext 12 48 \"Audio\" bg fg s1\n") != NULL);
    CHECK(strstr(fake.draws, " dim fill") == NULL);
    key(DX_UI_SELECT);
    CHECK(dx_data_audio_is_open());
    CHECK_INT(fake.level_calls, 0);
}

TEST(settings_tape_autorun_row)
{
    uint32_t changes;

    boot_settings(DX_ABI_1_6);
    key(DX_UI_DOWN);
    CHECK_STR(last_log(), "deitrix: data settings sel=1 count=2");
    CHECK_STR(hint(), "TURN: move  PUSH: change");
    draw_body();
    CHECK(strstr(fake.draws, "text 12 48 \"Audio\" fg none s1\n"
                             "rect 0 64 320 16 fg fill\n"
                             "text 300 64 \"On\" bg fg s1\n"
                             "text 12 64 \"Tape autorun\" bg fg s1\n") != NULL);
    CHECK(body_inside());
    /* A push steps the setting and counts a change. */
    changes = dx_content_settings()->changes;
    fake.log[0] = '\0';
    key(DX_UI_SELECT);
    CHECK(strstr(fake.log, "deitrix: settings autorun=off\n") != NULL);
    CHECK_INT(dx_content_settings()->tape_autorun, 0);
    CHECK_INT(dx_content_settings()->changes, changes + 1);
    CHECK(!dx_data_audio_is_open());
    draw_body();
    CHECK(strstr(fake.draws, "text 292 64 \"Off\" bg fg s1\n") != NULL);
    /* A further detent of the push changes nothing. */
    key_ev(DX_UI_SELECT, 1);
    CHECK_INT(dx_content_settings()->tape_autorun, 0);
    CHECK_INT(dx_content_settings()->changes, changes + 1);
    fake.log[0] = '\0';
    key(DX_UI_SELECT);
    CHECK(strstr(fake.log, "deitrix: settings autorun=on\n") != NULL);
    CHECK_INT(dx_content_settings()->tape_autorun, 1);
    CHECK(!dx_data_audio_is_open());
    /* A step down on the last row does nothing. */
    fake.log[0] = '\0';
    key(DX_UI_DOWN);
    CHECK_STR(fake.log, "");
    CHECK_STR(hint(), "TURN: move  PUSH: change");
}

/* ---- TAPES -------------------------------------------------------------- */

static const dx_service_t *const services[] = { &dx_service_radio, &dx_service_autosave };

/* The sample card, the services, then DATA on TAPES. */
static void boot_tapes(void)
{
    CHECK(fake_load_tree("content", "") > 0);
    boot();
    dx_radio_attach(dx_content_radio());
    dx_autosave_attach(dx_content_settings(), dx_content_items());
    CHECK_INT(dx_app_start_services(&app, services, 2), 0);
    key(DX_UI_PAGE_NEXT);
}

static uint8_t icon[DX_HOLO_ICON_SIZE];

TEST(tapes_none_and_list_error)
{
    fake_reset();
    boot_tapes();
    CHECK_INT(fake.holo_lists, 1);
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=0 | ");
    CHECK_STR(hint(), "WHEEL: page");
    draw_body();
    CHECK(fake_find_text("No holotapes on the card.") != NULL);
    CHECK(body_inside());
    key(DX_UI_SELECT);
    key(DX_UI_DOWN);
    CHECK_INT(fake.launch_count, 0);
    /* A listing error: a plain message. */
    fake.holo_list_rc = DX_EIO;
    key(DX_UI_PAGE_PREV);
    key(DX_UI_PAGE_NEXT);
    CHECK_INT(fake.holo_lists, 2);
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=-5 | ");
    draw_body();
    CHECK(fake_find_text("The holotapes could not be read.") != NULL);
    CHECK(body_inside());
}

TEST(tapes_list_kinds_titles_and_icon)
{
    const fake_text_t *t;
    int i;

    fake_reset();
    for (i = 0; i < DX_HOLO_ICON_SIZE; i++) {
        icon[i] = (uint8_t)(i % 4 == 0 ? 0x80 : 0);
    }
    fake_add_holo("BEACON.HTP", DX_HOLO_GAME, "Beacon sample tape", icon);
    fake_add_holo("NOTITLE.HTP", DX_HOLO_UTILITY, "", NULL);
    fake_add_holo("RECORDS.HTP", DX_HOLO_DATA, "Old records", NULL);
    fake_add_holo("VOICE.HTP", DX_HOLO_AUDIO, "Field recording", NULL);
    fake_add_holo("NOTE.HTP", DX_HOLO_TEXT, "A note", NULL);
    fake_add_holo("TAPE.HTP", DX_HOLO_LABEL, "Field journal", NULL);
    fake_add_holo("ODD.HTP", 7,
                  "A title as long as the kernel allows: sixty-three characters!!", NULL);
    boot_tapes();
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=5 | ");
    CHECK_STR(hint(), "TURN: move  PUSH: run tape");
    draw_body();
    CHECK(body_inside());
    t = fake_find_text("Beacon sample tape");
    CHECK(t != NULL && t->bg == fake.theme.fg && t->y == 42 + 6);
    CHECK(fake_find_text("NOTITLE.HTP") != NULL);
    CHECK(fake_find_text("Field recording") != NULL);
    CHECK(fake_find_text("A note") != NULL);
    /* Program data and the label of a tape have no row. */
    CHECK(fake_find_text("Old records") == NULL);
    CHECK(fake_find_text("Field journal") == NULL);
    CHECK(fake_find_text("GAME") != NULL);
    CHECK(fake_find_text("UTIL") != NULL);
    CHECK(fake_find_text("AUDIO") != NULL);
    CHECK(fake_find_text("TEXT") != NULL);
    CHECK(fake_find_text("?") != NULL);
    CHECK(fake_find_text("DATA") == NULL && strstr(fake.draws, "\"DATA\"") == NULL);
    /* The kind sits left of the icon column. */
    CHECK_INT(fake_find_text("UTIL")->x + 4 * 8, 320 - 40 - 4);
    t = fake_find_text("AUDIO");
    CHECK(t != NULL && t->x + 5 * 8 == 320 - 40 - 4);
    /* The icon of the selected tape at the top right. */
    CHECK(strstr(fake.draws, "blit1 284 48 32 32 stride 4 fg none") != NULL);
    key(DX_UI_DOWN);
    draw_body();
    CHECK(strstr(fake.draws, "blit1") == NULL);
    CHECK(body_inside());
}

/* Items of the hidden kinds leave no row and no gap. */
TEST(tapes_hidden_kinds_leave_no_row)
{
    fake_reset();
    fake_add_holo("RECORDS.HTP", DX_HOLO_DATA, "Old records", NULL);
    fake_add_holo("TAPE.HTP", DX_HOLO_LABEL, "Field journal", NULL);
    boot_tapes();
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=0 | ");
    CHECK_STR(hint(), "WHEEL: page");
    draw_body();
    CHECK(fake_find_text("No holotapes on the card.") != NULL);
    CHECK(body_inside());
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 0);
    /* A hidden item between two programs. */
    fake.holo_count = 0;
    fake_add_holo("A.HTP", DX_HOLO_GAME, "A", NULL);
    fake_add_holo("D.HTP", DX_HOLO_DATA, "D", NULL);
    fake_add_holo("B.HTP", DX_HOLO_GAME, "B", NULL);
    key(DX_UI_PAGE_PREV);
    key(DX_UI_PAGE_NEXT);
    CHECK_STR(last_list(), "deitrix: tapes list n=2 A.HTP B.HTP");
    key(DX_UI_DOWN);
    CHECK_STR(last_log(), "deitrix: data tapes sel=1 top=0 count=2 | ");
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 1);
    CHECK_STR(fake.launch_file, "B.HTP");
}

TEST(tapes_launch_order_and_results)
{
    static const struct {
        int32_t rc;
        const char *line;
    } table[] = {
        { 0, "Tape ended, status 0." },
        { 255, "Tape ended, status 255." },
        { DX_EFAULT, "Tape was stopped by the system." },
        { DX_ENOEXEC, "Not a holotape." },
        { DX_EIO, "Card error." },
        { DX_ENOENT, "Tape not found." },
        { DX_EPERM, "The tape could not start." },
        { DX_ECANCELED, "Tape ended by the mode selector." },
    };
    char want[128];
    size_t i;

    fake_reset();
    fake_add_holo("BEACON.HTP", DX_HOLO_GAME, "Beacon", NULL);
    fake_add_holo("TOOL.HTP", DX_HOLO_UTILITY, "Tool", NULL);
    boot_tapes();
    key(DX_UI_DOWN);
    for (i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
        int lists = fake.holo_lists;

        /* The radio plays and a change waits for the autosave. */
        CHECK_INT(dx_radio_play(0, fake.ticks), 0);
        CHECK_INT(dx_radio_state(), DX_RADIO_TUNE);
        CHECK(dx_items_toggle_marked(dx_content_items(), 0));
        fake.launch_rc = table[i].rc;
        fake.launch_draw_ms = 5000;
        fake.log[0] = '\0';
        {
            int writes = fake.save_writes;
            int stops = fake_audio_ops(FAKE_AU_STOP);

            key(DX_UI_SELECT);
            CHECK_INT(fake.launch_count, (int)i + 1);
            CHECK_STR(fake.launch_file, "TOOL.HTP");
            CHECK_STR(fake.launch_args, "");
            /* The radio stopped and the save was written before the call. */
            CHECK_INT(fake.launch_stops_at, stops + 1);
            CHECK_INT(fake.launch_writes_at, writes + 1);
            CHECK(!dx_autosave_pending());
        }
        /* After it: the radio stays off, the list was read again. */
        CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
        CHECK_INT(dx_radio_current(), -1);
        /* A stop for a launch is not a failure. */
        CHECK_INT(dx_radio_failed(), -1);
        CHECK_INT(fake.holo_lists, lists + 1);
        /* The save line, then the launch and its result. */
        tfmt(want, sizeof(want),
             "deitrix: save INV.SAV ok\ndeitrix: data launch TOOL.HTP\n"
             "deitrix: data tape rc=%d\n", (int)table[i].rc);
        CHECK(strncmp(fake.log, want, strlen(want)) == 0);
        tfmt(want, sizeof(want), "deitrix: data tapes sel=1 top=0 count=2 | %s", table[i].line);
        CHECK_STR(last_log(), want);
        /* The whole frame was drawn again. */
        CHECK_INT(fake.clears, 1);
        CHECK_INT(fake.presents, 1);
        draw_body();
        CHECK(fake_find_text(table[i].line) != NULL);
        CHECK(body_inside());
        /* No tone was blocked by a radio that thinks it plays. */
        CHECK_INT(app.tab, DATA_TAB);
    }
    /* The line goes when the selection moves. */
    key(DX_UI_UP);
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=2 | ");
    /* And when the sub-tab is left. */
    fake.launch_rc = DX_EPERM;
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=2 | The tape could not start.");
    key(DX_UI_PAGE_NEXT);
    key(DX_UI_PAGE_PREV);
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=2 | ");
    /* And when the tab is left. */
    key(DX_UI_SELECT);
    tab(DATA_TAB + 1);
    dx_app_set_tab(&app, DATA_TAB);
    dx_app_step(&app);
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=2 | ");
}

/* A failed save write stops the first SELECT and keeps the radio on.
 * A second fresh press runs the tape anyway. */
TEST(tapes_failed_save_asks_for_a_second_press)
{
    const char *line = "Save failed. Push again runs it.";
    int stops;

    CHECK_INT((int)strlen(line), 32);
    fake_reset();
    fake_add_holo("BEACON.HTP", DX_HOLO_GAME, "Beacon", NULL);
    fake_add_holo("TOOL.HTP", DX_HOLO_UTILITY, "Tool", NULL);
    boot_tapes();
    CHECK_INT(dx_radio_play(0, fake.ticks), 0);
    CHECK(dx_items_toggle_marked(dx_content_items(), 0));
    fake.save_fail = 100;
    stops = fake_audio_ops(FAKE_AU_STOP);
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 0);
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNE);
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), stops);
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=2 | Save failed. Push again runs it.");
    draw_body();
    CHECK(fake_find_text(line) != NULL);
    CHECK_STR(hint(), "TURN: move  PUSH: run tape");
    CHECK(body_inside());
    /* A repeat is not the second push. */
    key_ev(DX_UI_SELECT, 1);
    CHECK_INT(fake.launch_count, 0);
    /* Moving the selection drops the line and the confirmation. */
    key(DX_UI_DOWN);
    CHECK_STR(last_log(), "deitrix: data tapes sel=1 top=0 count=2 | ");
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 0);
    CHECK_STR(last_log(), "deitrix: data tapes sel=1 top=0 count=2 | Save failed. Push again runs it.");
    /* The second fresh press runs it, though the save fails again. */
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 1);
    CHECK_STR(fake.launch_file, "TOOL.HTP");
    CHECK_INT(fake.launch_stops_at, stops + 1);
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    /* A save that works runs the tape at once. */
    fake.save_fail = 0;
    key(DX_UI_UP);
    CHECK(dx_items_toggle_marked(dx_content_items(), 0));
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 2);
    CHECK_STR(fake.launch_file, "BEACON.HTP");
    CHECK(!dx_autosave_pending());
    /* Leaving the sub-tab drops the confirmation. */
    CHECK(dx_items_toggle_marked(dx_content_items(), 0));
    fake.save_fail = 100;
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 2);
    key(DX_UI_PAGE_NEXT);
    key(DX_UI_PAGE_PREV);
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=2 | ");
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 2);
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 3);
    /* Nothing pending runs the tape at once, even with a bad card. */
    fake.save_fail = 0;
    CHECK(dx_items_toggle_marked(dx_content_items(), 0));
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 4);
    fake.save_fail = 100;
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 5);
    fake.save_fail = 0;
}

/* After the autosave gave up, the change is still not on the card: the
 * first SELECT refuses and the second runs the tape. */
TEST(tapes_save_gave_up_asks_for_a_second_press)
{
    int i;

    fake_reset();
    fake_add_holo("BEACON.HTP", DX_HOLO_GAME, "Beacon", NULL);
    boot_tapes();
    fake.save_fail = 1000000;
    CHECK(dx_items_toggle_marked(dx_content_items(), 0));
    key(DX_UI_UP); /* any key wakes the services, as INV's mark key does */
    fake.log[0] = '\0';
    for (i = 0; i < 60; i++) {
        fake.ticks += 1000;
        dx_app_step(&app);
    }
    CHECK(strstr(fake.log, "deitrix: save gave up\n") != NULL);
    CHECK(!dx_autosave_pending());
    CHECK(dx_autosave_unsaved());
    CHECK_INT(fake.launch_count, 0);
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 0);
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=1 | Save failed. Push again runs it.");
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 1);
    CHECK_STR(fake.launch_file, "BEACON.HTP");
    CHECK(dx_autosave_unsaved());
    fake.save_fail = 0;
}

/* The unsaved mark around a launch. The launch flushes first: when the
 * write works, the mark is off on the return. When it fails, the mark
 * stays on after the tape, since the changes are still not on the card. */
TEST(tapes_launch_and_the_unsaved_mark)
{
    int i;

    fake_reset();
    fake_add_holo("BEACON.HTP", DX_HOLO_GAME, "Beacon", NULL);
    boot_tapes();
    fake.save_fail = 1000000;
    CHECK(dx_items_toggle_marked(dx_content_items(), 0));
    key(DX_UI_UP);
    for (i = 0; i < 20 && !dx_autosave_marked(); i++) {
        fake.ticks += 1000;
        dx_app_step(&app);
    }
    CHECK_INT(dx_autosave_marked(), 1);
    /* A failed flush: the second press runs the tape, the mark stays. */
    key(DX_UI_SELECT);
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 1);
    CHECK_INT(dx_autosave_marked(), 1);
    /* The card heals: the flush before the next launch saves, and the
     * screen after the tape shows no mark. */
    fake.save_fail = 0;
    fake.log[0] = '\0';
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 2);
    CHECK_INT(dx_autosave_unsaved(), 0);
    CHECK_INT(dx_autosave_marked(), 0);
    CHECK(strstr(fake.log, "deitrix: unsaved mark off\n") != NULL);
    /* A healthy card never shows it around a launch. */
    fake.log[0] = '\0';
    CHECK(dx_items_toggle_marked(dx_content_items(), 0));
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 3);
    CHECK_INT(dx_autosave_marked(), 0);
    CHECK(strstr(fake.log, "unsaved mark") == NULL);
}

TEST(tapes_list_changes_after_a_launch)
{
    fake_reset();
    fake_add_holo("A.HTP", DX_HOLO_GAME, "A", NULL);
    fake_add_holo("B.HTP", DX_HOLO_GAME, "B", NULL);
    fake_add_holo("C.HTP", DX_HOLO_GAME, "C", NULL);
    boot_tapes();
    key(DX_UI_DOWN);
    key(DX_UI_DOWN);
    /* The tape vanished meanwhile, and A with it. */
    fake.launch_rc = DX_ENOENT;
    fake.holo_count = 0;
    fake_add_holo("B.HTP", DX_HOLO_GAME, "B", NULL);
    fake_add_holo("C.HTP", DX_HOLO_GAME, "C", NULL);
    key(DX_UI_SELECT);
    /* C stays selected, now the second row. */
    CHECK_STR(last_log(), "deitrix: data tapes sel=1 top=0 count=2 | Tape not found.");
    fake.holo_count = 0;
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=0 | Tape not found.");
    draw_body();
    CHECK(fake_find_text("No holotapes on the card.") != NULL);
    CHECK(fake_find_text("Tape not found.") != NULL);
    CHECK(body_inside());
}

/* A push on an item that is no program starts nothing. */
TEST(tapes_only_a_program_is_launched)
{
    static const char *const newer = "This item needs a newer system.";
    char want[128];
    int row;

    fake_reset();
    fake_add_holo("VOICE.HTP", DX_HOLO_AUDIO, "Field recording", NULL);
    fake_add_holo("NOTE.HTP", DX_HOLO_TEXT, "A note", NULL);
    fake_add_holo("ODD.HTP", 7, "Odd", NULL);
    fake_add_holo("BEACON.HTP", DX_HOLO_GAME, "Beacon", NULL);
    boot_tapes();
    CHECK_INT(dx_radio_play(0, fake.ticks), 0);
    CHECK(dx_items_toggle_marked(dx_content_items(), 0));
    /* Row 0 is an audio item: a push plays it, see the audio tests. */
    CHECK_STR(hint(), "TURN: move  PUSH: play");
    for (row = 1; row < 3; row++) {
        int writes = fake.save_writes;

        key(DX_UI_DOWN);
        CHECK_STR(hint(), "TURN: move");
        key(DX_UI_SELECT);
        CHECK_INT(fake.launch_count, 0);
        CHECK_INT(dx_radio_state(), DX_RADIO_TUNE);
        CHECK_INT(fake.save_writes, writes);
        CHECK(dx_autosave_pending());
        tfmt(want, sizeof(want), "deitrix: data tapes sel=%d top=0 count=4 | %s", row, newer);
        CHECK_STR(last_log(), want);
        draw_body();
        CHECK(fake_find_text(newer) != NULL);
        CHECK(body_inside());
        /* A further detent of the push does nothing. */
        key_ev(DX_UI_SELECT, 1);
        CHECK_INT(fake.launch_count, 0);
        CHECK_STR(last_log(), want);
    }
    key(DX_UI_DOWN);
    CHECK_STR(hint(), "TURN: move  PUSH: run tape");
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 1);
    CHECK_STR(fake.launch_file, "BEACON.HTP");
    /* A program that fails Pip-OS's checks. */
    fake.launch_rc = DX_ENOEXEC;
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 2);
    CHECK_STR(last_log(), "deitrix: data tapes sel=3 top=0 count=4 | Not a holotape.");
}

TEST(tapes_scroll_32)
{
    char file[16];
    int i;

    fake_reset();
    for (i = 0; i < DX_HOLO_MAX; i++) {
        tfmt(file, sizeof(file), "T%02d.HTP", i);
        fake_add_holo(file, DX_HOLO_GAME, "", NULL);
    }
    boot_tapes();
    for (i = 0; i < 40; i++) {
        key_ev(DX_UI_DOWN, 1);
    }
    CHECK_STR(last_log(), "deitrix: data tapes sel=31 top=23 count=32 | ");
    fake.launch_rc = 3;
    key(DX_UI_SELECT);
    draw_body();
    CHECK(fake_find_text("T31.HTP") != NULL);
    CHECK(fake_find_text("Tape ended, status 3.") != NULL);
    CHECK(body_inside());
}

/* ---- TAPES with a slot, ABI 1.4 -------------------------------------------- */

static const dx_service_t *const slot_services[] = { &dx_service_radio, &dx_service_autosave,
                                                     &dx_service_tapes };

/* The sample card, a kernel with or without a slot, then DATA on TAPES. */
static void boot_slot(uint32_t abi, uint32_t hw)
{
    fake.sysinfo.abi_version = abi;
    fake.sysinfo.hw_flags = hw;
    CHECK(fake_load_tree("content", "") > 0);
    boot();
    /* These tests are about the slot: nothing starts by itself. */
    dx_content_settings()->tape_autorun = 0;
    dx_radio_attach(dx_content_radio());
    dx_autosave_attach(dx_content_settings(), dx_content_items());
    CHECK_INT(dx_app_start_services(&app, slot_services, 3), 0);
    key(DX_UI_PAGE_NEXT);
}

/* The kernel queues PIP_EV_TAPE: one step takes it, the next ticks the
 * services and draws. */
static void slot_change(uint32_t bits)
{
    fake.holo_events = bits;
    fake_push(DX_EV_TAPE, 0, (int32_t)bits);
    fake_clear_draws();
    dx_app_step(&app);
    dx_app_step(&app);
}

/* The last "deitrix: tapes list" line, without its newline. */
static const char *last_list(void)
{
    static char line[256];
    const char *p = fake.log, *last = NULL, *end;

    while ((p = strstr(p, "deitrix: tapes list ")) != NULL) {
        last = p++;
    }
    if (last == NULL) {
        return "";
    }
    end = strchr(last, '\n');
    tfmt(line, sizeof(line), "%.*s", (int)(end != NULL ? end - last : (long)strlen(last)), last);
    return line;
}

TEST(slot_insert_and_pull_while_tapes_shows)
{
    const fake_text_t *t;

    fake_reset();
    fake_add_holo("A.HTP", DX_HOLO_GAME, "Alpha", NULL);
    fake_add_holo("B.HTP", DX_HOLO_UTILITY, "Bravo", NULL);
    boot_slot(DX_ABI_1_4, DX_HW_TAPE);
    key(DX_UI_DOWN);
    CHECK_STR(last_log(), "deitrix: data tapes sel=1 top=0 count=2 | ");
    /* A card with S goes in: S comes first and takes the selection. */
    fake.holo_count = 0;
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "Slot game");
    fake_add_holo("A.HTP", DX_HOLO_GAME, "Alpha", NULL);
    fake_add_holo("B.HTP", DX_HOLO_UTILITY, "Bravo", NULL);
    slot_change(DX_HOLO_EV_INSERTED);
    CHECK_STR(last_list(), "deitrix: tapes list n=3 S.HTP* A.HTP B.HTP");
    /* A tape went in: the selection goes to the first row. */
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=3 | ");
    CHECK_INT(app.tab, DATA_TAB);
    /* The notice takes the footer, in fg; the hint is gone meanwhile. */
    t = fake_find_text("Tape loaded. 1 item.");
    CHECK(t != NULL && t->fg == fake.theme.fg && t->y == 220);
    CHECK(fake_find_text("TURN: move  PUSH: run tape") == NULL);
    draw_body();
    CHECK(fake_find_text("SLOT GAME") != NULL);
    CHECK(fake_find_text("UTIL") != NULL);
    CHECK(body_inside());
    /* It does not take a key: DOWN moves the selection to A. */
    key(DX_UI_DOWN);
    CHECK_STR(last_log(), "deitrix: data tapes sel=1 top=0 count=3 | ");
    CHECK(fake_find_text("Tape loaded. 1 item.") != NULL);
    /* It goes after DX_NOTICE_MS and the hint comes back. */
    fake.ticks += DX_NOTICE_MS;
    fake_clear_draws();
    dx_app_step(&app);
    CHECK(fake_find_text("Tape loaded. 1 item.") == NULL);
    CHECK(fake_find_text("TURN: move  PUSH: run tape") != NULL);
    /* S selected, then pulled: the row stays, now on A. */
    key(DX_UI_UP);
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=3 | ");
    fake.launch_rc = 7;
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=3 | Tape ended, status 7.");
    fake.holo_count = 0;
    fake_add_holo("A.HTP", DX_HOLO_GAME, "Alpha", NULL);
    fake_add_holo("B.HTP", DX_HOLO_UTILITY, "Bravo", NULL);
    slot_change(DX_HOLO_EV_REMOVED);
    CHECK_STR(last_list(), "deitrix: tapes list n=2 A.HTP B.HTP");
    /* S left: its result line goes with it. */
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=2 | ");
    CHECK(fake_find_text(DX_TAPES_OUT) != NULL);
    draw_body();
    CHECK(fake_find_text("SLOT GAME") == NULL);
}

/* A pull leaves the selection on its file. */
TEST(a_pull_keeps_the_selection_on_its_file)
{
    fake_reset();
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "Slot game");
    fake_add_holo("A.HTP", DX_HOLO_GAME, "Alpha", NULL);
    fake_add_holo("B.HTP", DX_HOLO_UTILITY, "Bravo", NULL);
    boot_slot(DX_ABI_1_4, DX_HW_TAPE);
    key(DX_UI_DOWN);
    key(DX_UI_DOWN);
    CHECK_STR(last_log(), "deitrix: data tapes sel=2 top=0 count=3 | ");
    fake.holo_count = 0;
    fake_add_holo("A.HTP", DX_HOLO_GAME, "Alpha", NULL);
    fake_add_holo("B.HTP", DX_HOLO_UTILITY, "Bravo", NULL);
    slot_change(DX_HOLO_EV_REMOVED);
    CHECK_STR(last_list(), "deitrix: tapes list n=2 A.HTP B.HTP");
    CHECK_STR(last_log(), "deitrix: data tapes sel=1 top=0 count=2 | ");
}

static const char LABEL[] = "version = 1\n"
                            "\n"
                            "[tape]\n"
                            "start = INTRO.HTP\n"
                            "\n"
                            "[items]\n"
                            "1 = INTRO.HTP\n"
                            "2 = SIDE_A.HTP\n"
                            "3 = SIDE_B.HTP\n";

/* BEACON.HTP on the boot card, then a tape goes in: the label `ini`,
 * then SIDE_B, SIDE_A and INTRO in that folder order. */
static void label_tape(const char *ini)
{
    fake_reset();
    fake_add_holo("BEACON.HTP", DX_HOLO_GAME, "Beacon", NULL);
    boot_slot(DX_ABI_1_4, DX_HW_TAPE);
    fake.holo_count = 0;
    fake_add_label("Field journal", ini);
    fake_add_item("SIDE_B.HTP", DX_HOLO_AUDIO, "Side B", 1, DX_RATE_LO, 0, 8000);
    fake_add_item("SIDE_A.HTP", DX_HOLO_AUDIO, "Side A", 1, DX_RATE_LO, 0, 8000);
    fake_add_item("INTRO.HTP", DX_HOLO_AUDIO, "Intro", 1, DX_RATE_LO, 0, 8000);
    fake_add_holo("BEACON.HTP", DX_HOLO_GAME, "Beacon", NULL);
    slot_change(DX_HOLO_EV_INSERTED);
}

TEST(a_label_gives_the_heading_and_the_order)
{
    label_tape(LABEL);
    CHECK_STR(last_list(), "deitrix: tapes list n=4 INTRO.HTP* SIDE_A.HTP* SIDE_B.HTP* BEACON.HTP");
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=4 | ");
    draw_body();
    CHECK(strstr(fake.draws, "text 4 48 \"Field journal\" dim none s1\n") != NULL);
    CHECK(strstr(fake.draws, "text 12 64 \"Intro\" bg fg s1\n") != NULL);
    CHECK(body_inside());
}

TEST(names_the_label_leaves_out_follow_in_folder_order)
{
    label_tape("version = 1\n[items]\n1 = SIDE_A.HTP\n");
    CHECK_STR(last_list(), "deitrix: tapes list n=4 SIDE_A.HTP* SIDE_B.HTP* INTRO.HTP* BEACON.HTP");
}

TEST(the_heading_takes_one_row)
{
    static const char *const games[] = { "G1.HTP", "G2.HTP", "G3.HTP", "G4.HTP", "G5.HTP",
                                         "G6.HTP", "G7.HTP", "G8.HTP", "G9.HTP" };
    int with, i;

    for (with = 1; with >= 0; with--) {
        fake_reset();
        boot_slot(DX_ABI_1_4, DX_HW_TAPE);
        if (with) {
            fake_add_label("Field journal", LABEL);
        }
        for (i = 0; i < 9; i++) {
            fake_add_slot_holo(games[i], DX_HOLO_GAME, games[i]);
        }
        slot_change(DX_HOLO_EV_INSERTED);
        for (i = 0; i < 8; i++) {
            key(DX_UI_DOWN);
        }
        CHECK_STR(last_log(), with ? "deitrix: data tapes sel=8 top=1 count=9 | "
                                   : "deitrix: data tapes sel=8 top=0 count=9 | ");
    }
}

TEST(the_heading_goes_with_the_tape)
{
    label_tape(LABEL);
    fake.holo_count = 0;
    fake_add_holo("BEACON.HTP", DX_HOLO_GAME, "Beacon", NULL);
    slot_change(DX_HOLO_EV_REMOVED);
    draw_body();
    CHECK(fake_find_text("Field journal") == NULL);
    CHECK(strstr(fake.draws, "text 12 48 \"Beacon\" bg fg s1\n") != NULL);
}

TEST(a_bad_label_shows_its_title_and_the_folder_order)
{
    label_tape("version = 2\n[tape]\nstart = INTRO.HTP\n[items]\n1 = INTRO.HTP\n");
    CHECK_STR(last_list(), "deitrix: tapes list n=4 SIDE_B.HTP* SIDE_A.HTP* INTRO.HTP* BEACON.HTP");
    draw_body();
    CHECK(strstr(fake.draws, "text 4 48 \"Field journal\" dim none s1\n") != NULL);
}

TEST(slot_last_row_pulled_moves_up)
{
    fake_reset();
    fake_add_holo("A.HTP", DX_HOLO_GAME, "Alpha", NULL);
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "Slot");
    boot_slot(DX_ABI_1_4, DX_HW_TAPE);
    key(DX_UI_DOWN);
    fake.holo_count = 1;
    slot_change(DX_HOLO_EV_REMOVED);
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=1 | ");
    fake.holo_count = 0;
    slot_change(DX_HOLO_EV_REMOVED);
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=0 | ");
    CHECK(fake_find_text("WHEEL: page") == NULL); /* the notice shows */
    fake.ticks += DX_NOTICE_MS;
    fake_clear_draws();
    dx_app_step(&app);
    CHECK(fake_find_text("WHEEL: page") != NULL);
}

TEST(slot_tape_shadows_a_boot_tape_of_the_same_name)
{
    fake_reset();
    fake_add_holo("ALPHA.HTP", DX_HOLO_GAME, "Boot alpha", NULL);
    fake_add_holo("B.HTP", DX_HOLO_GAME, "Bravo", NULL);
    boot_slot(DX_ABI_1_4, DX_HW_TAPE);
    /* Pip-OS lists the slot's ALPHA alone: one row, marked. */
    fake.holo_count = 0;
    fake_add_slot_holo("ALPHA.HTP", DX_HOLO_UTILITY, "Slot alpha");
    fake_add_holo("B.HTP", DX_HOLO_GAME, "Bravo", NULL);
    slot_change(DX_HOLO_EV_INSERTED);
    CHECK_STR(last_list(), "deitrix: tapes list n=2 ALPHA.HTP* B.HTP");
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=2 | ");
    draw_body();
    CHECK(fake_find_text("Slot alpha") != NULL);
    CHECK(fake_find_text("Boot alpha") == NULL);
    CHECK(fake_find_text("SLOT UTIL") != NULL);
    /* The pull brings the boot tape back, still selected. */
    fake.holo_count = 0;
    fake_add_holo("ALPHA.HTP", DX_HOLO_GAME, "Boot alpha", NULL);
    fake_add_holo("B.HTP", DX_HOLO_GAME, "Bravo", NULL);
    slot_change(DX_HOLO_EV_REMOVED);
    CHECK_STR(last_list(), "deitrix: tapes list n=2 ALPHA.HTP B.HTP");
    draw_body();
    CHECK(fake_find_text("Boot alpha") != NULL);
    CHECK(fake_find_text("SLOT UTIL") == NULL);
}

TEST(slot_items_show_slot_before_the_kind)
{
    fake_reset();
    boot_slot(DX_ABI_1_4, DX_HW_TAPE);
    fake.holo_count = 0;
    fake_add_slot_holo("V.HTP", DX_HOLO_AUDIO, "Voice");
    fake_add_slot_holo("T.HTP", DX_HOLO_TEXT, "Text");
    fake_add_slot_holo("X.HTP", 9, "Later");
    fake_add_slot_holo("D.HTP", DX_HOLO_DATA, "Data");
    fake_add_slot_holo("L.HTP", DX_HOLO_LABEL, "Label");
    slot_change(DX_HOLO_EV_INSERTED);
    CHECK_STR(last_list(), "deitrix: tapes list n=3 V.HTP* T.HTP* X.HTP*");
    draw_body();
    CHECK(fake_find_text("SLOT AUDIO") != NULL);
    CHECK(fake_find_text("SLOT TEXT") != NULL);
    CHECK(fake_find_text("SLOT ?") != NULL);
    CHECK(body_inside());
}

/* A tape is its file name and its source: a slot tape that shadows the
 * selected boot tape, or the boot tape that comes back, is another
 * tape. The cursor stays on the row; the result line and the second
 * chance after a failed save do not carry over. */
static void shadow_list(int slot)
{
    fake.holo_count = 0;
    if (slot) {
        fake_add_slot_holo("ALPHA.HTP", DX_HOLO_GAME, "Slot alpha");
    } else {
        fake_add_holo("ALPHA.HTP", DX_HOLO_GAME, "Boot alpha", NULL);
    }
    fake_add_holo("B.HTP", DX_HOLO_GAME, "Bravo", NULL);
}

static void shadow_case(int from_slot)
{
    fake_reset();
    shadow_list(from_slot);
    boot_slot(DX_ABI_1_4, DX_HW_TAPE);
    /* A result line, then a failed save arms the second press. */
    fake.launch_rc = 7;
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=2 | Tape ended, status 7.");
    CHECK(dx_items_toggle_marked(dx_content_items(), 0));
    fake.save_fail = 1000000;
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=2 | Save failed. Push again runs it.");
    CHECK_INT(fake.launch_count, 1);
    /* The other ALPHA takes the row. */
    shadow_list(!from_slot);
    slot_change(from_slot ? DX_HOLO_EV_REMOVED : DX_HOLO_EV_INSERTED);
    CHECK_STR(last_list(), from_slot ? "deitrix: tapes list n=2 ALPHA.HTP B.HTP"
                                     : "deitrix: tapes list n=2 ALPHA.HTP* B.HTP");
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=2 | ");
    draw_body();
    CHECK(fake_find_text("Tape ended, status 7.") == NULL);
    CHECK(fake_find_text(from_slot ? "Boot alpha" : "Slot alpha") != NULL);
    /* No second chance carried over: this press asks again. */
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 1);
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=2 | Save failed. Push again runs it.");
    fake.save_fail = 0;
}

TEST(slot_shadow_drops_the_boot_tape_state)
{
    shadow_case(0);
}

TEST(slot_pull_drops_the_slot_tape_state)
{
    shadow_case(1);
}

TEST(slot_tape_pulled_while_it_runs)
{
    fake_reset();
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "Slot");
    fake_add_holo("A.HTP", DX_HOLO_GAME, "Alpha", NULL);
    boot_slot(DX_ABI_1_4, DX_HW_TAPE);
    /* The card leaves while S runs: no PIP_EV_TAPE reaches the ROM. */
    fake.holo_count = 0;
    fake_add_holo("A.HTP", DX_HOLO_GAME, "Alpha", NULL);
    fake.launch_rc = DX_ENODEV;
    fake.launch_events = DX_HOLO_EV_REMOVED;
    fake.log[0] = '\0';
    key(DX_UI_SELECT);
    CHECK_STR(fake.launch_file, "S.HTP");
    CHECK(strstr(fake.log, "deitrix: data tape rc=-41\ndeitrix: tape slot bits=2\n") != NULL);
    CHECK_STR(last_list(), "deitrix: tapes list n=1 A.HTP");
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=1 | Tape pulled while running.");
    CHECK(fake_find_text(DX_TAPES_OUT) != NULL);
    CHECK_INT(app.tab, DATA_TAB);
    /* A tape that ends another way keeps its line. */
    fake.launch_events = 0;
    fake.launch_rc = DX_EFAULT;
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=1 | Tape was stopped by the system.");
}

TEST(slot_bad_card_and_change_on_another_tab)
{
    fake_reset();
    fake_add_holo("A.HTP", DX_HOLO_GAME, "Alpha", NULL);
    boot_slot(DX_ABI_1_4, DX_HW_TAPE);
    /* To MAP: the notice shows there too, the tab stays. */
    tab(DATA_TAB + 1);
    CHECK_INT(app.tab, DATA_TAB + 1);
    slot_change(DX_HOLO_EV_BAD);
    CHECK(fake_find_text(DX_TAPES_BAD) != NULL);
    CHECK_INT(app.tab, DATA_TAB + 1);
    /* A card goes in while MAP shows: DATA lists it on return. */
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "Slot");
    slot_change(DX_HOLO_EV_REMOVED | DX_HOLO_EV_INSERTED);
    dx_app_set_tab(&app, DATA_TAB);
    dx_app_step(&app);
    CHECK_STR(last_list(), "deitrix: tapes list n=2 A.HTP S.HTP*");
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=2 | ");
}

TEST(no_slot_shows_nothing_of_a_slot)
{
    /* A 1.4 kernel without the slot, and a 1.3 kernel, even with a
     * stray flag in the entry and the hardware bit. */
    static const uint32_t cases[][2] = { { DX_ABI_1_4, DX_HW_AUDIO }, { DX_ABI_1_3, DX_HW_TAPE } };
    size_t i;

    for (i = 0; i < 2; i++) {
        fake_reset();
        fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "Slot");
        fake_add_holo("A.HTP", DX_HOLO_UTILITY, "Alpha", NULL);
        boot_slot(cases[i][0], cases[i][1]);
        CHECK_STR(last_list(), "deitrix: tapes list n=2 S.HTP A.HTP");
        slot_change(DX_HOLO_EV_INSERTED);
        /* No call, no frame, no notice. */
        CHECK_INT(fake.holo_event_calls, 0);
        CHECK_INT(fake.presents, 0);
        key(DX_UI_DOWN);
        CHECK(fake_find_text(DX_TAPES_IN) == NULL);
        CHECK(fake_find_text("TURN: move  PUSH: run tape") != NULL);
        draw_body();
        CHECK(fake_find_text("GAME") != NULL);
        CHECK(fake_find_text("SLOT GAME") == NULL);
        CHECK(strstr(fake.log, "tape slot off") != NULL);
    }
}

/* ---- The mode selector after a tape ------------------------------------ */

TEST(tape_return_reads_the_mode_once)
{
    int reads;

    fake_reset();
    fake_add_holo("BEACON.HTP", DX_HOLO_GAME, "Beacon", NULL);
    boot_tapes();
    reads = fake.mode_reads;
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 1);
    CHECK_INT(fake.mode_reads, reads + 1);
    CHECK_INT(app.tab, DATA_TAB);
    /* A data tape never runs: no read. */
    fake_reset();
    fake_add_holo("RECORDS.HTP", DX_HOLO_DATA, "Records", NULL);
    boot_tapes();
    reads = fake.mode_reads;
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 0);
    CHECK_INT(fake.mode_reads, reads);
    /* Nor the first press after a failed save. */
    fake_reset();
    fake_add_holo("BEACON.HTP", DX_HOLO_GAME, "Beacon", NULL);
    boot_tapes();
    CHECK(dx_items_toggle_marked(dx_content_items(), 0));
    fake.save_fail = 100;
    reads = fake.mode_reads;
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 0);
    CHECK_INT(fake.mode_reads, reads);
}

TEST(tape_return_follows_the_selector)
{
    /* DX_ECANCELED: the mode selector ended the tape. */
    static const int32_t rcs[] = { 0, 42, DX_EFAULT, DX_ENODEV, DX_ECANCELED };
    size_t i;

    for (i = 0; i < sizeof(rcs) / sizeof(rcs[0]); i++) {
        const char *rc, *tab;

        fake_reset();
        fake_add_holo("BEACON.HTP", DX_HOLO_GAME, "Beacon", NULL);
        boot_tapes();
        fake.launch_mode_on = 1;
        fake.launch_mode = 0;
        fake.launch_rc = rcs[i];
        key(DX_UI_SELECT);
        CHECK_INT(app.tab, 0);
        rc = strstr(fake.log, "deitrix: data tape rc=");
        tab = strstr(fake.log, "deitrix: tab=STAT\n");
        CHECK(rc != NULL && tab != NULL && rc < tab);
    }
}

TEST(tape_return_keeps_the_tab_without_a_new_position)
{
    static const int modes[] = { DATA_TAB, DX_MODE_NONE, 9 };
    size_t i;

    for (i = 0; i < sizeof(modes) / sizeof(modes[0]); i++) {
        fake_reset();
        fake_add_holo("BEACON.HTP", DX_HOLO_GAME, "Beacon", NULL);
        boot_tapes();
        fake.launch_mode_on = 1;
        fake.launch_mode = modes[i];
        key(DX_UI_SELECT);
        CHECK_INT(fake.launch_count, 1);
        CHECK_INT(app.tab, DATA_TAB);
        CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=1 | Tape ended, status 0.");
    }
}

TEST(tape_notice_shows_over_the_mode_notice)
{
    const fake_text_t *t;

    fake_reset();
    fake_add_holo("A.HTP", DX_HOLO_GAME, "Alpha", NULL);
    fake_add_holo("B.HTP", DX_HOLO_UTILITY, "Bravo", NULL);
    boot_slot(DX_ABI_1_4, DX_HW_TAPE);
    app.notice = DX_MODE_NOTICE;
    app.dirty = 1;
    fake_clear_draws();
    dx_app_step(&app);
    t = fake_find_text(DX_MODE_NOTICE);
    CHECK(t != NULL && t->y == 220);
    /* A slot event is not routed: it shows its notice first. */
    slot_change(DX_HOLO_EV_INSERTED);
    CHECK(fake_find_text(DX_TAPES_IN) != NULL);
    CHECK(fake_find_text(DX_MODE_NOTICE) == NULL);
    fake.ticks += DX_NOTICE_MS;
    fake_clear_draws();
    dx_app_step(&app);
    CHECK(fake_find_text(DX_TAPES_IN) == NULL);
    CHECK(fake_find_text(DX_MODE_NOTICE) != NULL);
}

/* ---- CLOCK -------------------------------------------------------------- */

#define T_2026_11_23_093007 1795426207u /* a Monday */

static void boot_clock(void)
{
    boot();
    key(DX_UI_PAGE_NEXT);
    key(DX_UI_PAGE_NEXT);
}

TEST(clock_page_and_tick)
{
    unsigned flags = 0;
    const fake_text_t *t;

    fake_reset();
    fake.clock_valid = 1;
    fake.clock = T_2026_11_23_093007;
    boot_clock();
    CHECK_STR(last_log(), "deitrix: data clock 09:30:07 2026-11-23 Monday | ");
    CHECK_STR(hint(), "PUSH: set time");
    draw_body();
    CHECK(body_inside());
    CHECK(fake_find_text("2026-11-23  Monday") != NULL);
    CHECK(fake_find_text("The clock runs in UTC.") != NULL);
    /* The big digits: unit 6 strokes, centred: 42 units = 252 px. */
    CHECK(strstr(fake.draws, "line ") != NULL);
    t = fake_find_text("2026-11-23  Monday");
    CHECK_INT(t->x, (320 - 18 * 8) / 2);
    /* The tick: every 250 ms, a redraw only when the second changed. */
    fake.ticks = 5000;
    CHECK_INT(dx_screen_data.tick(NULL, 5000, &flags), 5250);
    CHECK_INT(flags, 0);
    fake.clock++;
    CHECK_INT(dx_screen_data.tick(NULL, 5250, &flags), 5500);
    CHECK_INT(flags, DX_UI_DIRTY);
    dx_app_step(&app);
    CHECK_STR(last_log(), "deitrix: data clock 09:30:08 2026-11-23 Monday | ");
    flags = 0;
    CHECK_INT(dx_screen_data.tick(NULL, 5500, &flags), 5750);
    CHECK_INT(flags, 0);
    /* The clock going away redraws too. */
    fake.clock_valid = 0;
    CHECK_INT(dx_screen_data.tick(NULL, 5750, &flags), 6000);
    CHECK_INT(flags, DX_UI_DIRTY);
    /* The tick wraps at 2^31 through the helper and never returns 0. */
    flags = 0;
    CHECK_INT(dx_screen_data.tick(NULL, 0x7fffff80u, &flags), 122u);
    CHECK_INT(dx_screen_data.tick(NULL, 0x7fffff06u, &flags), 1u);
    /* Another sub-tab stops the tick. */
    key(DX_UI_PAGE_PREV);
    flags = 0;
    CHECK_INT(dx_screen_data.tick(NULL, 7000, &flags), 0);
    CHECK_INT(flags, 0);
}

TEST(clock_none)
{
    fake_reset();
    boot_clock();
    CHECK_STR(last_log(), "deitrix: data clock none | ");
    draw_body();
    CHECK(body_inside());
    CHECK(fake_find_text("No clock. Push to set the time.") != NULL);
    CHECK(fake_find_text("The clock runs in UTC.") == NULL);
    /* UP, DOWN and Back do nothing. */
    fake.log[0] = '\0';
    key(DX_UI_UP);
    key(DX_UI_DOWN);
    key(DX_UI_BACK);
    CHECK_STR(fake.log, "");
    /* PAGE_NEXT from CLOCK lands on SETTINGS. */
    key(DX_UI_PAGE_NEXT);
    CHECK_INT(app.tab, DATA_TAB);
    CHECK_STR(last_log(), "deitrix: data settings sel=0 count=2");
}

TEST(setter_starts_from_the_clock_or_2026)
{
    fake_reset();
    boot_clock();
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data setter field=0 2026-01-01 00:00 | ");
    CHECK_STR(hint(), "TURN: set  PUSH: next  HOLD: back");
    draw_body();
    CHECK(body_inside());
    CHECK(fake_find_text("Year") != NULL);
    /* The active field is inverse. */
    CHECK(strstr(fake.draws, "text 32 86 \"2026\" bg none s2\n") != NULL);
    CHECK(strstr(fake.draws, "text 112 86 \"01\" fg none s2\n") != NULL);
    key(DX_UI_BACK);
    fake.clock_valid = 1;
    fake.clock = T_2026_11_23_093007;
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data setter field=0 2026-11-23 09:30 | ");
    key(DX_UI_BACK);
    /* A clock outside 2000 to 2099: the default. */
    fake.clock = 100u;
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data setter field=0 2026-01-01 00:00 | ");
}

TEST(setter_every_key_in_every_field)
{
    static const char *const up[DX_DT_FIELDS] = {
        "2027-11-23 09:30", "2027-12-23 09:30", "2027-12-24 09:30", "2027-12-24 10:30",
        "2027-12-24 10:31",
    };
    char want[128];
    int f;

    fake_reset();
    fake.clock_valid = 1;
    fake.clock = T_2026_11_23_093007;
    boot_clock();
    key(DX_UI_SELECT);
    for (f = 0; f < DX_DT_FIELDS; f++) {
        /* A detent clockwise, a further one, one back. */
        key(DX_UI_DOWN);
        key_ev(DX_UI_DOWN, 1);
        key(DX_UI_UP);
        tfmt(want, sizeof(want), "deitrix: data setter field=%d %s | ", f, up[f]);
        CHECK_STR(last_log(), want);
        CHECK_INT(app.tab, DATA_TAB);
        draw_body();
        CHECK(body_inside());
        if (f + 1 < DX_DT_FIELDS) {
            key(DX_UI_SELECT); /* the push goes on to the next field */
        }
    }
    CHECK_INT(app.tab, DATA_TAB);
    CHECK_STR(last_log(), "deitrix: data setter field=4 2027-12-24 10:31 | ");
    /* Four long pushes walk back to the year, still open. */
    for (f = 0; f < 4; f++) {
        key(DX_UI_BACK);
    }
    CHECK_STR(last_log(), "deitrix: data setter field=0 2027-12-24 10:31 | ");
    CHECK(dx_data_clock_nested());
    /* A long push with repeat set on the year does not close. */
    key_ev(DX_UI_BACK, 1);
    CHECK(dx_data_clock_nested());
    /* A fresh long push on the year cancels: nothing stored. */
    key(DX_UI_BACK);
    CHECK(!dx_data_clock_nested());
    CHECK_INT(app.tab, DATA_TAB);
    CHECK_INT(fake.set_time_count, 0);
    CHECK_STR(last_log(), "deitrix: data clock 09:30:07 2026-11-23 Monday | ");
    /* A tab move leaves with the setter open; the return shows the page. */
    key(DX_UI_SELECT);
    tab(DATA_TAB + 1);
    dx_app_set_tab(&app, DATA_TAB);
    dx_app_step(&app);
    CHECK(!dx_data_clock_nested());
    CHECK_STR(last_log(), "deitrix: data clock 09:30:07 2026-11-23 Monday | ");
}

TEST(setter_wraps_and_clamps)
{
    fake_reset();
    fake.clock_valid = 1;
    fake.clock = 1709208000u; /* 2024-02-29 12:00 */
    boot_clock();
    key(DX_UI_SELECT);
    key(DX_UI_DOWN); /* clockwise: 2025, Feb 29 becomes 28 */
    CHECK_STR(last_log(), "deitrix: data setter field=0 2025-02-28 12:00 | ");
    key(DX_UI_UP);
    CHECK_STR(last_log(), "deitrix: data setter field=0 2024-02-28 12:00 | ");
    key(DX_UI_SELECT);
    key(DX_UI_SELECT);
    key(DX_UI_DOWN);
    CHECK_STR(last_log(), "deitrix: data setter field=2 2024-02-29 12:00 | ");
    key(DX_UI_DOWN);
    CHECK_STR(last_log(), "deitrix: data setter field=2 2024-02-01 12:00 | ");
    key(DX_UI_UP);
    key(DX_UI_BACK);
    /* Month 1 back wraps to 12; then day 31 to a 30-day month. */
    key(DX_UI_UP);
    key(DX_UI_UP);
    key(DX_UI_UP);
    CHECK_STR(last_log(), "deitrix: data setter field=1 2024-11-29 12:00 | ");
    key(DX_UI_DOWN);
    key(DX_UI_SELECT);
    key(DX_UI_DOWN);
    key(DX_UI_DOWN);
    CHECK_STR(last_log(), "deitrix: data setter field=2 2024-12-31 12:00 | ");
    key(DX_UI_BACK);
    key(DX_UI_UP);
    CHECK_STR(last_log(), "deitrix: data setter field=1 2024-11-30 12:00 | ");
    /* The year wraps 2000 <-> 2099; hour and minute wrap. */
    key(DX_UI_BACK);
    fake.log[0] = '\0';
    {
        int i;

        for (i = 0; i < 24; i++) {
            key(DX_UI_UP);
        }
    }
    CHECK_STR(last_log(), "deitrix: data setter field=0 2000-11-30 12:00 | ");
    key(DX_UI_UP);
    CHECK_STR(last_log(), "deitrix: data setter field=0 2099-11-30 12:00 | ");
    key(DX_UI_SELECT);
    key(DX_UI_SELECT);
    key(DX_UI_SELECT);
    {
        int i;

        for (i = 0; i < 12; i++) {
            key(DX_UI_DOWN);
        }
    }
    key(DX_UI_SELECT);
    key(DX_UI_UP);
    CHECK_STR(last_log(), "deitrix: data setter field=4 2099-11-30 00:59 | ");
}

TEST(setter_store_ok_failed_and_refused)
{
    fake_reset();
    boot_clock();
    key(DX_UI_SELECT);
    key(DX_UI_DOWN);
    /* Every store happens on the minute: walk there first. */
    key(DX_UI_SELECT);
    key(DX_UI_SELECT);
    key(DX_UI_SELECT);
    key(DX_UI_SELECT);
    /* A failed chip write: the setter stays open with the message. */
    fake.set_time_rc = DX_EIO;
    key(DX_UI_SELECT);
    CHECK_INT(fake.set_time_count, 1);
    CHECK_INT(fake.set_times[0], 1798761600u); /* 2027-01-01 00:00:00 */
    CHECK(dx_data_clock_nested());
    CHECK_STR(last_log(),
              "deitrix: data setter field=4 2027-01-01 00:00 | The clock chip did not take the time.");
    draw_body();
    CHECK(fake_find_text("The clock chip did not take the time.") != NULL);
    CHECK(body_inside());
    /* A turn clears the message: back on the minute wraps it to 59,
     * so the year goes back through the year field. */
    key(DX_UI_BACK);
    key(DX_UI_BACK);
    key(DX_UI_BACK);
    key(DX_UI_BACK);
    key(DX_UI_UP);
    CHECK_STR(last_log(), "deitrix: data setter field=0 2026-01-01 00:00 | ");
    /* Another error. */
    fake.set_time_rc = DX_EPERM;
    key(DX_UI_SELECT);
    key(DX_UI_SELECT);
    key(DX_UI_SELECT);
    key(DX_UI_SELECT);
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data setter field=4 2026-01-01 00:00 | The time was not set.");
    /* Stored: the page says so, with the line about the chip. Seconds are 0. */
    fake.set_time_rc = 0;
    fake.clock_valid = 0;
    key(DX_UI_BACK);
    key(DX_UI_DOWN);
    key(DX_UI_SELECT);
    key(DX_UI_SELECT);
    CHECK_INT(fake.set_time_count, 3);
    CHECK_INT(fake.set_times[2], 1767225600u + 3600u);
    CHECK(strstr(fake.log, "deitrix: data set_time 1767229200 rc=0\n") != NULL);
    CHECK(!dx_data_clock_nested());
    CHECK_STR(last_log(),
              "deitrix: data clock 01:00:00 2026-01-01 Thursday | "
              "Time set.");
    draw_body();
    {
        const fake_text_t *set = fake_find_text("Time set.");
        const fake_text_t *chip = fake_find_text("Lost at power-off without a clock chip.");

        CHECK(set != NULL && chip != NULL);
        if (set != NULL && chip != NULL) {
            CHECK_EQ(set->fg, fake.theme.fg);
            CHECK_EQ(chip->fg, fake.theme.dim);
            CHECK(chip->y >= set->y + DX_ROW_H);
        }
    }
    CHECK(body_inside());
    /* The line goes when the sub-tab is left. */
    key(DX_UI_PAGE_PREV);
    key(DX_UI_PAGE_NEXT);
    CHECK_STR(last_log(), "deitrix: data clock 01:00:00 2026-01-01 Thursday | ");
}

/* Four pushes walk the fields; the fifth, on the minute, stores. */
TEST(setter_push_walks_the_fields_and_stores_on_minute)
{
    char want[128];
    int f;

    fake_reset();
    boot_clock();
    key(DX_UI_SELECT);
    for (f = 1; f < DX_DT_FIELDS; f++) {
        CHECK_STR(hint(), "TURN: set  PUSH: next  HOLD: back");
        key(DX_UI_SELECT);
        tfmt(want, sizeof(want), "deitrix: data setter field=%d 2026-01-01 00:00 | ", f);
        CHECK_STR(last_log(), want);
        CHECK_INT(fake.set_time_count, 0);
    }
    CHECK_STR(hint(), "TURN: set  PUSH: store  HOLD: back");
    key(DX_UI_SELECT);
    CHECK_INT(fake.set_time_count, 1);
    CHECK(!dx_data_clock_nested());
    CHECK_STR(last_log(), "deitrix: data clock 00:00:00 2026-01-01 Thursday | Time set.");
}

/* Long pushes step back a field each; on the year one cancels. */
TEST(setter_hold_steps_back_and_cancels_on_year)
{
    char want[128];
    int f;

    fake_reset();
    fake.clock_valid = 1;
    fake.clock = T_2026_11_23_093007;
    boot_clock();
    key(DX_UI_SELECT);
    key(DX_UI_DOWN);
    for (f = 0; f < 4; f++) {
        key(DX_UI_SELECT);
    }
    for (f = 3; f >= 0; f--) {
        key(DX_UI_BACK);
        tfmt(want, sizeof(want), "deitrix: data setter field=%d 2027-11-23 09:30 | ", f);
        CHECK_STR(last_log(), want);
        CHECK(dx_data_clock_nested());
    }
    key(DX_UI_BACK);
    CHECK(!dx_data_clock_nested());
    CHECK_INT(fake.set_time_count, 0);
    /* Opened again, the setter shows the clock's time, not the edit. */
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data setter field=0 2026-11-23 09:30 | ");
}

/* A detent clockwise adds one, a turn back takes one. */
TEST(setter_clockwise_is_larger)
{
    dx_event_t ev = { DX_EV_DIAL, DX_DIAL_LIST, -2 };

    fake_reset();
    boot_clock();
    key(DX_UI_SELECT);
    key(DX_UI_DOWN);
    CHECK_STR(last_log(), "deitrix: data setter field=0 2027-01-01 00:00 | ");
    key_ev(DX_UI_DOWN, 1);
    CHECK_STR(last_log(), "deitrix: data setter field=0 2028-01-01 00:00 | ");
    key(DX_UI_UP);
    CHECK_STR(last_log(), "deitrix: data setter field=0 2027-01-01 00:00 | ");
    /* A turn of two detents back through the shell. */
    dx_app_input(&app, &ev);
    dx_app_step(&app);
    CHECK_STR(last_log(), "deitrix: data setter field=0 2025-01-01 00:00 | ");
}

/* The wheel closes the setter without storing and pages, with no level
 * change: the rest of the turn pages on. */
TEST(wheel_closes_the_setter_and_pages)
{
    dx_event_t ev = { DX_EV_DIAL, DX_DIAL_SUB, 2 };

    fake_reset();
    boot_clock();
    key(DX_UI_SELECT);
    key(DX_UI_DOWN);
    key(DX_UI_SELECT);
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data setter field=2 2027-01-01 00:00 | ");
    key(DX_UI_PAGE_NEXT);
    CHECK(!dx_data_clock_nested());
    CHECK_INT(app.tab, DATA_TAB);
    CHECK_STR(last_log(), "deitrix: data settings sel=0 count=2");
    CHECK_INT(fake.set_time_count, 0);
    key(DX_UI_PAGE_PREV);
    CHECK_STR(last_log(), "deitrix: data clock none | ");
    /* A turn of two from the open setter: SETTINGS, then NOTES. */
    key(DX_UI_SELECT);
    CHECK(dx_data_clock_nested());
    dx_app_input(&app, &ev);
    dx_app_step(&app);
    CHECK(!dx_data_clock_nested());
    CHECK_INT(app.tab, DATA_TAB);
    CHECK_STR(last_log(), "deitrix: data notes sel=0 top=0 count=0");
    CHECK_INT(fake.set_time_count, 0);
}

/* A failed store keeps the setter open on the minute. */
TEST(setter_failed_store_stays_on_minute)
{
    int f;

    fake_reset();
    boot_clock();
    key(DX_UI_SELECT);
    for (f = 0; f < 4; f++) {
        key(DX_UI_SELECT);
    }
    fake.set_time_rc = DX_EIO;
    key(DX_UI_SELECT);
    CHECK_INT(fake.set_time_count, 1);
    CHECK(dx_data_clock_nested());
    CHECK_STR(last_log(),
              "deitrix: data setter field=4 2026-01-01 00:00 | The clock chip did not take the time.");
    CHECK_STR(hint(), "TURN: set  PUSH: store  HOLD: back");
    /* A turn clears the message. */
    key(DX_UI_DOWN);
    CHECK_STR(last_log(), "deitrix: data setter field=4 2026-01-01 00:01 | ");
}

TEST(hints_fit)
{
    const char *h;

    fake_reset();
    boot();
    h = hint();
    CHECK(strlen(h) <= DX_HINT_MAX);
    key(DX_UI_PAGE_NEXT);
    CHECK(strlen(hint()) <= DX_HINT_MAX);
    key(DX_UI_PAGE_NEXT);
    CHECK(strlen(hint()) <= DX_HINT_MAX);
    key(DX_UI_SELECT);
    CHECK(strlen(hint()) <= DX_HINT_MAX);
}

/* ---- Repeats ------------------------------------------------------------- */

/* A press, then n repeats of the same key, as the kernel sends a hold. */
static void hold(int type, int n)
{
    int i;

    key(type);
    for (i = 0; i < n; i++) {
        key_ev(type, 1);
    }
}

TEST(a_repeat_of_select_launches_a_tape_once)
{
    fake_reset();
    fake_add_holo("QUICK.HTP", DX_HOLO_GAME, "Quick", NULL);
    boot_tapes();
    fake.launch_rc = DX_EFAULT;
    hold(DX_UI_SELECT, 8);
    CHECK_INT(fake.launch_count, 1);
    /* Only repeats of SELECT arrive when the tape returns. */
    key_ev(DX_UI_SELECT, 1);
    CHECK_INT(fake.launch_count, 1);
    /* A fresh press runs it again. */
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 2);
    dx_radio_stop();
}

TEST(push_repeats_neither_open_move_nor_store)
{
    fake_reset();
    boot_clock();
    /* A repeat with no press before it does not open the setter. */
    key_ev(DX_UI_SELECT, 1);
    CHECK(!dx_data_clock_nested());
    hold(DX_UI_SELECT, 8);
    CHECK(dx_data_clock_nested());
    CHECK_STR(last_log(), "deitrix: data setter field=0 2026-01-01 00:00 | ");
    /* Further detents still step the field. */
    hold(DX_UI_DOWN, 3);
    CHECK_STR(last_log(), "deitrix: data setter field=0 2030-01-01 00:00 | ");
    /* A push with repeats moves one field; its repeats do nothing. */
    hold(DX_UI_SELECT, 8);
    CHECK_STR(last_log(), "deitrix: data setter field=1 2030-01-01 00:00 | ");
    key(DX_UI_SELECT);
    key(DX_UI_SELECT);
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data setter field=4 2030-01-01 00:00 | ");
    /* On the minute, repeats alone do not store. */
    key(DX_UI_DOWN);
    key_ev(DX_UI_SELECT, 1);
    key_ev(DX_UI_SELECT, 1);
    CHECK(dx_data_clock_nested());
    CHECK_INT(fake.set_time_count, 0);
    /* A push with repeats on the minute stores once. */
    hold(DX_UI_SELECT, 8);
    CHECK_INT(fake.set_time_count, 1);
    CHECK(!dx_data_clock_nested());
    CHECK_INT(app.tab, DATA_TAB);
}

TEST(a_repeat_of_back_closes_the_setter_once)
{
    fake_reset();
    boot_clock();
    /* On the year a fresh long push closes; its repeats stay on CLOCK. */
    key(DX_UI_SELECT);
    hold(DX_UI_BACK, 8);
    CHECK(!dx_data_clock_nested());
    CHECK_INT(app.tab, DATA_TAB);
    CHECK_STR(hint(), "PUSH: set time");
    /* From the month a fresh one lands on the year, a further one
     * does not close. */
    key(DX_UI_SELECT);
    key(DX_UI_SELECT);
    hold(DX_UI_BACK, 8);
    CHECK(dx_data_clock_nested());
    CHECK_STR(last_log(), "deitrix: data setter field=0 2026-01-01 00:00 | ");
    CHECK_INT(fake.set_time_count, 0);
    /* After another key, a long push repeat alone does not close. */
    key(DX_UI_UP);
    key_ev(DX_UI_BACK, 1);
    CHECK(dx_data_clock_nested());
}

TEST(repeats_of_select_and_back_open_and_close_a_note_once)
{
    fake_reset();
    add_note("A.TXT", "Alpha\nBody.\n");
    add_note("B.TXT", "Beta\nBody.\n");
    add_note("C.TXT", "Gamma\nBody.\n");
    boot();
    /* DOWN repeats still move in the list. */
    hold(DX_UI_DOWN, 2);
    CHECK_STR(last_log(), "deitrix: data notes sel=2 top=0 count=3");
    hold(DX_UI_UP, 2);
    hold(DX_UI_SELECT, 8);
    CHECK_STR(last_log(), "deitrix: data note A.TXT top=0 lines=1");
    /* A BACK with repeats closes it once. */
    key(DX_UI_SELECT);
    hold(DX_UI_BACK, 8);
    CHECK_INT(app.tab, DATA_TAB);
    CHECK_STR(last_log(), "deitrix: data notes sel=0 top=0 count=3");
    /* A repeat alone neither opens nor closes a note. */
    key_ev(DX_UI_SELECT, 1);
    CHECK_STR(last_log(), "deitrix: data notes sel=0 top=0 count=3");
    key(DX_UI_SELECT);
    key(DX_UI_DOWN);
    key_ev(DX_UI_BACK, 1);
    CHECK_INT(app.tab, DATA_TAB);
    CHECK_STR(last_log(), "deitrix: data note A.TXT top=0 lines=1");
    key(DX_UI_BACK);
}

/* A wheel detent closes the note and pages; the selection stays. */
TEST(wheel_closes_the_note_and_pages)
{
    fake_reset();
    add_note("A.TXT", "Alpha\nBody.\n");
    add_note("B.TXT", "Beta\nBody.\n");
    add_note("C.TXT", "Gamma\nBody.\n");
    boot();
    key(DX_UI_DOWN);
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data note B.TXT top=0 lines=1");
    key(DX_UI_PAGE_NEXT);
    CHECK_INT(app.tab, DATA_TAB);
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=0 | ");
    CHECK_STR(hint(), "WHEEL: page");
    key(DX_UI_PAGE_PREV);
    CHECK_STR(last_log(), "deitrix: data notes sel=1 top=0 count=3");
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data note B.TXT top=0 lines=1");
    key(DX_UI_PAGE_PREV);
    CHECK_INT(app.tab, DATA_TAB);
    CHECK_STR(last_log(), "deitrix: data settings sel=0 count=2");
}

/* A turn of two back from a note pages twice: SETTINGS, then CLOCK. */
TEST(a_wheel_turn_from_a_note_pages_each_detent)
{
    dx_event_t ev = { DX_EV_DIAL, DX_DIAL_SUB, -2 };

    fake_reset();
    add_note("A.TXT", "Alpha\nBody.\n");
    boot();
    key(DX_UI_SELECT);
    CHECK_STR(last_log(), "deitrix: data note A.TXT top=0 lines=1");
    dx_app_input(&app, &ev);
    dx_app_step(&app);
    CHECK_INT(app.tab, DATA_TAB);
    CHECK_STR(last_log(), "deitrix: data clock none | ");
}

/* ---- The tape sounds ------------------------------------------------------ */

/* Boots the TAPES sub-tab with two tapes on a kernel that allows Full,
 * at UI sounds `level`, with the cursor on the tool and the counters
 * cleared. */
static void boot_tape_sounds(int level, int32_t rc)
{
    fake_reset();
    fake.sysinfo.abi_version = DX_ABI_1_5;
    fake.sysinfo.hw_flags = DX_HW_AUDIO | DX_HW_AUDIO_MID;
    fake_add_holo("BEACON.HTP", DX_HOLO_GAME, "Beacon", NULL);
    fake_add_holo("TOOL.HTP", DX_HOLO_UTILITY, "Tool", NULL);
    boot_tapes();
    dx_ui_sound_enable(level);
    key(DX_UI_DOWN);
    fake.launch_rc = rc;
    fake.tick_step = 10;
    fake.audio_count = 0;
    fake.tone_count = 0;
}

/* The length of each sample play, in order, from fake.audio[from]. */
static int samples(int from, uint32_t *len, int max)
{
    int i, n = 0;

    for (i = from; i < fake.audio_count && n < max; i++) {
        if (fake.audio[i].op == FAKE_AU_SAMPLE) {
            len[n++] = fake.audio[i].n;
        }
    }
    return n;
}

TEST(tapes_launch_sounds_per_setting)
{
    uint32_t len[4];
    int t0;

    /* Full: the start sound plays out before the launch, the stop sound
     * after the return, and no select sound. */
    boot_tape_sounds(DX_UI_SOUND_FULL, 0);
    t0 = (int)fake.ticks;
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 1);
    CHECK_INT(samples(0, len, 4), 2);
    CHECK_INT(len[0], DX_SFX_TAPE_START_LEN);
    CHECK_INT(len[1], DX_SFX_TAPE_STOP_LEN);
    CHECK(fake.launch_audio_at > 0);
    {
        uint32_t before[4];

        CHECK_INT(samples(fake.launch_audio_at, before, 4), 1);
        CHECK_INT(before[0], DX_SFX_TAPE_STOP_LEN);
    }
    /* The wait took the start sound's length and not the limit. */
    CHECK((int)fake.ticks - t0 >= (int)(DX_SFX_TAPE_START_LEN * 1000u / 37500u));
    CHECK_INT(fake.tone_count, 0);
    /* Full, a tape that did not run: the start sound only. */
    boot_tape_sounds(DX_UI_SOUND_FULL, DX_EIO);
    key(DX_UI_SELECT);
    CHECK_INT(samples(0, len, 4), 1);
    CHECK_INT(len[0], DX_SFX_TAPE_START_LEN);
    CHECK_INT(fake.tone_count, 0);
    /* On: the select tone after the return, as before. No wait. */
    boot_tape_sounds(DX_UI_SOUND_ON, 0);
    key(DX_UI_SELECT);
    CHECK_INT(samples(0, len, 4), 0);
    CHECK_INT(fake.tone_count, 1);
    CHECK_INT(fake.tones[0][0], 1900);
    CHECK_INT(fake.launch_audio_at, 0);
    /* Off: nothing. */
    boot_tape_sounds(DX_UI_SOUND_OFF, 0);
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 1);
    CHECK_INT(samples(0, len, 4), 0);
    CHECK_INT(fake.tone_count, 0);
    dx_ui_sound_enable(DX_UI_SOUND_ON);
}


/* ---- TAPES: an audio item ------------------------------------------------ */

/* VOICE.HTP, six seconds of audio on the boot card, a game and a kind
 * this ROM does not know, then DATA on TAPES. Returns the item's bytes. */
static uint8_t *boot_audio_size(uint32_t size)
{
    uint8_t *b;

    fake_reset();
    b = fake_add_item("VOICE.HTP", DX_HOLO_AUDIO, "Field recording", 0, DX_RATE_LO, 0, size);
    fake_add_holo("BEACON.HTP", DX_HOLO_GAME, "Beacon", NULL);
    fake_add_holo("ODD.HTP", 7, "Odd", NULL);
    boot_tapes();
    return b;
}

static uint8_t *boot_audio(void)
{
    return boot_audio_size(48000);
}

/* Moves the clock in steps of 250 ms, a step of the shell after each. */
static void run_ms(uint32_t ms)
{
    uint32_t t;

    for (t = 0; t < ms; t += 250) {
        fake.ticks = (fake.ticks + 250) & DX_TICKS_MASK;
        dx_app_step(&app);
    }
}

static int ends_with(const char *s, const char *tail)
{
    size_t n = strlen(s), m = strlen(tail);

    return n >= m && strcmp(s + n - m, tail) == 0;
}

static int in_log(const char *what)
{
    return strstr(fake.log, what) != NULL;
}

TEST(audio_item_plays_pauses_resumes_and_stops)
{
    int writes;

    boot_audio();
    CHECK_STR(hint(), "TURN: move  PUSH: play");
    draw_body();
    CHECK(fake_find_text("AUDIO") != NULL);
    /* A change of INV waits: an audio item writes no save. */
    CHECK(dx_items_toggle_marked(dx_content_items(), 0));
    writes = fake.save_writes;
    key(DX_UI_SELECT);
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    CHECK_INT(fake.launch_count, 0);
    CHECK_INT(fake.save_writes, writes);
    CHECK(dx_autosave_pending());
    CHECK(ends_with(last_log(), "| Playing 00:00 of 00:06"));
    draw_body();
    CHECK(fake_find_text("PLAYING") != NULL);
    CHECK(fake_find_text("Playing 00:00 of 00:06") != NULL);
    CHECK(body_inside());
    CHECK_STR(hint(), "PUSH: pause  HOLD: stop");
    run_ms(2500);
    CHECK(ends_with(last_log(), "| Playing 00:02 of 00:06"));
    key(DX_UI_SELECT);
    CHECK_INT(dx_voice_state(), DX_VOICE_PAUSED);
    CHECK(ends_with(last_log(), "| Paused 00:02"));
    draw_body();
    CHECK(fake_find_text("PAUSED") != NULL);
    CHECK_STR(hint(), "PUSH: resume  HOLD: stop");
    /* A further detent of the push does nothing. */
    key_ev(DX_UI_SELECT, 1);
    CHECK_INT(dx_voice_state(), DX_VOICE_PAUSED);
    fake.log[0] = '\0';
    key(DX_UI_SELECT);
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    CHECK(in_log("deitrix: item play VOICE.HTP rate=8000 at=20000\n"));
    key(DX_UI_BACK);
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    CHECK(ends_with(last_log(), " | "));
    draw_body();
    CHECK(fake_find_text("AUDIO") != NULL);
    CHECK_STR(hint(), "TURN: move  PUSH: play");
    /* A further detent of the long push, and a long push on the stopped
     * row, do nothing. */
    fake.log[0] = '\0';
    key_ev(DX_UI_BACK, 1);
    key(DX_UI_BACK);
    CHECK(!in_log("deitrix: item"));
    key(DX_UI_SELECT);
    CHECK(in_log("deitrix: item play VOICE.HTP rate=8000 at=0\n"));
    dx_voice_stop();
}

TEST(playing_shows_wherever_the_selection_is)
{
    boot_audio();
    key(DX_UI_SELECT);
    key(DX_UI_DOWN);
    draw_body();
    CHECK(fake_find_text("PLAYING") != NULL);
    CHECK(strstr(last_log(), "| Playing ") != NULL);
    CHECK_STR(hint(), "TURN: move  PUSH: run tape");
    /* The long push acts on the selected row only. */
    key(DX_UI_BACK);
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    /* The mode selector leaves the item playing. */
    tab(DATA_TAB + 1);
    CHECK_INT(app.tab, DATA_TAB + 1);
    tab(DATA_TAB);
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    CHECK(strstr(last_log(), "| Playing ") != NULL);
    dx_voice_stop();
}

TEST(a_result_line_wins_over_now_playing)
{
    boot_audio();
    key(DX_UI_SELECT);
    key(DX_UI_DOWN);
    key(DX_UI_DOWN);
    key(DX_UI_SELECT);
    CHECK(ends_with(last_log(), "| This item needs a newer system."));
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    key(DX_UI_UP);
    CHECK(strstr(last_log(), "| Playing ") != NULL);
    dx_voice_stop();
}

TEST(a_launch_pauses_the_item_and_it_stays_paused)
{
    int stops, launches;

    boot_audio();
    key(DX_UI_SELECT);
    run_ms(2500);
    key(DX_UI_DOWN);
    stops = fake_audio_ops(FAKE_AU_STOP);
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, 1);
    CHECK_INT(fake.launch_stops_at, stops + 1);
    CHECK_INT(dx_voice_state(), DX_VOICE_PAUSED);
    CHECK_INT(fake.handles_open, 1);
    CHECK(ends_with(last_log(), "| Tape ended, status 0."));
    key(DX_UI_UP);
    CHECK(ends_with(last_log(), "| Paused 00:02"));
    draw_body();
    CHECK(fake_find_text("PAUSED") != NULL);
    /* A save that fails: the first push on the program starts nothing,
     * and the item plays on. */
    key(DX_UI_SELECT);
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    key(DX_UI_DOWN);
    CHECK(dx_items_toggle_marked(dx_content_items(), 0));
    fake.save_fail = 100;
    launches = fake.launch_count;
    key(DX_UI_SELECT);
    CHECK_INT(fake.launch_count, launches);
    CHECK(ends_with(last_log(), "| Save failed. Push again runs it."));
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    dx_voice_stop();
}

TEST(a_bad_item_says_so)
{
    uint8_t *b = boot_audio();

    b[0x128] = 1;
    key(DX_UI_SELECT);
    CHECK(ends_with(last_log(), "| This item needs a newer system."));
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    b[0x128] = 0;
    b[0x12C] = (uint8_t)(44100u & 0xFFu);
    b[0x12D] = (uint8_t)(44100u >> 8);
    key(DX_UI_SELECT);
    CHECK(ends_with(last_log(), "| The item could not be read."));
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    dx_voice_stop();
}

TEST(the_page_ticks_while_an_item_plays)
{
    int frames;

    boot_audio();
    key(DX_UI_SELECT);
    CHECK_INT(app.wake_on, 1);
    frames = fake.presents;
    run_ms(3000);
    CHECK_INT(fake.presents - frames, 3);
    key(DX_UI_SELECT);
    CHECK_INT(dx_voice_state(), DX_VOICE_PAUSED);
    frames = fake.presents;
    run_ms(2000);
    CHECK_INT(fake.presents - frames, 0);
    CHECK_INT(app.wake_on, 0);
    dx_voice_stop();
}

TEST(an_item_that_ends_clears_the_row)
{
    int frames;

    boot_audio_size(20000);
    key(DX_UI_SELECT);
    frames = fake.presents;
    run_ms(2750);
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    CHECK(fake.presents > frames);
    CHECK(ends_with(last_log(), " | "));
    draw_body();
    CHECK(fake_find_text("AUDIO") != NULL);
    dx_voice_stop();
}

/* VOICE.HTP on the tape, BEACON.HTP on the boot card, DATA on TAPES,
 * the item playing for 1250 ms. */
static void slot_audio_playing(void)
{
    fake_reset();
    fake_add_item("VOICE.HTP", DX_HOLO_AUDIO, "Field recording", 1, DX_RATE_LO, 0, 48000);
    fake_add_holo("BEACON.HTP", DX_HOLO_GAME, "Beacon", NULL);
    boot_slot(DX_ABI_1_4, DX_HW_TAPE);
    key(DX_UI_SELECT);
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    run_ms(1250);
}

static void check_pulled(int stops)
{
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=1 | Tape pulled while playing.");
    CHECK_STR(last_list(), "deitrix: tapes list n=1 BEACON.HTP");
    CHECK(fake_find_text(DX_TAPES_OUT) != NULL);
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), stops + 1);
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
}

TEST(a_pull_while_playing_says_so)
{
    int stops;

    slot_audio_playing();
    stops = fake_audio_ops(FAKE_AU_STOP);
    fake_tape_pull();
    slot_change(DX_HOLO_EV_REMOVED);
    check_pulled(stops);
    dx_voice_stop();
    /* No event: the next top-up finds the pull. */
    slot_audio_playing();
    stops = fake_audio_ops(FAKE_AU_STOP);
    fake_tape_pull();
    fake_clear_draws();
    run_ms(250);
    check_pulled(stops);
    dx_voice_stop();
}

TEST(a_pull_on_another_tab_leaves_no_line)
{
    slot_audio_playing();
    tab(DATA_TAB + 1);
    fake_tape_pull();
    slot_change(DX_HOLO_EV_REMOVED);
    tab(DATA_TAB);
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    CHECK_STR(last_log(), "deitrix: data tapes sel=0 top=0 count=1 | ");
    dx_voice_stop();
}
