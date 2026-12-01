/*
 * The platform layer: the only interface to Pip-OS. platform.c calls the
 * pip_* system calls. Everything else uses these functions and the
 * drawing table, so the host tests can link a fake instead
 * (tests/host/fake_platform.c).
 */
#ifndef DX_PLATFORM_H
#define DX_PLATFORM_H

#include <stdint.h>

/* Event types, codes and values, as in Pip-OS's ABI. */
/* DX_EV_TAPE is new in ABI 1.4: a holotape slot change, value holds
 * DX_HOLO_EV_* bits. An older Pip-OS never sends it. */
/* DX_EV_MODE: the mode selector took a new position. value holds it,
 * 0 to DX_MODE_POSITIONS - 1, and code is 0. */
/* DX_EV_SYSTEM: Pip-OS reports what it did for a control. It sends one
 * when the volume wheel moved the master and when a button changed the
 * screen state. The UI translation drops the type: the shell takes both
 * events before it. */
enum { DX_EV_NONE = 0, DX_EV_BUTTON = 1, DX_EV_DIAL = 2, DX_EV_TAPE = 3, DX_EV_MODE = 4,
       DX_EV_SYSTEM = 5 };
/* The codes of DX_EV_SYSTEM. DX_SYSEV_SCREEN: the screen state changed.
 * DX_SYSEV_MASTER: the volume wheel turned, value holds the master after
 * the turn, 0 to 100. It comes at a limit too, with the level unchanged. */
enum { DX_SYSEV_SCREEN = 0, DX_SYSEV_MASTER = 1 };
/* The values of a DX_SYSEV_SCREEN event: the new screen state. Pip-OS
 * owns the state and paints the light white by itself. On off the ROM
 * stops its sounds, writes its saves and sleeps. On on it wakes and
 * draws. The light during standby keeps it asleep. */
enum { DX_SCREEN_OFF = 0, DX_SCREEN_ON = 1, DX_SCREEN_LIGHT = 2 };

/* The mode selector: one position per tab. */
#define DX_MODE_POSITIONS 5    /* positions 0 to 4, one per tab */
#define DX_MODE_NONE      (-1) /* a selector is there and gave no position yet */
#define DX_MODE_ABSENT    (-2) /* this device has no mode selector */
/* The one button: the push of the list knob. */
enum { DX_BTN_PUSH = 0 };
/* A push ends as press, release, click, or as press, long, release. */
enum { DX_PRESS_RELEASE = 0, DX_PRESS_DOWN = 1, DX_PRESS_LONG = 2, DX_PRESS_CLICK = 3 };
/* The dials: the code of DX_EV_DIAL. */
enum { DX_DIAL_LIST = 0, DX_DIAL_SUB = 1, DX_DIAL_TUNE = 2 };

typedef struct dx_event {
    uint32_t type;  /* DX_EV_* */
    uint32_t code;  /* DX_BTN_PUSH, a DX_DIAL_*, or 0 */
    int32_t value;  /* a DX_PRESS_*, signed detents, slot bits or a position */
} dx_event_t;

#define DX_SCREEN_W 320
#define DX_SCREEN_H 240
#define DX_FONT_W   8
#define DX_FONT_H   16
#define DX_SCALE_MAX 8
#define DX_POLY_MAX 256 /* points in one polyline */
#define DX_WAIT_FOREVER 0xFFFFFFFFu
#define DX_COLOR_NONE   0x01000000u /* a transparent background */

/*
 * The drawing calls. Colours are 0x00RRGGBB. A text background of
 * DX_COLOR_NONE is transparent. Every call clips to the clip rectangle
 * and to the screen.
 */
typedef struct dx_gfx {
    void (*clear)(uint32_t color);
    void (*line)(int x0, int y0, int x1, int y1, uint32_t color);
    void (*rect)(int x, int y, int w, int h, uint32_t color, int fill);
    /* Scale 1 to DX_SCALE_MAX. */
    void (*text)(int x, int y, const char *s, uint32_t fg, uint32_t bg, int scale);
    /* xy holds 2 to DX_POLY_MAX points, x then y. */
    void (*polyline)(const int16_t *xy, int points, int closed, uint32_t color);
    /* Degrees clockwise from +x, start 0 to 359, end 0 to 360. */
    void (*arc)(int cx, int cy, int r, int start_deg, int end_deg, uint32_t color, int fill);
    /* Rows packed most significant bit first. Set bits draw fg, clear bits bg. */
    void (*blit1)(int x, int y, int w, int h, const uint8_t *bits, int stride,
                  uint32_t fg, uint32_t bg);
    /* w or h 0: no clip. */
    void (*clip)(int x, int y, int w, int h);
    void (*present)(void);
} dx_gfx_t;

