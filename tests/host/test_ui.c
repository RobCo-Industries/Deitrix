/* The theme, event translation and the sound decision. */
#include "rc_test.h"

#include "fake_platform.h"
#include "services/services.h"
#include "ui/latch.h"
#include "ui/list.h"
#include "ui/subtabs.h"
#include "ui/ui.h"

#define CHECK_INT(a, b) CHECK_EQ((int64_t)(a), (int64_t)(b))

TEST(theme_fractions)
{
    dx_theme_t t = dx_theme_from_fg(0x33e066u);

    CHECK_EQ(t.fg, 0x33e066u);
    CHECK_EQ(t.dim, 0x197033u);
    CHECK_EQ(t.faint, 0x0c3819u);
    CHECK_EQ(t.bg, 0u);
    t = dx_theme_from_fg(0xffb000u);
    CHECK_EQ(t.dim, 0x7f5800u);
    CHECK_EQ(t.faint, 0x3f2c00u);
    t = dx_theme_from_fg(0xffffffu);
    CHECK_EQ(t.dim, 0x7f7f7fu);
    CHECK_EQ(t.faint, 0x3f3f3fu);
    /* Bits above the colour are dropped. */
    CHECK_EQ(dx_theme_from_fg(0x01ffffffu).fg, 0xffffffu);
    /* No channel bleeds into the next. */
    CHECK_EQ(dx_theme_from_fg(0x010101u).dim, 0u);
}

TEST(ticks_since)
{
    CHECK_EQ(dx_ticks_since(0, 0), 0u);
    CHECK_EQ(dx_ticks_since(0, 0x7fffffffu), 0x7fffffffu);
    CHECK_EQ(dx_ticks_since(0x7fffffffu, 0x7fffffffu), 0u);
    /* Across the wrap, forward and back. */
    CHECK_EQ(dx_ticks_since(0x7ffffff0u, 0x10u), 0x20u);
    CHECK_EQ(dx_ticks_since(0x10u, 0x7ffffff0u), 0x7fffffe0u);
    CHECK_EQ(dx_ticks_since(0x7fffffffu, 0), 1u);
}

TEST(ticks_add)
{
    CHECK_EQ(dx_ticks_add(0, 5), 5u);
    CHECK_EQ(dx_ticks_add(0x7ffffff0u, 0x20), 0x10u);
    CHECK_EQ(dx_ticks_add(0x7fffffffu, 2), 1u);
    /* 0 means "no wake": a wake that lands on 0 moves to 1. */
    CHECK_EQ(dx_ticks_add(0x7fffffffu, 1), 1u);
    CHECK_EQ(dx_ticks_add(0, 0), 1u);
    /* A screen schedules at most a day ahead. */
    CHECK_EQ(dx_ticks_add(0, 0xffffffffu), DX_TICKS_MAX_MS);
}

TEST(ticks_due)
{
    CHECK_INT(dx_ticks_due(0, 0), 1);
    CHECK_INT(dx_ticks_due(0x7fffffffu, 0x7fffffffu), 1);
    CHECK_INT(dx_ticks_due(5, 6), 0);
    CHECK_INT(dx_ticks_due(6, 5), 1);
    /* Across the wrap: a wake just after it is not due before it. */
    CHECK_INT(dx_ticks_due(0x7ffffff0u, 0x10u), 0);
    /* A wake just before the wrap is due just after it. */
    CHECK_INT(dx_ticks_due(0x10u, 0x7ffffff0u), 1);
    /* Up to half the range in the past is due, beyond that is future. */
    CHECK_INT(dx_ticks_due(0x3fffffffu, 0), 1);
    CHECK_INT(dx_ticks_due(0x40000000u, 0), 0);
}

static int tr(uint32_t type, uint32_t code, int32_t value, dx_ui_event_t *out)
{
    dx_event_t ev = { type, code, value };

    return dx_ui_translate(&ev, out);
}

/* One turn on `dial`: the steps, the type and a fresh event of value 0. */
static void check_turn(uint32_t dial, int32_t n, int type, int steps)
{
    dx_ui_event_t e = { -1, 7, 7 };

    CHECK_INT(tr(DX_EV_DIAL, dial, n, &e), steps);
    CHECK_INT(e.type, type);
    CHECK_INT(e.repeat, 0);
    CHECK_INT(e.value, 0);
}

