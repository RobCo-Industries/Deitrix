/*
 * A fake platform layer for the host tests. Its drawing table records
 * every call as one line of a draw list, plus the text and rectangle
 * calls as structs. It also records log lines and tones, and plays back
 * scripted events, clock readings and ticks.
 */
#ifndef DX_FAKE_PLATFORM_H
#define DX_FAKE_PLATFORM_H

#include <stdint.h>

#include "platform/platform.h"
#include "ui/ui.h"

#define FAKE_MAX_TEXTS  128
#define FAKE_MAX_RECTS  64
#define FAKE_LOG_SIZE   2048
#define FAKE_MAX_EVENTS 64
#define FAKE_DRAW_SIZE  16384
#define FAKE_MAX_TONES  32
#define FAKE_MAX_POINTS 512
#define FAKE_MAX_FILES  80
#define FAKE_PATH_MAX   48
#define FAKE_MAX_SAVES  4
#define FAKE_SAVE_MAX   2048
#define FAKE_MAX_AUDIO  256
#define FAKE_HANDLES    8
#define FAKE_MAX_SET_TIMES 16
#define FAKE_ARGS_SIZE  100
#define FAKE_MAX_LEVEL_SETS 64

/* A file on the fake card. data NULL: every byte is `fill`. */
typedef struct fake_file {
    char path[FAKE_PATH_MAX];
    const uint8_t *data;
    uint8_t *owned;     /* data when the fake owns it, else NULL */
    uint32_t size;
    uint8_t fill;
} fake_file_t;

typedef struct fake_save {
    char name[16];
    uint8_t data[FAKE_SAVE_MAX];
    uint32_t size;
} fake_save_t;

enum { FAKE_AU_SEQ, FAKE_AU_SAMPLE, FAKE_AU_QUEUE, FAKE_AU_BUSY, FAKE_AU_STOP, FAKE_AU_VOLUME,
       FAKE_AU_TONE, FAKE_AU_RATE };

/* One audio call: op, the note count or byte length or level, and the
 * first note's frequency or the first byte. */
typedef struct fake_audio {
    int op;
    uint32_t n;
    uint32_t first;
    uint32_t at;   /* fake.ticks at the call */
    uint32_t rate; /* the rate the bytes play at: the rate in force, or
                    * the rate of the play a queued sample joins */
    uint32_t kind; /* the DX_SOUND_* kind of the play: the kind passed, or
                    * the kind of the play a queued sample joins.
                    * FAKE_KIND_NONE for a call that starts nothing. */
} fake_audio_t;

#define FAKE_KIND_NONE 0xFFu

/* One level set that worked: which level, the new value, and
 * fake.audio_count at the call, so a test tells a set from a sound
 * after it. */
typedef struct fake_level_set {
    uint32_t which;
    uint32_t level;
    int audio_at;
} fake_level_set_t;

typedef struct fake_text {
    int32_t x, y;
    int scale;
    uint32_t fg, bg;
    char text[48];
} fake_text_t;

typedef struct fake_rect {
    int32_t x, y, w, h;
    int filled;
    uint32_t fg;
} fake_rect_t;

/* A point any call touched, for the inside-the-area checks. */
typedef struct fake_point {
    int x, y;
} fake_point_t;

