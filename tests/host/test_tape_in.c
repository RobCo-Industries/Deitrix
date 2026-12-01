/* The slot service reads the tape that went in: the count of its items,
 * its label with the heading, the order and the start item. */
#include "rc_test.h"

#include <string.h>

#include "fake_platform.h"
#include "services/services.h"

#define CHECK_INT(a, b) CHECK_EQ((int64_t)(a), (int64_t)(b))

static const char LABEL[] = "version = 1\n"
                            "\n"
                            "[tape]\n"
                            "start = INTRO.HTP\n"
                            "\n"
                            "[items]\n"
                            "1 = INTRO.HTP\n"
                            "2 = SIDE_A.HTP\n"
                            "3 = SIDE_B.HTP\n";

static unsigned flags;

static uint32_t tick(uint32_t now)
{
    flags = 0;
    return dx_service_tapes.tick(now, &flags);
}

static void start(void)
{
    fake_reset();
    fake.sysinfo.hw_flags = DX_HW_TAPE;
    dx_service_tapes.init(0);
}

/* The slot reports `bits`, and the service ticks once. */
static void slot_change(uint32_t bits)
{
    fake.holo_events = bits;
    tick(0);
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void audio(const char *file)
{
    fake_add_item(file, DX_HOLO_AUDIO, file, 1, DX_RATE_LO, 0, 8000);
}

/* The label of the spec and the three audio items it names. */
static uint8_t *labelled_tape(const char *title, const char *ini)
{
    uint8_t *b = fake_add_label(title, ini);

    audio("SIDE_B.HTP");
    audio("SIDE_A.HTP");
    audio("INTRO.HTP");
    return b;
}

static int logged(const char *line)
{
    return strstr(fake.log, line) != NULL;
}

TEST(the_count_in_the_notice)
{
    start();
    slot_change(DX_HOLO_EV_INSERTED);
    CHECK_STR(dx_tapes_notice(), DX_TAPES_IN);
    CHECK(logged("deitrix: tape in items=0 label=none start=-\n"));
    start();
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    slot_change(DX_HOLO_EV_INSERTED);
    CHECK_STR(dx_tapes_notice(), "Tape loaded. 1 item.");
    CHECK(logged("deitrix: tape in items=1 label=none start=S.HTP\n"));
    start();
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    fake_add_slot_holo("T.HTP", DX_HOLO_GAME, "T");
    slot_change(DX_HOLO_EV_INSERTED);
    CHECK_STR(dx_tapes_notice(), "Tape loaded. 2 items.");
    CHECK(logged("deitrix: tape in items=2 label=none start=-\n"));
    CHECK_INT(fake.holo_open_count, 0);
}

/* Two tapes in a row inside the notice time: each notice keeps its own
 * count, the one on screen and the one that waits. */
TEST(each_notice_keeps_its_count)
{
    start();
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    slot_change(DX_HOLO_EV_INSERTED);
    CHECK_STR(dx_tapes_notice(), "Tape loaded. 1 item.");
    fake_add_slot_holo("T.HTP", DX_HOLO_GAME, "T");
    fake.holo_events = DX_HOLO_EV_REMOVED | DX_HOLO_EV_INSERTED;
    tick(1000);
    CHECK_STR(dx_tapes_notice(), "Tape loaded. 1 item.");
    tick(3000);
    CHECK_STR(dx_tapes_notice(), "Tape slot: card removed.");
    tick(6000);
    CHECK_STR(dx_tapes_notice(), "Tape loaded. 2 items.");
}

TEST(hidden_items_are_not_counted)
{
    start();
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    fake_add_slot_holo("D.HTP", DX_HOLO_DATA, "");
    fake_add_holo("A.HTP", DX_HOLO_GAME, "A", NULL);
    fake_add_holo("B.HTP", DX_HOLO_AUDIO, "B", NULL);
    slot_change(DX_HOLO_EV_INSERTED);
    CHECK_STR(dx_tapes_notice(), "Tape loaded. 1 item.");
}

TEST(a_label_gives_heading_order_and_start)
{
    const dx_tape_label_t *l;

    start();
    labelled_tape("Field journal", LABEL);
    slot_change(DX_HOLO_EV_INSERTED);
    CHECK_STR(dx_tapes_heading(), "Field journal");
    l = dx_tapes_label();
    CHECK(l != NULL);
    if (l != NULL) {
        CHECK_STR(l->start, "INTRO.HTP");
        CHECK_STR(l->order[0], "INTRO.HTP");
        CHECK_STR(l->order[1], "SIDE_A.HTP");
        CHECK_STR(l->order[2], "SIDE_B.HTP");
    }
    CHECK_STR(dx_tapes_notice(), "Tape loaded. 3 items.");
    CHECK(logged("deitrix: tape in items=3 label=ok start=INTRO.HTP\n"));
    CHECK_INT(fake.holo_open_count, 1);
    CHECK_INT(fake.handles_open, 0);
    CHECK_INT(dx_tapes_inserts(), 1);
}

TEST(a_label_with_no_title_has_no_heading)
{
    start();
    labelled_tape("", LABEL);
    slot_change(DX_HOLO_EV_INSERTED);
    CHECK(dx_tapes_heading() == NULL);
    CHECK(dx_tapes_label() != NULL);
}

TEST(a_label_on_the_boot_card_is_no_label)
{
    uint8_t *b;

    start();
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    b = fake_add_item("TAPE.HTP", DX_HOLO_LABEL, "Field journal", 0, 0, 0, sizeof(LABEL) - 1);
    memcpy(b + 0x140, LABEL, sizeof(LABEL) - 1);
    fake_item_seal(b);
    slot_change(DX_HOLO_EV_INSERTED);
    CHECK(dx_tapes_heading() == NULL);
    CHECK(dx_tapes_label() == NULL);
    CHECK_INT(fake.holo_open_count, 0);
    CHECK(logged("deitrix: tape in items=1 label=none start=S.HTP\n"));
}

TEST(a_kind_5_item_of_another_name_is_no_label)
{
    start();
    fake_add_item("OTHER.HTP", DX_HOLO_LABEL, "Field journal", 1, 0, 0, 16);
    fake_add_slot_holo("S.HTP", DX_HOLO_GAME, "S");
    fake_add_slot_holo("T.HTP", DX_HOLO_GAME, "T");
    slot_change(DX_HOLO_EV_INSERTED);
    CHECK(dx_tapes_heading() == NULL);
    CHECK_INT(fake.holo_open_count, 0);
    CHECK(logged("deitrix: tape in items=2 label=none start=-\n"));
}

TEST(a_bad_label_keeps_its_title)
{
    int i;

    for (i = 0; i < 7; i++) {
        uint8_t *b;

        start();
        if (i == 0) {
            b = fake_add_label("Field journal", "version = 2\n[tape]\nstart = SIDE_A.HTP\n");
        } else if (i == 1) {
            b = fake_add_label("Field journal", "version = 1\n[tape]\nstart\n");
        } else {
            b = fake_add_label("Field journal", LABEL);
        }
        audio("SIDE_A.HTP");
        audio("SIDE_B.HTP");
        if (i == 2) {
            b[0x128] = 1; /* a format this ROM does not know */
            fake_item_seal(b);
        } else if (i == 3) {
            put32(b + 0x124, 0);
            fake_item_seal(b);
        } else if (i == 4) {
            /* start = JNTRO.HTP still parses: only the CRC refuses it. */
            b[0x140 + (strstr(LABEL, "INTRO.HTP\n") - LABEL)] = 'J';
        } else if (i == 5) {
            fake.holo_open_rc = DX_EIO;
        } else if (i == 6) {
            fake.read_fail = 1;
        }
        slot_change(DX_HOLO_EV_INSERTED);
        CHECK_STR(dx_tapes_heading(), "Field journal");
        CHECK(dx_tapes_label() == NULL);
        CHECK(logged("deitrix: tape in items=2 label=title start=-\n"));
        CHECK_INT(fake.handles_open, 0);
    }
}

TEST(a_later_offset_in_a_small_file)
{
    uint32_t n = sizeof(LABEL) - 1;
    uint8_t *b;

    start();
    b = fake_add_item("TAPE.HTP", DX_HOLO_LABEL, "Field journal", 1, 0, 0, n + 16);
    memcpy(b + 0x150, LABEL, n);
    put32(b + 0x120, 0x150);
    put32(b + 0x124, n);
    fake_item_seal(b);
    audio("SIDE_A.HTP");
    audio("INTRO.HTP");
    slot_change(DX_HOLO_EV_INSERTED);
    CHECK(dx_tapes_label() != NULL);
    CHECK(logged("deitrix: tape in items=2 label=ok start=INTRO.HTP\n"));
}

TEST(a_large_file_is_read_through_the_data_block)
{
    uint32_t n = sizeof(LABEL) - 1;
    uint8_t *b;
    int seeks;

    start();
    b = fake_add_item("TAPE.HTP", DX_HOLO_LABEL, "Field journal", 1, 0, 0, 4000);
    memcpy(b + 0x800, LABEL, n);
    put32(b + 0x120, 0x800);
    put32(b + 0x124, n);
    audio("SIDE_A.HTP");
    audio("INTRO.HTP");
    seeks = fake.seek_count;
    slot_change(DX_HOLO_EV_INSERTED);
    CHECK(dx_tapes_label() != NULL);
    CHECK_INT(fake.seek_count, seeks + 1);
    CHECK_INT(fake.handles_open, 0);
}

TEST(a_pull_and_a_bad_card_forget_the_tape)
{
    start();
    labelled_tape("Field journal", LABEL);
    slot_change(DX_HOLO_EV_INSERTED);
    CHECK(dx_tapes_heading() != NULL);
    slot_change(DX_HOLO_EV_REMOVED);
    CHECK(dx_tapes_heading() == NULL);
    CHECK(dx_tapes_label() == NULL);
    slot_change(DX_HOLO_EV_INSERTED);
    CHECK(dx_tapes_label() != NULL);
    slot_change(DX_HOLO_EV_BAD);
    CHECK(dx_tapes_heading() == NULL);
    CHECK(dx_tapes_label() == NULL);
}

TEST(a_listing_error_keeps_the_plain_notice)
{
    start();
    fake.holo_list_rc = DX_EIO;
    slot_change(DX_HOLO_EV_INSERTED);
    CHECK_STR(dx_tapes_notice(), DX_TAPES_IN);
    CHECK(logged("deitrix: tape in items=-5 label=none start=-\n"));
    CHECK(dx_tapes_heading() == NULL);
}

TEST(inserts_count_each_tape)
{
    start();
    slot_change(DX_HOLO_EV_INSERTED);
    slot_change(DX_HOLO_EV_REMOVED);
    slot_change(DX_HOLO_EV_INSERTED);
    CHECK_INT(dx_tapes_inserts(), 2);
    dx_service_tapes.init(0);
    CHECK_INT(dx_tapes_inserts(), 0);
}

TEST(zz_no_leaks)
{
    fake_reset();
    CHECK_INT(fake_live_blocks(), 0);
}