TEST(translate_list_knob)
{
    dx_ui_event_t e;

    check_turn(DX_DIAL_LIST, 1, DX_UI_DOWN, 1);
    check_turn(DX_DIAL_LIST, -1, DX_UI_UP, 1);
    check_turn(DX_DIAL_LIST, 3, DX_UI_DOWN, 3);
    check_turn(DX_DIAL_LIST, -3, DX_UI_UP, 3);
    check_turn(DX_DIAL_LIST, 20, DX_UI_DOWN, DX_TURN_MAX);
    check_turn(DX_DIAL_LIST, INT32_MIN, DX_UI_UP, DX_TURN_MAX);
    CHECK_INT(tr(DX_EV_DIAL, DX_DIAL_LIST, 0, &e), 0);
}

TEST(translate_submenu_wheel)
{
    dx_ui_event_t e;

    check_turn(DX_DIAL_SUB, 1, DX_UI_PAGE_NEXT, 1);
    check_turn(DX_DIAL_SUB, -1, DX_UI_PAGE_PREV, 1);
    check_turn(DX_DIAL_SUB, 3, DX_UI_PAGE_NEXT, 3);
    check_turn(DX_DIAL_SUB, -3, DX_UI_PAGE_PREV, 3);
    check_turn(DX_DIAL_SUB, 20, DX_UI_PAGE_NEXT, DX_TURN_MAX);
    check_turn(DX_DIAL_SUB, INT32_MIN, DX_UI_PAGE_PREV, DX_TURN_MAX);
    CHECK_INT(tr(DX_EV_DIAL, DX_DIAL_SUB, 0, &e), 0);
}

TEST(translate_push)
{
    dx_ui_event_t e;

    CHECK_INT(tr(DX_EV_BUTTON, DX_BTN_PUSH, DX_PRESS_CLICK, &e), 1);
    CHECK_INT(e.type, DX_UI_SELECT);
    CHECK_INT(e.repeat, 0);
    CHECK_INT(e.value, 0);
    CHECK_INT(tr(DX_EV_BUTTON, DX_BTN_PUSH, DX_PRESS_LONG, &e), 1);
    CHECK_INT(e.type, DX_UI_BACK);
    CHECK_INT(e.repeat, 0);
    CHECK_INT(e.value, 0);
    CHECK_INT(tr(DX_EV_BUTTON, DX_BTN_PUSH, DX_PRESS_DOWN, &e), 0);
    CHECK_INT(tr(DX_EV_BUTTON, DX_BTN_PUSH, DX_PRESS_RELEASE, &e), 0);
    CHECK_INT(tr(DX_EV_BUTTON, DX_BTN_PUSH, 4, &e), 0);
    CHECK_INT(tr(DX_EV_BUTTON, 1, DX_PRESS_CLICK, &e), 0);
}

TEST(translate_tuner)
{
    check_turn(DX_DIAL_TUNE, 1, DX_UI_TUNE_UP, 1);
    check_turn(DX_DIAL_TUNE, -2, DX_UI_TUNE_DOWN, 2);
    check_turn(DX_DIAL_TUNE, 20, DX_UI_TUNE_UP, DX_TURN_MAX);
    check_turn(DX_DIAL_TUNE, -20, DX_UI_TUNE_DOWN, DX_TURN_MAX);
}

TEST(translate_drops_the_rest)
{
    dx_ui_event_t e;

    CHECK_INT(tr(DX_EV_SYSTEM, 0, 1, &e), 0);
    CHECK_INT(tr(DX_EV_SYSTEM, 1, 1, &e), 0);
    CHECK_INT(tr(DX_EV_TAPE, 0, 1, &e), 0);
    CHECK_INT(tr(7, 0, 1, &e), 0);
    CHECK_INT(tr(DX_EV_DIAL, 3, 1, &e), 0);
    CHECK_INT(tr(DX_EV_NONE, 0, 0, &e), 0);
}

TEST(translate_mode)
{
    dx_ui_event_t e;

    CHECK_INT(tr(DX_EV_MODE, 0, 3, &e), 1);
    CHECK_INT(e.type, DX_UI_MODE);
    CHECK_INT(e.repeat, 0);
    CHECK_INT(e.value, 3);
    /* The shell judges the value: it passes as it is. */
    CHECK_INT(tr(DX_EV_MODE, 0, 9, &e), 1);
    CHECK_INT(e.value, 9);
    CHECK_INT(tr(DX_EV_MODE, 0, -1, &e), 1);
    CHECK_INT(e.type, DX_UI_MODE);
    CHECK_INT(e.value, -1);
}