typedef struct fake_platform {
    /* Inputs the test sets. */
    uint32_t fg;
    int clock_valid;
    uint32_t clock;
    uint32_t ticks;
    uint32_t tick_step; /* added to ticks at each wait */
    uint32_t draw_ms;   /* added to ticks at each present: a slow draw */
    uint32_t draw_s;    /* added to the clock at each present */
    dx_event_t events[FAKE_MAX_EVENTS];
    int event_count;
    /* The theme the draw list names colours by. */
    dx_theme_t theme;
    /* What the code under test did. */
    int event_next;
    uint32_t last_timeout;
    int waits;
    int presents;
    int clears;
    fake_text_t texts[FAKE_MAX_TEXTS];
    int text_count;
    fake_rect_t rects[FAKE_MAX_RECTS];
    int rect_count;
    /* Corners of rects, ends of lines, text boxes, blits. */
    fake_point_t points[FAKE_MAX_POINTS];
    int point_count;
    /* Every point, past FAKE_MAX_POINTS too: how many, and their box. */
    int points_seen;
    fake_point_t points_lo, points_hi;
    char draws[FAKE_DRAW_SIZE];
    char log[FAKE_LOG_SIZE];
    uint32_t tones[FAKE_MAX_TONES][2];
    int tone_count;
    /* The card: files, open handles, failures to inject. */
    fake_file_t files[FAKE_MAX_FILES];
    int file_count;
    int32_t handle_file[FAKE_HANDLES]; /* file index, -1 when closed */
    uint32_t handle_pos[FAKE_HANDLES];
    int handles_open;
    int read_fail;       /* dx_plat_read_file and file_read fail while set */
    int handle_dead[FAKE_HANDLES]; /* 1 for a handle whose tape left */
    int tape_out;        /* 1 after a pull: holo_open skips the tape's files */
    int seek_count;      /* dx_plat_file_seek calls that moved a handle */
    int holo_open_count; /* dx_plat_holo_open calls */
    int32_t holo_open_rc; /* while not 0, dx_plat_holo_open returns it */
    int dir_page;        /* dir_list returns at most this many, 0: 64 */
    /* The save store. save_fail: the next N writes fail. When
     * save_fail_only is set, only writes to that save name fail. */
    fake_save_t saves[FAKE_MAX_SAVES];
    int save_count;
    int save_fail;
    const char *save_fail_only;
    int save_writes;
    /* Audio: the calls, and the voice played against fake.ticks. */
    fake_audio_t audio[FAKE_MAX_AUDIO];
    int audio_count;
    uint32_t volume;
    uint32_t rate;       /* the rate of the next sample play, 8000 at reset */
    int32_t rate_result; /* while not 0, sample_rate returns it and sets nothing */
    uint32_t au_rate;    /* the rate of the last sample play */
    uint32_t au_kind;    /* the kind of the last play */
    int au_on;           /* a sound started and not stopped */
    uint32_t au_end;     /* tick when the playing sound ends */
    uint32_t au_wait;    /* ms of the waiting sample, 0 for none */
    int au_starts;       /* sample, or sample_queue with nothing playing */
    int au_nexts;        /* sample_queue behind a playing sample */
    uint32_t au_crc;     /* CRC-32 of every byte sample and sample_queue took */
    uint32_t au_bytes;
    int seq_count;       /* play_seq calls */
    uint32_t seq_ms;     /* the length of the last sequence */
    /* The levels, by kind; volume is the master. Each is 100 at reset.
     * While level_rc is not 0, a read and a set return it and change
     * nothing, and dx_plat_master returns it too. */
    uint32_t levels[4];
    int32_t level_rc;
    fake_level_set_t level_sets[FAKE_MAX_LEVEL_SETS]; /* past the cap: dropped */
    int level_set_count;
    int level_calls;     /* every call of the three */
    /* The store: the next store_fail stores return store_rc. A store that
     * works copies the four levels by kind, then the master. */
    int store_fail;
    int32_t store_rc;
    uint32_t stored[5];
    int store_count;
    dx_sysinfo_t sysinfo;
    int sysinfo_fail;    /* dx_plat_sysinfo fails while set */
    /* set_time: the result to give, the calls. A result of 0 or DX_EIO
     * sets the clock, as Pip-OS does. */
    int32_t set_time_rc;
    uint32_t set_times[FAKE_MAX_SET_TIMES];
    int set_time_count;
    /* Holotapes: the listing, and a launch that returns launch_rc. */
    dx_holo_t holos[DX_HOLO_MAX];
    int holo_count;
    int32_t holo_list_rc; /* nonzero: dx_plat_holo_list returns it */
    int holo_lists;       /* dx_plat_holo_list calls */
    int32_t launch_rc;
    int launch_count;
    char launch_file[DX_NAME83_SIZE];
    char launch_args[FAKE_ARGS_SIZE];
    /* What had happened before the last launch: audio calls, the
     * audio stop calls among them and the save writes. */
    int launch_audio_at;
    int launch_stops_at;
    int launch_writes_at;
    uint32_t launch_draw_ms; /* added to ticks by a launch: the tape's run */
    /* The slot: the DX_HOLO_EV_* bits dx_plat_holo_events returns and
     * clears, the bits a launch adds as if the slot changed while the
     * tape ran, and the calls. */
    uint32_t holo_events;
    uint32_t launch_events;
    int holo_event_calls;
    /* The mode selector: the position dx_plat_mode returns, DX_MODE_NONE
     * or DX_MODE_ABSENT, and its calls. fake_reset sets DX_MODE_ABSENT,
     * as on a kernel with no selector: 0 would mean the first tab. */
    int mode;
    int mode_reads;
    /* The start_flags of sys_info, DX_START_*, and the calls of
     * dx_plat_save_read. */
    uint32_t start_flags;
    int save_reads;
    /* The selector moved while the tape ran: when launch_mode_on is not
     * 0, a launch sets mode to launch_mode. */
    int launch_mode_on;
    int launch_mode;
    /* The volume wheel turned while the tape ran: when launch_volume_on
     * is not 0, a launch sets volume to launch_volume and sends nothing. */
    int launch_volume_on;
    uint32_t launch_volume;
    /* The screen state Pip-OS keeps, a DX_SCREEN_*. fake_reset sets
     * DX_SCREEN_ON, as at boot. */
    int screen;
} fake_platform_t;

