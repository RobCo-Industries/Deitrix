/*
 * The tape slot service, ABI 1.4. At start it reads hw_flags: with no
 * slot, or on a Pip-OS before 1.4, it does nothing at all. With a slot
 * it asks holo_eject_event for the changes on each tick. The shell
 * ticks it after every event, a PIP_EV_TAPE included, and TAPES asks
 * after each launch. Each change counts a generation the TAPES list
 * watches, and queues a notice for the footer.
 *
 * It also holds the tape in the slot, read when it went in: the count
 * of its visible items, the title of its label for the heading, and the
 * label itself when it reads and holds version = 1.
 *
 * A tape that goes in while the ROM is awake starts its start item by
 * itself, when Tape autorun is on: an audio item plays at once, a
 * program runs once the screen shows the frame. A tape that was in at
 * power-on, or that the first report after the screen went off finds,
 * starts nothing. The shell starts the item through dx_tapes_autorun().
 */
#include "services/services.h"

#include "content.h"
#include "model/util.h"
#include "platform/platform.h"

#define LABEL_FILE_MAX (DX_TAPE_HEAD + DX_TAPE_LABEL_MAX) /* the largest label a tool of today builds */

static int slot;           /* the kernel reports a slot */
static uint32_t gen;       /* changes seen */
static dx_notice_q_t notices;

/* The tape in the slot, read when it went in. */
static struct {
    int in;                              /* a tape is in and its listing was read */
    int items;                           /* its visible items */
    char heading[DX_HOLO_TITLE_MAX + 1]; /* the label's title, "" for none */
    int label_ok;                        /* `label` holds a label with version = 1 */
    dx_tape_label_t label;
} tape;
static uint32_t inserts;
static dx_holo_t rows[DX_HOLO_MAX];      /* the listing at the last insert */
static uint8_t file_buf[LABEL_FILE_MAX];

enum { START_NONE, START_AUDIO, START_PROGRAM };

/* The one start that waits for the shell. */
static struct {
    int kind;       /* START_* */
    int said;       /* its "waits" line went out */
    dx_holo_t item; /* a copy of its listing row */
} start;
static int slept;                  /* the screen went off: the next report comes at the wake */
static char focus[DX_NAME83_SIZE];
static char playing[40];           /* "Playing <title>" */
static char ended[32];             /* the result line of a program that started by itself */
/* "Tape loaded. <n> items.", one text per count: the notice queue keeps
 * the pointer, so a text never changes once it is queued. */
static char loaded[DX_HOLO_MAX + 1][32];

int dx_tapes_slot(void)
{
    return slot;
}

uint32_t dx_tapes_gen(void)
{
    return gen;
}

const char *dx_tapes_notice(void)
{
    return dx_notice_current(&notices);
}

static void log_bits(uint32_t bits)
{
    char line[48];
    dx_sb_t sb;

    dx_sb_init(&sb, line, sizeof(line));
    dx_sb_str(&sb, "deitrix: tape slot bits=");
    dx_sb_uint(&sb, bits);
    dx_sb_char(&sb, '\n');
    dx_plat_log(line);
}

static void log_notice(const char *text)
{
    char line[64];
    dx_sb_t sb;

    dx_sb_init(&sb, line, sizeof(line));
    dx_sb_str(&sb, "deitrix: notice ");
    dx_sb_str(&sb, text != NULL ? text : "-");
    dx_sb_char(&sb, '\n');
    dx_plat_log(line);
}

/* Reads until n bytes came, the file ended or a call failed. Returns
 * the bytes read. */
static uint32_t read_all(int32_t fd, uint8_t *buf, uint32_t n)
{
    uint32_t got = 0;

    while (got < n) {
        int32_t r = dx_plat_file_read(fd, buf + got, n - got);

        if (r <= 0) {
            break;
        }
        got += (uint32_t)r;
    }
    return got;
}

/* Opens the label of the tape, checks it and parses it into tape.label.
 * A file of at most LABEL_FILE_MAX bytes is read whole and its CRC
 * checked. A larger one is read through its data block alone. 1 only
 * when the payload parses and holds version = 1. */