static int snd(int type, int repeat, unsigned result, int changed)
{
    dx_ui_event_t e = { type, repeat, 0 };

    return dx_ui_sound_for(&e, result, changed);
}

TEST(sound_for_outcome)
{
    const unsigned hd = DX_UI_HANDLED | DX_UI_DIRTY;

    CHECK_INT(snd(DX_UI_MODE, 0, DX_UI_IGNORED, 1), DX_SND_MOVE);
    CHECK_INT(snd(DX_UI_PAGE_PREV, 0, DX_UI_IGNORED, 1), DX_SND_MOVE);
    CHECK_INT(snd(DX_UI_MODE, 0, DX_UI_IGNORED, 0), DX_SND_NONE);
    CHECK_INT(snd(DX_UI_DOWN, 0, hd, 0), DX_SND_MOVE);
    CHECK_INT(snd(DX_UI_DOWN, 1, hd, 0), DX_SND_MOVE);
    CHECK_INT(snd(DX_UI_DOWN, 0, DX_UI_HANDLED, 0), DX_SND_NONE);
    CHECK_INT(snd(DX_UI_SELECT, 0, DX_UI_HANDLED, 0), DX_SND_SELECT);
    CHECK_INT(snd(DX_UI_BACK, 0, hd, 0), DX_SND_BACK);
    /* Ignored: DENY on a fresh press of a key that goes nowhere. */
    CHECK_INT(snd(DX_UI_DOWN, 0, DX_UI_IGNORED, 0), DX_SND_DENY);
    CHECK_INT(snd(DX_UI_UP, 0, DX_UI_IGNORED, 0), DX_SND_DENY);
    CHECK_INT(snd(DX_UI_SELECT, 0, DX_UI_IGNORED, 0), DX_SND_DENY);
    CHECK_INT(snd(DX_UI_BACK, 0, DX_UI_IGNORED, 0), DX_SND_DENY);
    CHECK_INT(snd(DX_UI_DOWN, 1, DX_UI_IGNORED, 0), DX_SND_NONE);
    /* A page event that goes nowhere denies once, on its fresh detent. */
    CHECK_INT(snd(DX_UI_PAGE_PREV, 0, DX_UI_IGNORED, 0), DX_SND_DENY);
    CHECK_INT(snd(DX_UI_PAGE_NEXT, 0, DX_UI_IGNORED, 0), DX_SND_DENY);
    CHECK_INT(snd(DX_UI_PAGE_PREV, 1, DX_UI_IGNORED, 0), DX_SND_NONE);
    CHECK_INT(snd(DX_UI_PAGE_NEXT, 1, DX_UI_IGNORED, 0), DX_SND_NONE);
    CHECK_INT(snd(DX_UI_PAGE_NEXT, 0, hd, 0), DX_SND_MOVE);
    /* A tuner step that goes nowhere denies once, on its fresh detent. */
    CHECK_INT(snd(DX_UI_TUNE_DOWN, 0, DX_UI_IGNORED, 0), DX_SND_DENY);
    CHECK_INT(snd(DX_UI_TUNE_UP, 0, DX_UI_IGNORED, 0), DX_SND_DENY);
    CHECK_INT(snd(DX_UI_TUNE_DOWN, 1, DX_UI_IGNORED, 0), DX_SND_NONE);
    CHECK_INT(snd(DX_UI_TUNE_UP, 1, DX_UI_IGNORED, 0), DX_SND_NONE);
    CHECK_INT(snd(DX_UI_TUNE_UP, 0, hd, 0), DX_SND_MOVE);
    CHECK_INT(dx_ui_sound_table(snd(DX_UI_TUNE_UP, 0, hd, 0), hd, 0), -1);
}

static void no_row(void *user, int index, dx_row_t *out)
{
    (void)user;
    (void)index;
    (void)out;
}