extern fake_platform_t fake;

/* Frees what the fake owns, then clears every field, with fg 0x33e066,
 * its theme and no clock. It also runs when the program ends. */
void fake_reset(void);

/* The one allocator of tests/host/: counts live blocks. Aborts when out
 * of memory. When the program ends, after a last fake_reset(), any live
 * block fails the run with its count. */
void *fake_alloc(size_t size);
void fake_free(void *p);
/* Blocks from fake_alloc not yet freed. */
int fake_live_blocks(void);

/* Queues one event for dx_plat_wait. */
void fake_push(uint32_t type, uint32_t code, int32_t value);

/* The controls a test names. */
enum { FAKE_UP, FAKE_DOWN, FAKE_PAGE_PREV, FAKE_PAGE_NEXT, FAKE_SELECT, FAKE_BACK,
       FAKE_CONTROLS };

struct dx_app;

/* One use of a control, as the kernel sends it. UP and DOWN queue one
 * list knob event of -1 or 1, PAGE_PREV and PAGE_NEXT one submenu wheel
 * event. SELECT queues press, release, click. BACK queues press, long,
 * release. Returns the events queued, so a test steps that many times. */
int fake_tap(int control);

/* The tab control moves to `tab`, as the mode selector does. Sets
 * fake.mode at once and queues one DX_EV_MODE event with that value. The
 * fake keeps the position, so two moves queued before a step land once, on
 * the last. Returns the events queued. */
int fake_tab(const struct dx_app *app, int tab);

/* A burst of input that fills the queue. Queues taps of FAKE_UP until
 * FAKE_MAX_EVENTS. Returns the events queued. */
int fake_burst(void);

/* The mode selector moves to `position`. Sets fake.mode at once, as the
 * kernel keeps the position before it sends the event, and queues one
 * DX_EV_MODE event with that value. Returns the events queued. */
int fake_mode(int position);

/* One DX_EV_DIAL event on `dial`, a DX_DIAL_*, of that many signed
 * detents. Returns the events queued. */
int fake_turn(uint32_t dial, int32_t detents);

/* One turn of the volume wheel of that many signed detents, as Pip-OS
 * handles it: fake.volume moves by 5 per detent and stays in 0 to 100,
 * then one DX_EV_SYSTEM event with DX_SYSEV_MASTER and the new level is
 * queued, at a limit too. Returns the events queued. */
int fake_wheel(int detents);

/* One press of the flashlight button, as Pip-OS handles it: fake.screen
 * goes to DX_SCREEN_ON from the light, and to DX_SCREEN_LIGHT from on and
 * from off. Then one DX_EV_SYSTEM event with DX_SYSEV_SCREEN and the new
 * state is queued. Returns the events queued. */
