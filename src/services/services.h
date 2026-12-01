/*
 * The background services of the app shell: the radio, which keeps
 * playing a station or an audio item whatever tab is shown, the autosave, the uptime, the tape
 * slot and the volume wheel's indicator.
 */
#ifndef DX_SERVICES_SERVICES_H
#define DX_SERVICES_SERVICES_H

#include <stdint.h>

#include "app.h"
#include "model/items.h"
#include "model/radio.h"
#include "model/saves.h"
#include "model/tape.h"
#include "services/sfx_table.h"
#include "ui/notice.h"

/* ---- Radio ------------------------------------------------------------- */

/* DX_RADIO_TUNING: the tuner sound plays and a station waits to start.
 * DX_RADIO_ITEM: an audio item holds the voice. */
enum { DX_RADIO_OFF, DX_RADIO_TUNE, DX_RADIO_PCM, DX_RADIO_TUNING, DX_RADIO_ITEM };

/* A PCM track streams in chunks of 8000 bytes: 1000 ms each at 8000 Hz. */
#define DX_RADIO_CHUNK    8000u
#define DX_RADIO_CHUNK_MS 1000u
/* While a track streams the service wakes every 250 ms, a quarter of a
 * chunk: the queue then has at least 750 ms of sound left. */
#define DX_RADIO_POLL_MS  250u
/* After a tune's length, the check that it ended repeats this often. */
#define DX_RADIO_TUNE_POLL_MS 50u

extern const dx_service_t dx_service_radio;

/* The stations the radio plays. Call before the services start. */
void dx_radio_attach(const dx_radio_t *stations);

/* Starts station index i of the table: 0, or -1 when it cannot play.
 * Whatever played stops first. A station that can play also ends the
 * current audio item, which keeps its place. */
int dx_radio_play(int i, uint32_t now_ms);
/* Stops the station that plays. Pauses the audio item that plays: it
 * keeps its place and stays the current item. */
void dx_radio_stop(void);
/* A station starts at least this long after the tuner sound was asked
 * for, and once the audio status reads idle, so it does not cut the
 * sound. */
#define DX_RADIO_TUNING_MS 100u
/* This long after the request the station starts whatever the status
 * says, so a stuck status cannot keep the radio silent. */
#define DX_RADIO_TUNING_MAX_MS 300u
/* While tuning the tick checks the status this often. */
#define DX_RADIO_TUNING_POLL_MS 10u
/* 1 when a station that waits since start_ms may start at now_ms. idle
 * is 1 when the audio status reads idle. */
int dx_radio_tuned(uint32_t start_ms, uint32_t now_ms, int idle);
/* As dx_radio_play, but station index i starts later, as
 * dx_radio_tuned says, from the service's tick. Until then the state is
 * DX_RADIO_TUNING, the station counts as current and UI sounds stay
 * blocked. 0, or -1 when it cannot play. A station that can play also
 * ends the current audio item, which keeps its place. */
int dx_radio_tune(int i, uint32_t now_ms);
/* The station index that plays, or -1. */
int dx_radio_current(void);
int dx_radio_state(void);
/* Sets the audio level, 0 to 100. 0, or -1 for a bad level. */
int dx_radio_set_volume(int level);
/* How many times the stream ran dry and restarted. */
uint32_t dx_radio_underruns(void);
/* The station index an error stopped: its file could not be opened,
 * read or played. -1 once a station plays or dx_radio_stop runs. */
int dx_radio_failed(void);

/* ---- The voice's second source: an audio item --------------------------- */

/*
 * The radio service is the voice service: a station or an audio item
 * holds the one voice of Pip-OS, never both. An audio item is an item of
 * kind DX_HOLO_AUDIO, on the tape or on the boot card. The service
 * streams its payload as a recorded station streams its track: chunks of
 * one second at the item's rate, as DX_SOUND_RECORDINGS, with a top-up
 * every DX_RADIO_POLL_MS.
 *
 * One item is current: it plays, or it is paused. Paused, nothing plays,
 * the item keeps its place, and its file stays open. The places of the
 * last DX_VOICE_PLACES items are kept in memory, each under the crc32
 * field of the item's header, also for an item that is no longer
 * current. They are gone at power-off.
 */
enum { DX_VOICE_NONE, DX_VOICE_PLAYING, DX_VOICE_PAUSED };

#define DX_VOICE_PLACES 16
/* The largest chunk: one second at DX_RATE_HI. */
#define DX_VOICE_CHUNK_MAX DX_RATE_HI