static int read_label(void)
{
    uint32_t offset, size, file_size;
    int ok = 0;
    int32_t fd = dx_plat_holo_open(DX_TAPE_LABEL_FILE);

    if (fd < 0) {
        return 0;
    }
    if (read_all(fd, file_buf, DX_TAPE_HEAD) == DX_TAPE_HEAD &&
        dx_tape_label_head(file_buf, &offset, &size, &file_size)) {
        if (file_size <= LABEL_FILE_MAX) {
            uint32_t rest = file_size - DX_TAPE_HEAD;

            ok = read_all(fd, file_buf + DX_TAPE_HEAD, rest) == rest &&
                 dx_tape_crc_ok(file_buf, file_size) &&
                 dx_tape_label_parse(&tape.label, (const char *)file_buf + offset, size);
        } else {
            ok = dx_plat_file_seek(fd, offset) == 0 && read_all(fd, file_buf, size) == size &&
                 dx_tape_label_parse(&tape.label, (const char *)file_buf, size);
        }
    }
    dx_plat_file_close(fd);
    return ok;
}

/* The notice of a tape that went in, with the count of its items. */
static const char *loaded_text(int items)
{
    dx_sb_t sb;

    if (items <= 0) {
        return DX_TAPES_IN;
    }
    if (items > DX_HOLO_MAX) {
        items = DX_HOLO_MAX;
    }
    dx_sb_init(&sb, loaded[items], sizeof(loaded[items]));
    dx_sb_str(&sb, "Tape loaded. ");
    dx_sb_int(&sb, items);
    dx_sb_str(&sb, items == 1 ? " item." : " items.");
    return loaded[items];
}

/* One line with a file name. */
static void log_file(const char *what, const char *file)
{
    char line[64];
    dx_sb_t sb;

    dx_sb_init(&sb, line, sizeof(line));
    dx_sb_str(&sb, what);
    dx_sb_str(&sb, file);
    dx_sb_char(&sb, '\n');
    dx_plat_log(line);
}

/* Drops the start that waits, with its line. */
static void drop_start(void)
{
    if (start.kind != START_NONE) {
        log_file("deitrix: autorun dropped ", start.item.file);
    }
    dx_mem_set(&start, 0, sizeof(start));
}

static void tape_out(void)
{
    dx_mem_set(&tape, 0, sizeof(tape));
    drop_start();
}

/* "Playing " and the item's title, or its file name. A title of more
 * than 29 characters shows its first 28 and "~", so the notice has at
 * most 37 characters and both of its marks stay on screen. */
static const char *playing_text(const dx_holo_t *h)
{
    const char *name = h->title[0] != '\0' ? h->title : h->file;
    uint32_t n = dx_str_len(name);
    dx_sb_t sb;

    dx_sb_init(&sb, playing, sizeof(playing));
    dx_sb_str(&sb, "Playing ");
    if (n > 29) {
        char cut[29];

        dx_str_cut(cut, sizeof(cut), name, 28);
        dx_sb_str(&sb, cut);
        dx_sb_char(&sb, '~');
    } else {
        dx_sb_str(&sb, name);
    }
    return playing;
}

static void log_tape_in(int32_t n, const char *label, const char *start)
{
    char line[80];
    dx_sb_t sb;

    dx_sb_init(&sb, line, sizeof(line));
    dx_sb_str(&sb, "deitrix: tape in items=");
    dx_sb_int(&sb, n);
    dx_sb_str(&sb, " label=");
    dx_sb_str(&sb, label);
    dx_sb_str(&sb, " start=");
    dx_sb_str(&sb, start);
    dx_sb_char(&sb, '\n');
    dx_plat_log(line);
}

/* The choice of a tape that went in: one line, and the notice or the
 * waiting start. */
static void choose(const char *why, const dx_holo_t *item)
{
    char line[64];
    dx_sb_t sb;

    dx_sb_init(&sb, line, sizeof(line));
    dx_sb_str(&sb, "deitrix: autorun ");
    dx_sb_str(&sb, why);
    if (item != NULL) {
        dx_sb_char(&sb, ' ');
        dx_sb_str(&sb, item->file);
    }
    dx_sb_char(&sb, '\n');
    dx_plat_log(line);
}

/* A tape went in: lists it, reads its label, logs which item the rule
 * gives, and starts it, or queues the notice. at_boot: the report holds
 * the boot bit. woke: the report is the first after the screen went
 * off. */