/* The drawing calls of this platform. */
const dx_gfx_t *dx_plat_gfx(void);

/* The foreground colour of the card's screen scheme, 0x00RRGGBB. */
uint32_t dx_plat_fg(void);

/* 1 and the Unix seconds, or 0 when Pip-OS has no clock. */
int dx_plat_time(uint32_t *unix_seconds);

/* Milliseconds since boot. Wraps. */
uint32_t dx_plat_ticks(void);

/* 1 with an event, 0 when timeout_ms passed first. */
int dx_plat_wait(dx_event_t *ev, uint32_t timeout_ms);

/* The position the mode selector rests in, DX_MODE_NONE or
 * DX_MODE_ABSENT. */
int dx_plat_mode(void);

/* Writes text to the serial log as it is. */
void dx_plat_log(const char *text);

/*
 * The kind of a sound, as PIP_SND_* in Pip-OS's ABI. Every call that
 * starts a sound takes one. From ABI 1.6 Pip-OS plays each kind at its
 * own level. The kind in force is sfx again when the call returns. An
 * older Pip-OS has one level, and the kind changes nothing there.
 */
#define DX_SOUND_RADIO      0u
#define DX_SOUND_SFX        1u
#define DX_SOUND_RECORDINGS 2u
#define DX_SOUND_GAMES      3u
/* The master, as a `which` of the level calls only. It is not a kind. */
#define DX_LEVEL_MASTER     4u

/* Starts a square-wave tone of `kind`. It plays in the background. */
void dx_plat_tone(uint32_t kind, uint32_t freq_hz, uint32_t duration_ms);

/* ---- Files: read only, on the card --------------------------------------- */

/* What dx_plat_read_file returns besides a size. */
#define DX_FILE_MISSING   (-1)
#define DX_FILE_TOO_LARGE (-2)
#define DX_FILE_ERROR     (-3)

/*
 * Reads the whole file at path into buf, at most `limit` bytes. Returns
 * its size, DX_FILE_MISSING, DX_FILE_TOO_LARGE when it holds more than
 * `limit` bytes, or DX_FILE_ERROR.
 */
int32_t dx_plat_read_file(const char *path, uint8_t *buf, uint32_t limit);

/* An open file for streaming: a handle 0 to 7, or a negative error. */
#define DX_EBUSY (-16) /* -PIP_EBUSY */
int32_t dx_plat_file_open(const char *path);
/* Bytes read, 0 at the end, DX_ENODEV for a file of a tape that left, or
 * DX_FILE_ERROR. */
int32_t dx_plat_file_read(int32_t handle, uint8_t *buf, uint32_t size);
void dx_plat_file_close(int32_t handle);
/* Sets the position of the next dx_plat_file_read on an open file, in
 * bytes from its start, 0 to the size of the file. 0, DX_ENODEV for a
 * file of a tape that left, or DX_FILE_ERROR. */
int32_t dx_plat_file_seek(int32_t handle, uint32_t offset);

#define DX_NAME83_SIZE 13 /* an 8.3 name and its NUL */

typedef struct dx_dirent {
    char name[DX_NAME83_SIZE];
    uint8_t is_dir;
    uint32_t size;
} dx_dirent_t;

/* Lists entries `start` and on of the folder at path into out, at most
 * max. Returns the entries written, 0 past the end, DX_FILE_MISSING or
 * DX_FILE_ERROR. */
int32_t dx_plat_dir_list(const char *path, dx_dirent_t *out, uint32_t max, uint32_t start);

/* ---- Saves: /PIPBOY/SAVE/<name>.SAV --------------------------------------- */

/* Bytes read, at most size, DX_FILE_MISSING or DX_FILE_ERROR. */
int32_t dx_plat_save_read(const char *name, uint8_t *buf, uint32_t size);
/* 0, or DX_FILE_ERROR. */
int32_t dx_plat_save_write(const char *name, const uint8_t *buf, uint32_t size);
/* 0, DX_FILE_MISSING or DX_FILE_ERROR. */
int32_t dx_plat_save_delete(const char *name);

/* ---- Audio: one voice ---------------------------------------------------- */

/* The layout of Pip-OS's pip_note_t: freq_hz 0 is a rest. */
typedef struct dx_note {
    uint16_t freq_hz;
    uint16_t duration_ms;
} dx_note_t;