TEST(row_move_plays_scroll_on_full)
{
    dx_ui_event_t down = { DX_UI_DOWN, 0, 0 };
    dx_ui_event_t up = { DX_UI_UP, 0, 0 };
    const unsigned hd = DX_UI_HANDLED | DX_UI_DIRTY;
    dx_list_t l;
    unsigned r;

    dx_list_init(&l, 2, 2, no_row, NULL, 0);
    /* A row move sets the flag and maps to the scroll table. */
    r = dx_list_event(&l, &down);
    CHECK_INT(r, hd | DX_UI_ROW_MOVED);
    CHECK_INT(dx_ui_sound_table(dx_ui_sound_for(&down, r, 0), r, 0), DX_SFX_ID_SCROLL);
    /* The end of the list changes nothing: no flag, a deny tone. */
    r = dx_list_event(&l, &down);
    CHECK_INT(r & DX_UI_ROW_MOVED, 0);
    CHECK_INT(dx_ui_sound_for(&down, r, 0), DX_SND_DENY);
    CHECK_INT(dx_ui_sound_table(DX_SND_DENY, r, 0), -1);
    /* A value change or a volume step keeps the move tone. */
    CHECK_INT(dx_ui_sound_for(&up, hd, 0), DX_SND_MOVE);
    CHECK_INT(dx_ui_sound_table(DX_SND_MOVE, hd, 0), -1);
    /* A mode change plays the mode table, flag or not. */
    CHECK_INT(dx_ui_sound_table(DX_SND_MOVE, hd | DX_UI_ROW_MOVED, 1), DX_SFX_ID_MODE);
    CHECK_INT(dx_ui_sound_table(DX_SND_SELECT, DX_UI_HANDLED, 0), DX_SFX_ID_SELECT);
}

TEST(sound_for_a_mode_event)
{
    CHECK_INT(snd(DX_UI_MODE, 0, DX_UI_IGNORED, 1), DX_SND_MOVE);
    CHECK_INT(snd(DX_UI_MODE, 0, DX_UI_IGNORED, 0), DX_SND_NONE);
}

TEST(sound_table_for_every_event)
{
    static const int types[] = {
        DX_UI_UP,     DX_UI_DOWN, DX_UI_PAGE_PREV, DX_UI_PAGE_NEXT,  DX_UI_SELECT,
        DX_UI_BACK,   DX_UI_MODE, DX_UI_TUNE_DOWN, DX_UI_TUNE_UP,
    };
    const unsigned hd = DX_UI_HANDLED | DX_UI_DIRTY;
    unsigned t;
    int i;
    int changed;

    /* Each event and result: the tone of today, and the one table of FULL. */
    for (i = 0; i < (int)(sizeof(types) / sizeof(types[0])); i++) {
        for (changed = 0; changed <= 1; changed++) {
            for (t = 0; t < 32u; t++) {
                dx_ui_event_t e = { types[i], 0, 0 };
                int s = dx_ui_sound_for(&e, t, changed);
                int want = -1;

                if (s == DX_SND_MOVE) {
                    want = changed                 ? DX_SFX_ID_MODE
                           : (t & DX_UI_TAB_MOVED) ? DX_SFX_ID_TAB
                           : (t & DX_UI_ROW_MOVED) ? DX_SFX_ID_SCROLL
                                                   : -1;
                } else if (s == DX_SND_SELECT) {
                    want = DX_SFX_ID_SELECT;
                } else if (s == DX_SND_BACK) {
                    want = DX_SFX_ID_HIGHLIGHT;
                }
                CHECK_INT(dx_ui_sound_table(s, t, changed), want);
            }
        }
    }
    /* Every pair: mode, then tab, then row, then the move tone. */
    CHECK_INT(dx_ui_sound_table(DX_SND_MOVE, hd | DX_UI_TAB_MOVED | DX_UI_ROW_MOVED, 1), DX_SFX_ID_MODE);
    CHECK_INT(dx_ui_sound_table(DX_SND_MOVE, hd | DX_UI_TAB_MOVED, 1), DX_SFX_ID_MODE);
    CHECK_INT(dx_ui_sound_table(DX_SND_MOVE, hd | DX_UI_ROW_MOVED, 1), DX_SFX_ID_MODE);
    CHECK_INT(dx_ui_sound_table(DX_SND_MOVE, hd, 1), DX_SFX_ID_MODE);
    CHECK_INT(dx_ui_sound_table(DX_SND_MOVE, hd | DX_UI_TAB_MOVED | DX_UI_ROW_MOVED, 0), DX_SFX_ID_TAB);
    CHECK_INT(dx_ui_sound_table(DX_SND_MOVE, hd | DX_UI_TAB_MOVED, 0), DX_SFX_ID_TAB);
    CHECK_INT(dx_ui_sound_table(DX_SND_MOVE, hd | DX_UI_ROW_MOVED, 0), DX_SFX_ID_SCROLL);
    CHECK_INT(dx_ui_sound_table(DX_SND_MOVE, hd, 0), -1);
    /* Deny keeps its tone with any flag. */
    CHECK_INT(dx_ui_sound_table(DX_SND_DENY, DX_UI_TAB_MOVED | DX_UI_ROW_MOVED, 1), -1);
    CHECK_INT(dx_ui_sound_table(DX_SND_NONE, DX_UI_TAB_MOVED | DX_UI_ROW_MOVED, 1), -1);
}