/* What dx_voice_play returns besides 0. */
#define DX_VOICE_BAD   (-1) /* the item could not be opened, read or played */
#define DX_VOICE_NEWER (-2) /* its format code is not one this ROM knows */

/* Why the item that played stopped by itself. */
enum { DX_VOICE_OK, DX_VOICE_PULLED, DX_VOICE_UNREADABLE };

/* Plays the item of listing row `h`. The current item resumes at its
 * place. Another item starts at its kept place, or at its start: a
 * station stops first, and an item that plays pauses, keeps its place
 * and is no longer current. Returns 0, DX_VOICE_BAD or DX_VOICE_NEWER.
 * After a failure no item is current. */
int dx_voice_play(const dx_holo_t *h);
/* Pauses the item that plays. Does nothing in any other state. */
void dx_voice_pause(void);
/* Stops the current item, playing or paused: it goes back to its start
 * and no item is current. */
void dx_voice_stop(void);
/* DX_VOICE_NONE, DX_VOICE_PLAYING or DX_VOICE_PAUSED. */
int dx_voice_state(void);
/* 1 when row `h` is the current item: the same file name on the same
 * card. */
int dx_voice_is(const dx_holo_t *h);
/* The current item's file name and its title, or its file name when it
 * has no title. "" with no current item. */
const char *dx_voice_file(void);
const char *dx_voice_title(void);
/* The whole seconds of the current item's place, and of its length. 0
 * with no current item. */
uint32_t dx_voice_place_s(void);
uint32_t dx_voice_length_s(void);
/* Why the item that played stopped by itself since the last call, and
 * forgets it. DX_VOICE_OK for none. */
int dx_voice_reason(void);

/* ---- Autosave ---------------------------------------------------------- */

/* A save waits for 2 s with no change, and at most 10 s after the first
 * change. A failed write is tried again 5 s later, at most 3 times.
 * Then the service stops trying until the next change or flush. */
#define DX_SAVE_QUIET_MS 2000u
#define DX_SAVE_MAX_MS   10000u
#define DX_SAVE_RETRY_MS 5000u
#define DX_SAVE_RETRIES  3
/* Changes not on the card this long show the unsaved mark: past the
 * longest wait of a healthy save, so it never shows on one. */
#define DX_SAVE_MARK_MS  (DX_SAVE_MAX_MS + DX_SAVE_QUIET_MS)

extern const dx_service_t dx_service_autosave;

/* The model the autosave watches. Call before the services start. */
void dx_autosave_attach(dx_settings_t *settings, dx_items_t *items);

/* Tries once to write every save not on the card, even after the retries
 * gave up. Returns 0 when every save is on the card. */
int dx_autosave_flush(uint32_t now_ms);

/* Counts one change of the device's sound levels, the master included.
 * The service then stores them with dx_plat_levels_store under the rules
 * of a save. Does nothing when sys_info gives no answer. */
void dx_autosave_note_levels(void);

/* 1 while the service plans to write a change. 0 after it gave up. */
int dx_autosave_pending(void);

/* 1 while a change is not on the card, even after the retries gave up. */
int dx_autosave_unsaved(void);

/* 1 while the header shows the unsaved mark: a change has not reached
 * the card for DX_SAVE_MARK_MS. The service's tick turns it on and off,
 * logs "deitrix: unsaved mark on" or "off", and asks for a redraw. */
int dx_autosave_marked(void);

/* One run of the service's write rules with no tick, for standby: it
 * counts the changes made since, and writes once DX_SAVE_QUIET_MS passed
 * after the last one or DX_SAVE_MAX_MS after the first. Returns the
 * next time it wants to run, or 0 for none. */
uint32_t dx_autosave_poll(uint32_t now_ms);

/* The wake after standby. Call it before the wake reads the master. It
 * writes at once every change not on the card, a change that waits from
 * standby too, so no write waits longer for the wake. The unsaved mark
 * then shows exactly when a change is still off the card. A save that
 * stays off the card is due again at the next tick. No deadline from
 * before the standby is kept, since the tick counter may have wrapped
 * since. */
void dx_autosave_resume(uint32_t now_ms);

/* ---- Volume ------------------------------------------------------------ */

/*
 * Pip-OS owns the master: the volume wheel moves it and the kernel sends
 * the new level as a DX_SYSEV_MASTER event. The ROM never sets it for a
 * turn. It keeps a copy in the settings, asks the autosave to store both
 * saves, and shows the level in the footer for DX_VOLUME_SHOW_MS after
 * the last wheel event.
 */