#define DX_SAMPLE_MAX 65536 /* bytes per sample call */

/* Each starts a play of `kind`, a DX_SOUND_* value, and returns 0 or a
 * negative error. sample_queue returns DX_EBUSY when a sample already
 * waits. A queued sample that joins a play keeps that play's kind. */
int32_t dx_plat_play_seq(uint32_t kind, const dx_note_t *notes, uint32_t count);
int32_t dx_plat_sample(uint32_t kind, const uint8_t *data, uint32_t length);
int32_t dx_plat_sample_queue(uint32_t kind, const uint8_t *data, uint32_t length);
void dx_plat_audio_stop(void);
/* 1 while a sound plays or a queued sample waits, else 0. */
int dx_plat_audio_status(void);
/* Sets the level, 0 to 100. Returns the previous one, or -1. */
int32_t dx_plat_volume(uint32_t level);
/* Reads the master level, 0 to 100, and sets nothing. A negative value
 * before ABI 1.6, where only dx_plat_volume reaches the level. */
int32_t dx_plat_master(void);

/*
 * The five levels of ABI 1.6. `which` is a DX_SOUND_* kind or
 * DX_LEVEL_MASTER. dx_plat_level reads a level, 0 to 100.
 * dx_plat_level_set sets one and returns the level before.
 * dx_plat_levels_store writes the master and the four levels to the
 * boot card and returns 0. Each returns a negative kernel code on an
 * error, and DX_ENOSYS before ABI 1.6, where it calls nothing.
 */
int32_t dx_plat_level(uint32_t which);
int32_t dx_plat_level_set(uint32_t which, uint32_t level);
int32_t dx_plat_levels_store(void);

/* The rates of dx_plat_sample_rate, in Hz. Every image starts at 8000. */
#define DX_RATE_LO 8000u
#define DX_RATE_HI 37500u
/* Sets the rate of the plays that start after it: DX_RATE_LO or
 * DX_RATE_HI. A play keeps the rate it started with. Returns the rate
 * before, or a negative error: DX_EINVAL for another rate. Call it only
 * on ABI 1.5 or later: an older Pip-OS has no such call. */
int32_t dx_plat_sample_rate(uint32_t hz);

/* ---- System information, for the STAT tab ---------------------------------- */

typedef struct dx_sysinfo {
    uint32_t abi_version;   /* (major << 16) | minor */
    uint32_t kernel_version; /* (major << 16) | (minor << 8) | patch */
    uint32_t board_rev;
    uint32_t soc;           /* 0x2835, 0x2836 or 0x2837 */
    uint32_t mem_total;     /* RAM in bytes */
    uint32_t heap_size;     /* the ROM's heap region in bytes */
    uint32_t stack_size;    /* the ROM's stack in bytes */
    uint32_t hw_flags;      /* DX_HW_*: 0 before ABI 1.3, where Pip-OS has none */
} dx_sysinfo_t;

/* ABI versions the ROM checks for, (major << 16) | minor. */
#define DX_ABI_1_3 0x00010003u /* hw_flags in sys_info */
#define DX_ABI_1_4 0x00010004u /* the holotape slot */
#define DX_ABI_1_5 0x00010005u /* sample_rate, DX_HW_AUDIO_MID */
#define DX_ABI_1_6 0x00010006u /* sound kinds and levels */

/* hw_flags bits, as PIP_HW_* in Pip-OS's ABI. */
#define DX_HW_RTC   (1u << 0)
#define DX_HW_AUDIO (1u << 2)
#define DX_HW_TAPE  (1u << 3) /* a holotape slot exists, since ABI 1.4 */
/* The audio output rests at its midpoint, since ABI 1.5. With the bit
 * clear it rests low, and a sample starts and ends with a thump. */
#define DX_HW_AUDIO_MID (1u << 4)
/* The control expander answered at boot, since ABI 2.0. */
#define DX_HW_CONTROLS (1u << 5)

/* Fills *out. 0, or -1 with *out zeroed. */
int dx_plat_sysinfo(dx_sysinfo_t *out);

/* ---- Setting the clock ----------------------------------------------------- */

/* Kernel error codes the seam passes on, as -PIP_E*. */
#define DX_EPERM   (-1)
#define DX_ENOENT  (-2)
#define DX_EIO     (-5)
#define DX_ENOMEM  (-12)
#define DX_EFAULT  (-14)
#define DX_EINVAL  (-22)
#define DX_ENOSPC  (-28)
#define DX_ENOSYS  (-38)
#define DX_ENOEXEC (-40)
#define DX_ENODEV  (-41)
#define DX_ECANCELED (-43)

