/* The rules of a tape: visible items, the start item, the label and the
 * order of the list. */
#include "rc_test.h"
#include "tfmt.h"

#include <string.h>

#include "model/tape.h"
#include "platform/platform.h"

#define CHECK_INT(a, b) CHECK_EQ((int64_t)(a), (int64_t)(b))

static dx_holo_t rows[8];

/* One row of a listing. */
static dx_holo_t row(const char *file, int kind, int slot)
{
    dx_holo_t h;

    memset(&h, 0, sizeof(h));
    tfmt(h.file, sizeof(h.file), "%s", file);
    h.kind = (uint8_t)kind;
    h.slot = (uint8_t)slot;
    tfmt(h.title, sizeof(h.title), "%s", file);
    h.title[0] = (char)(h.title[0] | 0x20);
    h.has_icon = (uint8_t)(slot + 1);
    h.icon[0] = (uint8_t)kind;
    h.icon[1] = (uint8_t)file[0];
    return h;
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

/* The fields dx_tape_label_head reads, in 320 zero bytes. */
static void head(uint8_t *buf, uint32_t kind, uint32_t file_size, uint32_t offset, uint32_t size,
                 uint32_t format)
{
    memset(buf, 0, DX_TAPE_HEAD);
    put32(buf + 0x48, kind);
    put32(buf + 0x34, file_size);
    put32(buf + 0x120, offset);
    put32(buf + 0x124, size);
    buf[0x128] = (uint8_t)format;
    buf[0x129] = (uint8_t)(format >> 8);
}

static dx_tape_label_t label;

static void label_start(const char *start)
{
    memset(&label, 0, sizeof(label));
    tfmt(label.start, sizeof(label.start), "%s", start);
}

static const char SPEC_LABEL[] = "version = 1\n"
                                 "\n"
                                 "[tape]\n"
                                 "start = INTRO.HTP\n"
                                 "\n"
                                 "[items]\n"
                                 "1 = INTRO.HTP\n"
                                 "2 = SIDE_A.HTP\n"
                                 "3 = SIDE_B.HTP\n";

static int parse(const char *text)
{
    return dx_tape_label_parse(&label, text, (uint32_t)strlen(text));
}

static int label_empty(void)
{
    static const dx_tape_label_t zero;

    return memcmp(&label, &zero, sizeof(label)) == 0;
}

TEST(visible_items)
{
    static const int shown[] = { 0, 1, 3, 4, 6, 255 };
    int i;

    CHECK_INT(dx_tape_shown(2), 0);
    CHECK_INT(dx_tape_shown(5), 0);
    for (i = 0; i < (int)(sizeof(shown) / sizeof(shown[0])); i++) {
        CHECK_INT(dx_tape_shown(shown[i]), 1);
    }
    for (i = 0; i < 256; i++) {
        CHECK_INT(dx_tape_program(i), i == 0 || i == 1);
        CHECK_INT(dx_tape_known(i), i == 0 || i == 1 || i == 3 || i == 4);
    }
    rows[0] = row("GAME.HTP", DX_HOLO_GAME, 1);
    rows[1] = row("DATA.HTP", DX_HOLO_DATA, 1);
    rows[2] = row("TAPE.HTP", DX_HOLO_LABEL, 1);
    rows[3] = row("ODD.HTP", 9, 1);
    rows[4] = row("BOOT1.HTP", DX_HOLO_GAME, 0);
    rows[5] = row("BOOT2.HTP", DX_HOLO_AUDIO, 0);
    CHECK_INT(dx_tape_count(rows, 6), 2);
}

TEST(one_visible_item_starts)
{
    rows[0] = row("GAME.HTP", DX_HOLO_GAME, 1);
    CHECK_INT(dx_tape_start(rows, 1, NULL), 0);
    /* Program data and a label beside the game. */
    rows[0] = row("DATA.HTP", DX_HOLO_DATA, 1);
    rows[1] = row("TAPE.HTP", DX_HOLO_LABEL, 1);
    rows[2] = row("GAME.HTP", DX_HOLO_GAME, 1);
    CHECK_INT(dx_tape_start(rows, 3, NULL), 2);
    /* Two boot card rows change nothing. */
    rows[3] = row("BOOT1.HTP", DX_HOLO_GAME, 0);
    rows[4] = row("BOOT2.HTP", DX_HOLO_AUDIO, 0);
    CHECK_INT(dx_tape_start(rows, 5, NULL), 2);
    rows[0] = row("SONG.HTP", DX_HOLO_AUDIO, 1);
    rows[1] = row("BOOT1.HTP", DX_HOLO_GAME, 0);
    CHECK_INT(dx_tape_start(rows, 1, NULL), 0);
    CHECK_INT(dx_tape_start(rows, 2, NULL), 0);
    rows[0] = row("BOOK.HTP", DX_HOLO_TEXT, 1);
    CHECK_INT(dx_tape_start(rows, 2, NULL), 0);
}

TEST(an_unknown_kind_never_starts)
{
    rows[0] = row("ODD.HTP", 9, 1);
    CHECK_INT(dx_tape_start(rows, 1, NULL), -1);
    rows[0] = row("GAME.HTP", DX_HOLO_GAME, 1);
    rows[1] = row("ODD.HTP", 9, 1);
    rows[2] = row("TAPE.HTP", DX_HOLO_LABEL, 1);
    label_start("ODD.HTP");
    CHECK_INT(dx_tape_start(rows, 3, &label), -1);
}

TEST(several_items_need_the_label)
{
    rows[0] = row("SIDE_A.HTP", DX_HOLO_AUDIO, 1);
    rows[1] = row("DATA.HTP", DX_HOLO_DATA, 1);
    rows[2] = row("SIDE_B.HTP", DX_HOLO_AUDIO, 1);
    rows[3] = row("TAPE.HTP", DX_HOLO_LABEL, 1);
    rows[4] = row("BOOT.HTP", DX_HOLO_AUDIO, 0);
    CHECK_INT(dx_tape_start(rows, 5, NULL), -1);
    label_start("");
    CHECK_INT(dx_tape_start(rows, 5, &label), -1);
    label_start("side_b.htp");
    CHECK_INT(dx_tape_start(rows, 5, &label), 2);
    label_start("SIDE_C.HTP");
    CHECK_INT(dx_tape_start(rows, 5, &label), -1);
    label_start("DATA.HTP");
    CHECK_INT(dx_tape_start(rows, 5, &label), -1);
    label_start("TAPE.HTP");
    CHECK_INT(dx_tape_start(rows, 5, &label), -1);
    label_start("BOOT.HTP");
    CHECK_INT(dx_tape_start(rows, 5, &label), -1);
}

TEST(nothing_on_the_tape)
{
    rows[0] = row("BOOT.HTP", DX_HOLO_GAME, 0);
    CHECK_INT(dx_tape_start(rows, 1, NULL), -1);
    rows[0] = row("DATA.HTP", DX_HOLO_DATA, 1);
    CHECK_INT(dx_tape_start(rows, 1, NULL), -1);
    CHECK_INT(dx_tape_start(rows, 0, NULL), -1);
}

TEST(the_label_row)
{
    rows[0] = row("GAME.HTP", DX_HOLO_GAME, 1);
    rows[1] = row("TAPE.HTP", DX_HOLO_LABEL, 1);
    CHECK_INT(dx_tape_label_row(rows, 2), 1);
    rows[1] = row("tape.htp", DX_HOLO_LABEL, 1);
    CHECK_INT(dx_tape_label_row(rows, 2), 1);
    rows[1] = row("TAPE.HTP", DX_HOLO_LABEL, 0);
    CHECK_INT(dx_tape_label_row(rows, 2), -1);
    rows[1] = row("OTHER.HTP", DX_HOLO_LABEL, 1);
    CHECK_INT(dx_tape_label_row(rows, 2), -1);
    rows[1] = row("TAPE.HTP", DX_HOLO_TEXT, 1);
    CHECK_INT(dx_tape_label_row(rows, 2), -1);
}

static void four_rows(void)
{
    rows[0] = row("SIDE_B.HTP", DX_HOLO_AUDIO, 1);
    rows[1] = row("SIDE_A.HTP", DX_HOLO_AUDIO, 1);
    rows[2] = row("INTRO.HTP", DX_HOLO_AUDIO, 1);
    rows[3] = row("BEACON.HTP", DX_HOLO_GAME, 0);
}

static int order_is(const char *a, const char *b, const char *c, const char *d)
{
    return strcmp(rows[0].file, a) == 0 && strcmp(rows[1].file, b) == 0 &&
           strcmp(rows[2].file, c) == 0 && strcmp(rows[3].file, d) == 0;
}

TEST(order_follows_the_label)
{
    dx_holo_t intro;

    four_rows();
    intro = rows[2];
    memset(&label, 0, sizeof(label));
    tfmt(label.order[0], sizeof(label.order[0]), "%s", "INTRO.HTP");
    tfmt(label.order[1], sizeof(label.order[1]), "%s", "SIDE_A.HTP");
    tfmt(label.order[2], sizeof(label.order[2]), "%s", "SIDE_B.HTP");
    dx_tape_order(rows, 4, &label);
    CHECK(order_is("INTRO.HTP", "SIDE_A.HTP", "SIDE_B.HTP", "BEACON.HTP"));
    /* Every field moved with its row. */
    CHECK(memcmp(&rows[0], &intro, sizeof(intro)) == 0);
    CHECK_STR(rows[1].title, "sIDE_A.HTP");
    CHECK_INT(rows[3].slot, 0);
    CHECK_INT(rows[3].icon[1], 'B');
}

TEST(order_with_gaps_and_misses)
{
    four_rows();
    memset(&label, 0, sizeof(label));
    tfmt(label.order[1], sizeof(label.order[1]), "%s", "SIDE_A.HTP");
    tfmt(label.order[8], sizeof(label.order[8]), "%s", "NOPE.HTP");
    dx_tape_order(rows, 4, &label);
    CHECK(order_is("SIDE_A.HTP", "SIDE_B.HTP", "INTRO.HTP", "BEACON.HTP"));
    /* A name twice places its row once. */
    four_rows();
    memset(&label, 0, sizeof(label));
    tfmt(label.order[0], sizeof(label.order[0]), "%s", "INTRO.HTP");
    tfmt(label.order[1], sizeof(label.order[1]), "%s", "INTRO.HTP");
    tfmt(label.order[2], sizeof(label.order[2]), "%s", "SIDE_A.HTP");
    dx_tape_order(rows, 4, &label);
    CHECK(order_is("INTRO.HTP", "SIDE_A.HTP", "SIDE_B.HTP", "BEACON.HTP"));
    /* A boot card row moves nothing. */
    four_rows();
    memset(&label, 0, sizeof(label));
    tfmt(label.order[0], sizeof(label.order[0]), "%s", "BEACON.HTP");
    dx_tape_order(rows, 4, &label);
    CHECK(order_is("SIDE_B.HTP", "SIDE_A.HTP", "INTRO.HTP", "BEACON.HTP"));
    /* NULL and an empty label change nothing. */
    dx_tape_order(rows, 4, NULL);
    CHECK(order_is("SIDE_B.HTP", "SIDE_A.HTP", "INTRO.HTP", "BEACON.HTP"));
    memset(&label, 0, sizeof(label));
    dx_tape_order(rows, 4, &label);
    CHECK(order_is("SIDE_B.HTP", "SIDE_A.HTP", "INTRO.HTP", "BEACON.HTP"));
}

TEST(label_parses)
{
    CHECK_INT(parse(SPEC_LABEL), 1);
    CHECK_STR(label.start, "INTRO.HTP");
    CHECK_STR(label.order[0], "INTRO.HTP");
    CHECK_STR(label.order[1], "SIDE_A.HTP");
    CHECK_STR(label.order[2], "SIDE_B.HTP");
    CHECK_STR(label.order[3], "");
    /* Lower case comes back in upper case, a quoted value works, the
     * last of a repeated key counts, the rest is ignored. */
    CHECK_INT(parse("version = 1\n[tape]\nstart = side_a.htp\nstart = \"#ONE.HTP\"\n"
                    "title = Other\n[more]\n1 = X.HTP\n[items]\n1 = intro.htp\n1 = side_b.htp\n"
                    "colour = green\n"),
              1);
    CHECK_STR(label.start, "#ONE.HTP");
    CHECK_STR(label.order[0], "SIDE_B.HTP");
    CHECK_STR(label.order[1], "");
}

TEST(label_needs_version_1)
{
    CHECK_INT(parse("[tape]\nstart = A.HTP\n"), 0);
    CHECK(label_empty());
    CHECK_INT(parse("version = 2\n[tape]\nstart = A.HTP\n"), 0);
    CHECK(label_empty());
    CHECK_INT(parse("[tape]\nversion = 1\nstart = A.HTP\n"), 0);
    CHECK(label_empty());
    CHECK_INT(parse("version = 1\nversion = 2\n[tape]\nstart = A.HTP\n"), 0);
    CHECK(label_empty());
}

TEST(label_bad_text)
{
    static char text[300];
    static char xs[255];

    CHECK_INT(parse("version = 1\n[tape]\nstart\n"), 0);
    CHECK(label_empty());
    /* A line of 256 bytes. */
    memset(xs, 'x', 254);
    tfmt(text, sizeof(text), "version = 1\n# %s\n", xs);
    CHECK_INT(parse(text), 0);
    CHECK(label_empty());
    memcpy(text, "version = 1\n[tape]\nstart = A.HTP\n", 33);
    text[14] = '\0';
    CHECK_INT(dx_tape_label_parse(&label, text, 33), 0);
    CHECK(label_empty());
}

TEST(label_keys_and_names)
{
    CHECK_INT(parse("version = 1\n[items]\n0 = A.HTP\n01 = B.HTP\n32 = C.HTP\nx = D.HTP\n"
                    "31 = E.HTP\n2 = ABCDEFGHI.HTP\n"),
              1);
    CHECK_STR(label.order[0], "");
    CHECK_STR(label.order[1], "");
    CHECK_STR(label.order[30], "E.HTP");
    CHECK_INT(parse("version = 1\n[tape]\nstart = A.HTP\nstart = ABCDEFGHI.HTP\n"), 1);
    CHECK_STR(label.start, "");
}

TEST(label_head_checks)
{
    static uint8_t buf[DX_TAPE_HEAD];
    uint32_t off = 0, size = 0, file = 0;

    head(buf, DX_HOLO_LABEL, 0x140 + 100, 0x140, 100, 0);
    CHECK_INT(dx_tape_label_head(buf, &off, &size, &file), 1);
    CHECK_INT(off, 0x140);
    CHECK_INT(size, 100);
    CHECK_INT(file, 0x140 + 100);
    head(buf, DX_HOLO_TEXT, 0x140 + 100, 0x140, 100, 0);
    CHECK_INT(dx_tape_label_head(buf, &off, &size, &file), 0);
    head(buf, DX_HOLO_LABEL, 0x140 + 100, 0x140, 100, 1);
    CHECK_INT(dx_tape_label_head(buf, &off, &size, &file), 0);
    head(buf, DX_HOLO_LABEL, 0x140 + 100, 0x13C, 100, 0);
    CHECK_INT(dx_tape_label_head(buf, &off, &size, &file), 0);
    head(buf, DX_HOLO_LABEL, 0x140 + 100, 0x140, 0, 0);
    CHECK_INT(dx_tape_label_head(buf, &off, &size, &file), 0);
    head(buf, DX_HOLO_LABEL, 0x140 + 4000, 0x140, 2049, 0);
    CHECK_INT(dx_tape_label_head(buf, &off, &size, &file), 0);
    head(buf, DX_HOLO_LABEL, 0x140 + 100, 0x140, 101, 0);
    CHECK_INT(dx_tape_label_head(buf, &off, &size, &file), 0);
    head(buf, DX_HOLO_LABEL, 0x340, 0xFFFFFFF0u, 0x200, 0);
    CHECK_INT(dx_tape_label_head(buf, &off, &size, &file), 0);
    head(buf, DX_HOLO_LABEL, 0x150 + 100, 0x150, 100, 0);
    CHECK_INT(dx_tape_label_head(buf, &off, &size, &file), 1);
    CHECK_INT(off, 0x150);
}

TEST(crc_of_an_item)
{
    static uint8_t buf[400], copy[400];
    uint32_t crc;
    int i;

    for (i = 0; i < 400; i++) {
        buf[i] = (uint8_t)(i * 7 + 3);
    }
    memset(buf + 0x3C, 0, 4);
    crc = dx_crc32(buf, sizeof(buf));
    put32(buf + 0x3C, crc);
    memcpy(copy, buf, sizeof(buf));
    CHECK_INT(dx_tape_crc_ok(buf, sizeof(buf)), 1);
    CHECK(memcmp(buf, copy, sizeof(buf)) == 0);
    buf[300] ^= 1;
    CHECK_INT(dx_tape_crc_ok(buf, sizeof(buf)), 0);
}

TEST(results_have_their_lines)
{
    char status[32];

    CHECK_STR(dx_tape_result(42, status, sizeof(status)), "Tape ended, status 42.");
    CHECK_STR(status, "Tape ended, status 42.");
    CHECK_STR(dx_tape_result(0, status, sizeof(status)), "Tape ended, status 0.");
    CHECK_STR(dx_tape_result(DX_EFAULT, status, sizeof(status)), "Tape was stopped by the system.");
    CHECK_STR(dx_tape_result(DX_ENOEXEC, status, sizeof(status)), "Not a holotape.");
    CHECK_STR(dx_tape_result(DX_EIO, status, sizeof(status)), "Card error.");
    CHECK_STR(dx_tape_result(DX_ENOENT, status, sizeof(status)), "Tape not found.");
    CHECK_STR(dx_tape_result(DX_ENODEV, status, sizeof(status)), "Tape pulled while running.");
    CHECK_STR(dx_tape_result(DX_ECANCELED, status, sizeof(status)),
              "Tape ended by the mode selector.");
    CHECK_STR(dx_tape_result(DX_ETIMEDOUT, status, sizeof(status)),
              "Tape stopped: it did not answer.");
    /* It fits where the other lines fit: no longer than the longest. */
    CHECK(strlen(dx_tape_result(DX_ETIMEDOUT, status, sizeof(status))) <=
          strlen("Tape ended by the mode selector."));
    CHECK_STR(dx_tape_result(-99, status, sizeof(status)), "The tape could not start.");
}