#define DX_VOLUME_SHOW_MS 1500u

/* Its init hides the indicator. Its tick hides it once the time passed,
 * sets DX_UI_DIRTY then, and returns the end time while it shows. */
extern const dx_service_t dx_service_volume;

/* The wheel moved the master; `hint`, 0 to 100, is the level its event
 * carries. Reads the live master, and takes `hint` only when the read
 * fails. Sets the settings' copy to that level. When the copy changed,
 * counts one change of the levels and plays the move tone; with the copy
 * unchanged, as at a limit, plays the deny tone. Shows the indicator from
 * now_ms in both cases. */
void dx_volume_note(int hint, uint32_t now_ms);

/* dx_volume_note with no tone, for a wheel event the wait before a tape
 * kept: the tone would come after the tape, long after the turn. */
void dx_volume_note_quiet(int hint, uint32_t now_ms);

/* While the indicator shows, the live master, or the settings' copy when
 * it cannot be read; else -1. */
int dx_volume_shown(void);

/* Reads the master from Pip-OS, as after a tape. A level that differs
 * from the copy sets the copy and counts one change of the levels, with
 * no indicator and no tone. Returns 1 when it changed the copy. Does
 * nothing when the master cannot be read. */
int dx_volume_sync(void);

/* Hides the indicator at once, with no redraw asked: the screen went
 * off. */
void dx_volume_hide(void);

/* ---- Uptime ------------------------------------------------------------ */

/* The service samples ticks_ms this often at least: far less than the
 * 24.8 days between two wraps. */
#define DX_UPTIME_SAMPLE_MS 3600000u

extern const dx_service_t dx_service_uptime;

/* The whole seconds since the start, past the wraps of ticks_ms at 2^31,
 * and the ms into the current second in *ms_in_s when not NULL. Samples
 * now_ms, as the service does. */
uint32_t dx_uptime_s(uint32_t now_ms, uint32_t *ms_in_s);

/* Starts the count again at now_ms with no wrap, for the host tests. */
void dx_uptime_reset(uint32_t now_ms);

/* ---- Sound effects ------------------------------------------------------ */

/*
 * 1 when the weep may play: UI sounds on, the radio not holding the
 * voice, and hw_flags with DX_HW_AUDIO and DX_HW_AUDIO_MID. With the output resting low a sample starts and
 * ends with a thump, so the weep stays silent there.
 */
int dx_sfx_weep_allowed(int ui_sound_on, int radio_on, uint32_t hw_flags);

/*
 * Plays the weep, a short rising chirp, at DX_RATE_HI, then sets the
 * rate back to the one before. Does nothing when dx_sfx_weep_allowed
 * says no. Returns 1 when it started the weep, else 0. The shell calls
 * it once, after the first frame.
 */
int dx_sfx_weep(void);

/* 1 when a table may play on this device: hw_flags with DX_HW_AUDIO
 * and DX_HW_AUDIO_MID. */
int dx_sfx_mid(uint32_t hw_flags);

/* dx_sfx_mid for the running kernel. The "UI sounds" row offers "Full"
 * only when it is 1. */
int dx_sfx_full(void);

/* The tables of src/services/sfx_table.c that dx_sfx_play knows. */
enum {
    DX_SFX_ID_SCROLL,
    DX_SFX_ID_SELECT,
    DX_SFX_ID_MODE,
    DX_SFX_ID_TAB,
    DX_SFX_ID_HIGHLIGHT,
    DX_SFX_ID_TUNER,
    DX_SFX_ID_TAPE_START,
    DX_SFX_ID_TAPE_STOP,
    DX_SFX_COUNT
};

/*
 * Starts table `id` at DX_RATE_HI, then sets the rate back to the one
 * before, as the weep does. It never waits for the play. Does nothing
 * on a kernel where dx_sfx_full says no, or while the radio plays.
 * Returns 1 when the play started, else 0.
 */
int dx_sfx_play(int id);

/* The longest wait for a sound to end before a tape starts. */
#define DX_SFX_DRAIN_MS 500u

/* The most rounds of the wait, in case the clock stands still. A key
 * ends a round at once, so the cap is far above 500 ms of 10 ms rounds:
 * the clock, not the count, ends the wait. */
#define DX_SFX_DRAIN_ROUNDS 5000u