/*
 * Sets the clock to unix_seconds. Pip-OS also writes the clock chip
 * when one answered at boot. Returns 0, or DX_EIO when the chip write
 * failed: the clock keeps the new time then. The ABI does not say
 * whether a chip is present.
 */
int32_t dx_plat_set_time(uint32_t unix_seconds);

/* ---- Items of a tape: the .HTP files in /PIPBOY/HOLO --------------------- */

/* The kind of an item, as PIP_HOLO_* in Pip-OS's ABI. A game and a
 * utility are programs. A value above DX_HOLO_LABEL is a kind this ROM
 * does not know. */
enum { DX_HOLO_GAME = 0, DX_HOLO_UTILITY = 1, DX_HOLO_DATA = 2, DX_HOLO_AUDIO = 3,
       DX_HOLO_TEXT = 4, DX_HOLO_LABEL = 5 };

#define DX_HOLO_MAX       32
#define DX_HOLO_TITLE_MAX 63
#define DX_HOLO_ICON_SIZE 128 /* 32x32, 1 bit, rows of 4 bytes */

typedef struct dx_holo {
    char file[DX_NAME83_SIZE];          /* the name holo_launch takes */
    uint8_t kind;                       /* the item's kind: DX_HOLO_*, or another */
    uint8_t has_icon;                   /* 1 when the icon has a set bit */
    uint8_t slot;                       /* 1 when it sits on the slot card */
    char title[DX_HOLO_TITLE_MAX + 1];  /* empty when the item has none */
    uint8_t icon[DX_HOLO_ICON_SIZE];
} dx_holo_t;

/* Lists the items into out, at most max (1 to DX_HOLO_MAX), of every
 * kind: the slot card's first, then the boot card's that no slot item
 * shadows. Returns the count, or a negative error. */
int32_t dx_plat_holo_list(dx_holo_t *out, uint32_t max);

/*
 * Runs the holotape `file` with the argument string args. Returns its
 * exit status, 0 to 255, or a negative error: DX_EFAULT when it
 * faulted or was killed, DX_ENOEXEC when it failed validation or is an
 * item that is no program, DX_EIO on a read error, DX_ENOENT when it is not there, DX_ENODEV when its
 * slot card was pulled while it ran, and DX_ECANCELED when the mode
 * selector ended it. The ROM's drawing state comes back, but the back buffer holds what the tape drew.
 */
int32_t dx_plat_holo_launch(const char *file, const char *args);

/*
 * Opens the item `file` for reading, at byte 0 of its file. Pip-OS looks
 * on the tape first, then on the boot card, as for a launch. Returns a
 * handle 0 to 7 for dx_plat_file_read, dx_plat_file_seek and
 * dx_plat_file_close, or a negative kernel code: DX_ENOENT, DX_ENOEXEC,
 * DX_ENOMEM, DX_EIO, or DX_ENOSYS on a Pip-OS without the call. A handle
 * of an item of the tape answers DX_ENODEV once the tape left.
 */
int32_t dx_plat_holo_open(const char *file);

/* holo_eject_event's bits, since ABI 1.4. */
#define DX_HOLO_EV_INSERTED (1u << 0) /* a card came in and is mounted */
#define DX_HOLO_EV_REMOVED  (1u << 1) /* the card left */
#define DX_HOLO_EV_BAD      (1u << 2) /* the card in the slot cannot be used */

/* The DX_HOLO_EV_* bits of the slot changes since the last call, which
 * clears them. 0 for none. Call it only when hw_flags has DX_HW_TAPE. */
uint32_t dx_plat_holo_events(void);

/* ---- Library code: libpip on the target, RobCo-Core on the host ----------- */

/* As pip_ini_parse in <pipos/ini.h>: one call per key in file order.
 * Returns 0 at the end, 1 when the handler stopped, or a negative code. */
typedef int (*dx_ini_handler_t)(const char *section, const char *key, const char *value,
                                unsigned line, void *ctx);
int dx_ini_parse(const char *text, uint32_t len, dx_ini_handler_t fn, void *ctx,
                 unsigned *err_line);
/* Short text for a negative dx_ini_parse code. */
const char *dx_ini_strerror(int code);

/* The common CRC-32, as zlib's crc32(). */
uint32_t dx_crc32(const void *data, uint32_t n);

#endif