int fake_light(void);

/* One click of the power button, as Pip-OS handles it: fake.screen goes
 * to DX_SCREEN_ON from off, and to DX_SCREEN_OFF from on and from the
 * light. Then one DX_EV_SYSTEM event with DX_SYSEV_SCREEN and the new
 * state is queued. Returns the events queued. */
int fake_power(void);

/* Forgets the draw calls so far, keeps the inputs and the log. */
void fake_clear_draws(void);

/* The recorded text call with this text, or NULL. */
const fake_text_t *fake_find_text(const char *text);

/* A context that draws into the recorder with fake.theme. */
dx_ctx_t fake_ctx(void);

/* 1 when every recorded point lies inside r. */
int fake_points_inside(dx_rect_t r);
/* The same for every point since the draws were cleared, the ones past
 * FAKE_MAX_POINTS included. 1 when there was none. */
int fake_all_points_inside(dx_rect_t r);

/* Adds a file to the fake card. data is not copied: it must outlive the
 * file. */
void fake_add_file(const char *path, const void *data, uint32_t size);
/* Adds a file whose bytes come from fake_alloc; the fake frees them when
 * the file is replaced or removed, or at fake_reset(). */
void fake_add_owned(const char *path, uint8_t *data, uint32_t size);
/* Adds a file with an owned copy of data. */
void fake_add_copy(const char *path, const void *data, uint32_t size);
/* Adds a file of `size` bytes, all `fill`. */
void fake_add_fill(const char *path, uint32_t size, uint8_t fill);
/* Adds a NUL-terminated text as a file. */
void fake_add_text(const char *path, const char *text);
/* Adds every file under the disk folder `dir` to the card under
 * `prefix`, recursively. Returns the file count, -1 on an error. The
 * fake owns the bytes. */
int fake_load_tree(const char *dir, const char *prefix);
/* Removes a file. */
void fake_remove_file(const char *path);
/* The save by name, or NULL. */
fake_save_t *fake_find_save(const char *name);
/* Stores a save as if written before. */
void fake_put_save(const char *name, const void *data, uint32_t size);
/* 1 while the fake voice plays or a sample waits, at fake.ticks. */
int fake_audio_busy(void);
/* How many audio calls of `op`. */
int fake_audio_ops(int op);
/* Adds a holotape to the listing; title may be "", icon NULL. */
void fake_add_holo(const char *file, int kind, const char *title, const uint8_t *icon);
/* The same, for a tape on the slot card. */
void fake_add_slot_holo(const char *file, int kind, const char *title);
/*
 * Adds a data item to the card and a row to the listing: at
 * tape:/<file> when slot is 1, else at /PIPBOY/HOLO/<file>. The file is
 * 0x140 + size bytes, owned by the fake: a header of version 1 with the
 * kind, then the data block at 0x120 with the payload at 0x140, format
 * 0, `flags` and `rate`. Payload byte i is (uint8_t)(i * 7 + i / 300).
 * The CRC field at 0x3C holds the CRC-32 of the file with that field at
 * 0. Returns the bytes, so a test can change a field.
 */
uint8_t *fake_add_item(const char *file, int kind, const char *title, int slot, uint32_t rate,
                       uint32_t flags, uint32_t size);
/* Writes the CRC field at 0x3C of an item again, over the file size
 * the word at 0x34 holds: the sum fake_add_item writes. */
void fake_item_seal(uint8_t *item);
/* Adds the label of a tape: TAPE.HTP of kind DX_HOLO_LABEL on the tape,
 * with `title` and the INI text `ini` as its payload, sealed. Returns
 * the bytes. */
uint8_t *fake_add_label(const char *title, const char *ini);
/* The tape leaves: every open handle of a tape:/ file goes dead, the
 * slot rows leave the listing, and DX_HOLO_EV_REMOVED joins holo_events.
 * It queues no event. */
void fake_tape_pull(void);
/* A tape comes in: DX_HOLO_EV_INSERTED joins holo_events. A dead handle
 * stays dead, and the test adds the slot rows itself. */
void fake_tape_insert(void);

#endif