TEST(subtab_move_plays_tab_on_full)
{
    static const char *const labels[3] = { "WEAPONS", "APPAREL", "AID" };
    dx_ui_event_t left = { DX_UI_PAGE_PREV, 0, 0 };
    dx_ui_event_t right = { DX_UI_PAGE_NEXT, 0, 0 };
    dx_subtabs_t st;
    unsigned r;

    dx_subtabs_init(&st, labels, 3);
    /* LEFT at the first lands on the last: a sub-tab move too. */
    r = dx_subtabs_event(&st, &left);
    CHECK_INT(r, DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_TAB_MOVED);
    CHECK_INT(st.active, 2);
    CHECK_INT(dx_ui_sound_table(dx_ui_sound_for(&left, r, 0), r, 0), DX_SFX_ID_TAB);
    /* An INV category change is a sub-tab move: tab, not scroll. */
    r = dx_subtabs_event(&st, &right);
    CHECK_INT(r, DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_TAB_MOVED);
    CHECK_INT(dx_ui_sound_table(dx_ui_sound_for(&right, r, 0), r, 0), DX_SFX_ID_TAB);
    r = dx_subtabs_event(&st, &left);
    CHECK_INT(dx_ui_sound_table(dx_ui_sound_for(&left, r, 0), r, 0), DX_SFX_ID_TAB);
}

TEST(sound_plays_tone)
{
    fake_reset();
    dx_ui_sound(DX_SND_NONE);
    dx_ui_sound(99);
    CHECK_INT(fake.tone_count, 0);
    dx_ui_sound(DX_SND_MOVE);
    dx_ui_sound(DX_SND_DENY);
    CHECK_INT(fake.tone_count, 2);
    /* DENY is lower and longer than MOVE. */
    CHECK(fake.tones[1][0] < fake.tones[0][0]);
    CHECK(fake.tones[1][1] > fake.tones[0][1]);
}

TEST(sound_off_and_blocked)
{
    fake_reset();
    dx_ui_sound_enable(0);
    dx_ui_sound(DX_SND_MOVE);
    CHECK_INT(fake.tone_count, 0);
    dx_ui_sound_enable(1);
    dx_ui_sound_block(1);
    dx_ui_sound(DX_SND_MOVE);
    CHECK_INT(fake.tone_count, 0);
    dx_ui_sound_block(0);
    dx_ui_sound(DX_SND_MOVE);
    CHECK_INT(fake.tone_count, 1);
}

TEST(itoa)
{
    char b[12];

    dx_itoa(0, b);
    CHECK_STR(b, "0");
    dx_itoa(120, b);
    CHECK_STR(b, "120");
    dx_itoa(-45, b);
    CHECK_STR(b, "-45");
    CHECK_INT(dx_itoa(INT32_MIN, b), 11);
    CHECK_STR(b, "-2147483648");
}

TEST(text_cut)
{
    dx_ctx_t c;

    fake_reset();
    c = fake_ctx();
    CHECK_INT(dx_text_cut(&c, 0, 0, "ABCDEF", 6, fake.theme.fg, DX_COLOR_NONE), 6);
    CHECK_INT(dx_text_cut(&c, 0, 0, "ABCDEFG", 6, fake.theme.fg, DX_COLOR_NONE), 6);
    CHECK_INT(dx_text_cut(&c, 0, 0, "AB", 0, fake.theme.fg, DX_COLOR_NONE), 0);
    CHECK_STR(fake.draws, "text 0 0 \"ABCDEF\" fg none s1\n"
                          "text 0 0 \"ABCDE~\" fg none s1\n");
}