/* 1 while the wait before a tape goes on: a sound was started, the
 * audio is still busy, less than DX_SFX_DRAIN_MS went by on the clock,
 * and fewer than DX_SFX_DRAIN_ROUNDS rounds ran. */
int dx_sfx_wait_more(int played, int busy, uint32_t waited_ms, unsigned rounds);

/* The events the wait keeps for the shell: at most DX_SFX_SCREEN_MAX
 * screen events, then one master and one mode. */
#define DX_SFX_SCREEN_MAX 8
#define DX_SFX_KEPT_MAX (DX_SFX_SCREEN_MAX + 2)

/* The most events the wait reads from the queue after it ends. */
#define DX_SFX_TAIL_MAX 64u

/* 1 for an event the wait keeps: a screen, master or mode event. Each
 * changes the state of the ROM, and Pip-OS empties the queue at a tape's
 * start, so the ROM would never see it again. */
int dx_sfx_keeps(const dx_event_t *ev);

/* Waits while dx_sfx_wait_more says so, through dx_plat_wait as the main
 * loop does, so the kernel keeps its services running. It keeps every
 * screen event in order, and the newest master and the newest mode, for
 * dx_sfx_kept. It drops keys and dials, as the tape's start would. A
 * screen off ends the wait at once. Then it reads the rest of the queue
 * with no wait, at most DX_SFX_TAIL_MAX events. Returns 1 when any screen
 * off came, whatever follows it: the tape must not start. */
int dx_sfx_drain(int played);

/* 1 with the next event the last wait kept, 0 when none is left. The
 * events come in the order they arrived, a master or a mode at the place
 * of the last of its kind. */
int dx_sfx_kept(dx_event_t *ev);

/* ---- The hum ------------------------------------------------------------ */

/*
 * The hum is a quiet loop under the other UI sounds, on "Full + hum".
 * It plays as two parts that take turns in the kernel's queue. A sound
 * over the hum is a head, the sound mixed with the hum's first bytes,
 * with the rest of the hum's first part queued behind it. The heads are
 * mixed once, into RAM, when the service starts.
 */

/* The service tops the queue up this often. */
#define DX_HUM_POLL_MS 250u
/* A full panel frame blocks the ROM this long. The rest behind the
 * longest head must outlast it plus one top-up period. */
#define DX_HUM_FRAME_MS 128u

/* The bytes of every head, one after the other. */
#define DX_SFX_HEADS_SIZE                                                                       \
    (DX_SFX_SCROLL_HEAD_LEN + DX_SFX_SELECT_HEAD_LEN + DX_SFX_MODE_HEAD_LEN +                   \
     DX_SFX_TAB_HEAD_LEN + DX_SFX_HIGHLIGHT_HEAD_LEN + DX_SFX_TUNER_HEAD_LEN +                  \
     DX_SFX_TAPE_START_HEAD_LEN + DX_SFX_TAPE_STOP_HEAD_LEN)

/* out[i] = clamp(shot[i] + bed[i] - 128, 0, 255) for i below n. */
void dx_sfx_mix(uint8_t *out, const uint8_t *shot, const uint8_t *bed, uint32_t n);

/* The head of table `id` and its length, mixed at the service's start,
 * or NULL for a bad id. */
const uint8_t *dx_sfx_head(int id, uint32_t *len);

/* The state of the hum, apart from the kernel. */
typedef struct dx_hum {
    int running; /* the hum plays, or waits in the queue */
    int next;    /* the part to queue next: 0 or 1 */
} dx_hum_t;

/* What a top-up asks for. START: part one now. QUEUE: part `next`
 * behind what plays. STOP: stop the sound. */
enum { DX_HUM_NONE, DX_HUM_START, DX_HUM_QUEUE, DX_HUM_STOP };

/*
 * One top-up. `on`: the setting is "Full + hum" and tables may play.
 * `radio`: the radio is not off. `busy`: the audio status. Off or with
 * the radio, the hum stops: STOP only when the hum ran and the radio
 * does not hold the voice. A hum that runs starts again when nothing
 * plays, else queues its next part. A hum that does not run waits for
 * the other sound to end, then starts.
 */
int dx_hum_step(dx_hum_t *h, int on, int radio, int busy);

/* 1 when "Full + hum" is set and tables may play. */
int dx_hum_on(void);

/* 1 while the hum runs, so a table plays as its head. */
int dx_hum_running(void);

/* Another sound took the voice: the hum waits for its end. The tones,
 * the weep, the plain tables, a station and a tape call it. */
void dx_hum_halt(void);