static void tape_in(int at_boot, int woke)
{
    int32_t n;
    int label_row, row;
    const char *label = "none";
    const char *why;
    const dx_holo_t *item;
    int kind = START_NONE;

    tape_out();
    inserts++;
    focus[0] = '\0';
    n = dx_plat_holo_list(rows, DX_HOLO_MAX);
    if (n < 0) {
        log_tape_in(n, label, "-");
        choose("none", NULL);
        dx_notice_push(&notices, DX_TAPES_IN);
        return;
    }
    tape.in = 1;
    tape.items = dx_tape_count(rows, (int)n);
    label_row = dx_tape_label_row(rows, (int)n);
    if (label_row >= 0) {
        dx_str_cut(tape.heading, sizeof(tape.heading), rows[label_row].title,
                   dx_str_len(rows[label_row].title));
        tape.label_ok = read_label();
        if (!tape.label_ok) {
            dx_mem_set(&tape.label, 0, sizeof(tape.label));
        }
        label = tape.label_ok ? "ok" : "title";
    }
    row = dx_tape_start(rows, (int)n, tape.label_ok ? &tape.label : NULL);
    log_tape_in(tape.items, label, row >= 0 ? rows[row].file : "-");
    item = row >= 0 ? &rows[row] : NULL;
    /* The first case that fits wins. */
    if (item == NULL) {
        why = "none";
    } else if (at_boot) {
        why = "boot";
    } else if (woke) {
        why = "wake";
    } else if (!dx_content_settings()->tape_autorun) {
        why = "off";
    } else if (item->kind == DX_HOLO_TEXT) {
        why = "text";
    } else if (item->kind == DX_HOLO_AUDIO) {
        why = "audio";
        kind = START_AUDIO;
    } else {
        why = "program";
        kind = START_PROGRAM;
    }
    choose(why, item);
    if (kind != START_NONE) {
        /* The start waits for the shell. Its notice comes with it. */
        start.kind = kind;
        start.said = 0;
        dx_mem_copy(&start.item, item, sizeof(start.item));
        dx_str_cut(focus, sizeof(focus), item->file, dx_str_len(item->file));
    } else if (dx_str_eq(why, "text")) {
        dx_str_cut(focus, sizeof(focus), item->file, dx_str_len(item->file));
        dx_notice_push(&notices, DX_TAPES_NEWER);
    } else {
        dx_notice_push(&notices, loaded_text(tape.items));
    }
}

/* Several changes between two calls lose their order: a removal goes
 * first, then what the slot holds now. */
static void take(uint32_t bits, int woke)
{
    if (bits == 0) {
        return;
    }
    gen++;
    log_bits(bits);
    if (bits & DX_HOLO_EV_REMOVED) {
        tape_out();
        dx_notice_push(&notices, DX_TAPES_OUT);
    }
    if (bits & DX_HOLO_EV_INSERTED) {
        tape_in((bits & DX_HOLO_EV_AT_BOOT) != 0, woke);
    }
    if (bits & DX_HOLO_EV_BAD) {
        tape_out();
        dx_notice_push(&notices, DX_TAPES_BAD);
    }
}

const char *dx_tapes_heading(void)
{
    return tape.in && tape.heading[0] != '\0' ? tape.heading : NULL;
}

const dx_tape_label_t *dx_tapes_label(void)
{
    return tape.label_ok ? &tape.label : NULL;
}

uint32_t dx_tapes_inserts(void)
{
    return inserts;
}

static void log_rc(const char *what, const char *file, int32_t rc)
{
    char line[128];
    dx_sb_t sb;

    dx_sb_init(&sb, line, sizeof(line));
    dx_sb_str(&sb, "deitrix: data ");
    dx_sb_str(&sb, what);
    if (file != NULL) {
        dx_sb_str(&sb, file);
    } else {
        dx_sb_int(&sb, rc);
    }
    dx_sb_char(&sb, '\n');
    dx_plat_log(line);
}

int dx_tapes_run(const char *file, int anyway, int32_t *rc, unsigned *sounded)
{
    *rc = 0;
    *sounded = 0;
    /* Save first. A failed write stops the run unless `anyway`: a tape
     * that crashes the device then loses nothing. */
    if (dx_autosave_flush(dx_plat_ticks()) != 0 && !anyway) {
        return DX_RUN_UNSAVED;
    }
    /* Pip-OS stops the sound when a tape starts: the radio must know. An
     * audio item pauses and stays paused after the program. */
    dx_radio_stop();
    /* Pip-OS stops the hum too. The tape sounds play plain, so the wait
     * below ends with the start sound, and the hum comes back after the
     * stop sound. */
    dx_hum_halt();
    /* With UI sounds on Full the tape start sound plays out first, since
     * Pip-OS would cut it at the launch. */
    if (dx_ui_sound_play(DX_SFX_ID_TAPE_START)) {
        *sounded = DX_UI_SOUNDED;
        if (dx_sfx_drain(1)) {
            /* Power off in the wait: no tape, even when an on came
             * after it, since the off cut the start sound short. */
            dx_plat_log("deitrix: tape held for power off\n");
            return DX_RUN_HELD;
        }
    }
    log_rc("launch ", file, 0);
    *rc = dx_plat_holo_launch(file, "");
    log_rc("tape rc=", NULL, *rc);
    if (*rc >= 0 && dx_ui_sound_play(DX_SFX_ID_TAPE_STOP)) {
        *sounded = DX_UI_SOUNDED;
    }
    /* The ABI asks for the slot changes after each launch: the queue
     * was emptied around it, so no PIP_EV_TAPE tells of a pull. */
    dx_tapes_poll(dx_plat_ticks());
    return DX_RUN_ENDED;
}