TEST(is_back)
{
    static const int yes[] = { DX_UI_BACK };
    static const int no[] = { DX_UI_UP,     DX_UI_DOWN,   DX_UI_PAGE_PREV,
                              DX_UI_PAGE_NEXT, DX_UI_SELECT, DX_UI_MODE,
                              DX_UI_TUNE_DOWN, DX_UI_TUNE_UP };
    unsigned i;
    int rep;

    for (rep = 0; rep <= 1; rep++) {
        for (i = 0; i < sizeof(yes) / sizeof(yes[0]); i++) {
            dx_ui_event_t ev = { yes[i], rep, 0 };

            CHECK(dx_ui_is_back(&ev));
        }
        for (i = 0; i < sizeof(no) / sizeof(no[0]); i++) {
            dx_ui_event_t ev = { no[i], rep, -1 };

            CHECK(!dx_ui_is_back(&ev));
        }
    }
}

/* ---- The held-key rule ---------------------------------------------------- */

static int swallowed(dx_latch_t *l, int type, int repeat)
{
    dx_ui_event_t ev = { type, repeat, 0 };

    return dx_latch_swallow(l, &ev);
}

static void noted(dx_latch_t *l, int type, int repeat, unsigned result, int tab_changed)
{
    dx_ui_event_t ev = { type, repeat, 0 };

    dx_latch_note(l, &ev, result, tab_changed);
}

TEST(latch_swallows_the_repeats_of_a_level_change)
{
    const unsigned level = DX_UI_HANDLED | DX_UI_DIRTY | DX_UI_LEVEL;
    dx_latch_t l;

    dx_latch_init(&l);
    /* No level change: repeats go through. */
    CHECK_INT(swallowed(&l, DX_UI_DOWN, 0), 0);
    noted(&l, DX_UI_DOWN, 0, DX_UI_HANDLED | DX_UI_DIRTY, 0);
    CHECK_INT(swallowed(&l, DX_UI_DOWN, 1), 0);
    /* A press that closes a level: its repeats are dropped. */
    CHECK_INT(swallowed(&l, DX_UI_PAGE_PREV, 0), 0);
    noted(&l, DX_UI_PAGE_PREV, 0, level, 0);
    CHECK_INT(swallowed(&l, DX_UI_PAGE_PREV, 1), 1);
    CHECK_INT(swallowed(&l, DX_UI_PAGE_PREV, 1), 1);
    /* Only that key's. */
    CHECK_INT(swallowed(&l, DX_UI_UP, 1), 0);
    /* A fresh event of any key ends it. */
    CHECK_INT(swallowed(&l, DX_UI_DOWN, 0), 0);
    CHECK_INT(swallowed(&l, DX_UI_PAGE_PREV, 1), 0);
    /* A tab change latches as well. */
    CHECK_INT(swallowed(&l, DX_UI_PAGE_NEXT, 0), 0);
    noted(&l, DX_UI_PAGE_NEXT, 0, DX_UI_IGNORED, 1);
    CHECK_INT(swallowed(&l, DX_UI_PAGE_NEXT, 1), 1);
    CHECK_INT(swallowed(&l, DX_UI_SELECT, 0), 0);
    CHECK_INT(swallowed(&l, DX_UI_PAGE_NEXT, 1), 0);
}

TEST(latch_ignores_repeats)
{
    dx_latch_t l;

    dx_latch_init(&l);
    /* A repeat that changed the level does not latch: only a press. */
    noted(&l, DX_UI_SELECT, 1, DX_UI_HANDLED | DX_UI_LEVEL, 0);
    CHECK_INT(swallowed(&l, DX_UI_SELECT, 1), 0);
    CHECK_INT(l.on, 0);
}

TEST(turn_gives_the_direction)
{
    static const int none[] = { DX_UI_PAGE_PREV, DX_UI_PAGE_NEXT, DX_UI_SELECT, DX_UI_BACK,
                                DX_UI_MODE,      DX_UI_TUNE_DOWN, DX_UI_TUNE_UP };
    unsigned i;
    int rep;

    for (rep = 0; rep <= 1; rep++) {
        dx_ui_event_t down = { DX_UI_DOWN, rep, 0 };
        dx_ui_event_t up = { DX_UI_UP, rep, 0 };

        CHECK_EQ(dx_ui_turn(&down), 1);
        CHECK_EQ(dx_ui_turn(&up), -1);
        for (i = 0; i < sizeof(none) / sizeof(none[0]); i++) {
            dx_ui_event_t ev = { none[i], rep, 0 };

            CHECK_EQ(dx_ui_turn(&ev), 0);
        }
    }
}