/*
 * The setting left "Full + hum". The hum stops at once and waits for
 * the setting to come back. STOP only when the hum ran and a sound
 * plays: what plays then is the hum, or a head with the hum's rest
 * queued behind it, since every other sound halts the hum first. A
 * head is part hum, so the stop cuts it too.
 */
int dx_hum_leave(dx_hum_t *h, int busy);

/* dx_hum_leave on the service's state, and the stop it asks for. The
 * setting calls it in the same pass as the change. */
void dx_hum_setting_left(void);

extern const dx_service_t dx_service_hum;

/* The hum's state, for the host tests. */
dx_hum_t *dx_hum_state(void);

/* The wake after standby: the next top-up is due at now_ms. */
void dx_hum_resume(uint32_t now_ms);

/* ---- Tape slot ---------------------------------------------------------- */

/* The footer notices of the slot changes. DX_TAPES_IN is a tape that
 * went in with no item this ROM lists, or with a listing that failed.
 * With items the notice reads "Tape loaded. 1 item." or
 * "Tape loaded. <n> items.". */
#define DX_TAPES_IN  "Tape loaded. No items."
#define DX_TAPES_OUT "Tape slot: card removed."
#define DX_TAPES_BAD "Tape slot: card unreadable."

extern const dx_service_t dx_service_tapes;

/* 1 when the kernel reports a slot: sys_info answers with DX_HW_TAPE.
 * With 0 nothing about a slot shows anywhere. */
int dx_tapes_slot(void);

/* Counts the slot changes seen: the TAPES list reads the holotapes
 * again when it moved. */
uint32_t dx_tapes_gen(void);

/* Asks Pip-OS for the slot changes now, as after a launch, and moves
 * the notices on. Returns the DX_HOLO_EV_* bits, 0 without a slot. */
uint32_t dx_tapes_poll(uint32_t now_ms);

/* The notice the footer shows, or NULL. */
const char *dx_tapes_notice(void);

/* The screen went off: drops every notice, the one shown and the ones
 * that wait, and logs "deitrix: notice -" when one showed. It also drops
 * a start that waits, and the next report of the slot then counts as
 * found at the wake. */
void dx_tapes_hide(void);

/* Back to the state before init, for the host tests. */
void dx_tapes_reset(void);

/* The title of the label of the tape in the slot, or NULL: no tape, no
 * label, or a label with no title. */
const char *dx_tapes_heading(void);
/* The label of the tape in the slot when the ROM read it and it holds
 * version = 1, else NULL. */
const dx_tape_label_t *dx_tapes_label(void);
/* Counts the tapes that went in. TAPES moves its selection when it moved. */
uint32_t dx_tapes_inserts(void);

/* How dx_tapes_run ended. */
enum { DX_RUN_ENDED, DX_RUN_UNSAVED, DX_RUN_HELD };

/*
 * Runs the program `file` as a push on its row does: writes every save,
 * stops the radio or pauses the audio item, halts the hum, plays the tape
 * start sound to its end, launches, plays the tape stop sound and asks
 * for the slot changes.
 * DX_RUN_UNSAVED: a save failed and `anyway` is 0. Nothing else happened.
 * DX_RUN_HELD: a power off came in the start sound. No launch.
 * DX_RUN_ENDED: *rc holds what dx_plat_holo_launch returned.
 * *sounded gets DX_UI_SOUNDED when a tape sound played, else 0.
 */
int dx_tapes_run(const char *file, int anyway, int32_t *rc, unsigned *sounded);

/* The lines the footer shows for an item that cannot start by itself. */
#define DX_TAPES_NEWER  "This item needs a newer system."
#define DX_TAPES_UNREAD "The item could not be read."

/* The file TAPES selects after a tape went in: the item that starts by
 * itself, or "" for the first row. */
const char *dx_tapes_focus(void);

/*
 * The shell calls it on each step, awake, after the services ticked.
 * `screen` is 1 when the screen shows the ROM's frame: not in the light.
 * It starts the start item of a tape that went in. An audio item plays at
 * once, whatever `screen`. A program runs with `screen` 1 and waits with
 * 0. Returns 0 when nothing happened, DX_UI_DIRTY when the footer or a
 * page changed, and DX_UI_DIRTY | DX_UI_RESYNC after dx_tapes_run played
 * the start sound or ran the program: the shell then reads the mode and
 * the master and takes the events the start sound's wait kept.
 */
unsigned dx_tapes_autorun(int screen);

#endif