/* Moves the notice queue on: 1 when the footer changed. */
static int advance(uint32_t now_ms)
{
    if (dx_notice_tick(&notices, now_ms)) {
        log_notice(dx_notice_current(&notices));
        return 1;
    }
    return 0;
}

const char *dx_tapes_focus(void)
{
    return focus;
}

unsigned dx_tapes_autorun(int screen)
{
    static char file[DX_NAME83_SIZE];
    unsigned sounded = 0;
    int32_t rc = 0;
    int st;

    if (start.kind == START_NONE) {
        return 0;
    }
    if (start.kind == START_AUDIO) {
        start.kind = START_NONE;
        /* The item takes the voice from the hum, as a push on it does. */
        dx_hum_halt();
        st = dx_voice_play(&start.item);
        dx_notice_push(&notices, st == 0                ? playing_text(&start.item)
                                 : st == DX_VOICE_NEWER ? DX_TAPES_NEWER
                                                        : DX_TAPES_UNREAD);
        advance(dx_plat_ticks());
        return DX_UI_DIRTY;
    }
    if (!screen) {
        /* A program needs the screen: it waits while the light is on. */
        if (!start.said) {
            start.said = 1;
            log_file("deitrix: autorun waits ", start.item.file);
        }
        return 0;
    }
    dx_str_cut(file, sizeof(file), start.item.file, dx_str_len(start.item.file));
    start.kind = START_NONE;
    st = dx_tapes_run(file, 0, &rc, &sounded);
    if (st == DX_RUN_UNSAVED) {
        /* No second push comes by itself: the wearer starts it by hand. */
        log_file("deitrix: autorun unsaved ", file);
        dx_notice_push(&notices, loaded_text(tape.items));
        advance(dx_plat_ticks());
        return DX_UI_DIRTY;
    }
    if (st == DX_RUN_ENDED) {
        gen++; /* TAPES reads the list again */
        dx_notice_push(&notices, dx_tape_result(rc, ended, sizeof(ended)));
        advance(dx_plat_ticks());
    }
    return DX_UI_DIRTY | DX_UI_RESYNC;
}

uint32_t dx_tapes_poll(uint32_t now_ms)
{
    uint32_t bits = slot ? dx_plat_holo_events() : 0;

    /* A report after a program is a live one. */
    take(bits, 0);
    advance(now_ms);
    return bits;
}

void dx_tapes_hide(void)
{
    int shown = dx_notice_current(&notices) != NULL;

    drop_start();
    slept = 1;
    dx_notice_clear(&notices);
    if (shown) {
        log_notice(NULL);
    }
}

void dx_tapes_reset(void)
{
    slot = 0;
    gen = 0;
    dx_notice_init(&notices);
    tape_out();
    inserts = 0;
    dx_mem_set(&start, 0, sizeof(start));
    slept = 0;
    focus[0] = '\0';
}

static void init(uint32_t now_ms)
{
    dx_sysinfo_t si;

    (void)now_ms;
    dx_tapes_reset();
    /* A slot needs an answer from sys_info and the tape flag. */
    slot = dx_plat_sysinfo(&si) == 0 && (si.hw_flags & DX_HW_TAPE) != 0;
    dx_plat_log(slot ? "deitrix: tape slot on\n" : "deitrix: tape slot off\n");
    dx_plat_log(dx_content_settings()->tape_autorun ? "deitrix: tape autorun on\n"
                                                    : "deitrix: tape autorun off\n");
}

static uint32_t tick(uint32_t now_ms, unsigned *flags)
{
    uint32_t before = gen;
    int woke;

    if (!slot) {
        return 0;
    }
    /* The flag falls at the first tick after the wake, with a report or
     * without one. */
    woke = slept;
    slept = 0;
    take(dx_plat_holo_events(), woke);
    if (advance(now_ms) || gen != before) {
        *flags |= DX_UI_DIRTY;
    }
    return dx_notice_wake(&notices);
}

const dx_service_t dx_service_tapes = { "tapes", init, tick, NULL };
