/* The radio and autosave services against the fake audio, card and clock. */
#include "rc_test.h"
#include "tfmt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <robco/crc32.h>

#include "content.h"
#include "app.h"
#include "fake_platform.h"
#include "screens/radio_screen.h"
#include "screens/screens.h"
#include "services/services.h"

#define CHECK_INT(a, b) CHECK_EQ((int64_t)(a), (int64_t)(b))

static dx_radio_t radio;
/* What the last service tick reported. */
static unsigned svc_flags;

/* Stations: 1 a tune, 2 a looping track, 3 a track played once, 4 a
 * track whose file is missing. */
static void setup(uint32_t track_size, int loop2)
{
    static const char ini[] =
        "version = 1\n"
        "[station.1]\nname = Tune\nkind = tune\nfile = T.TUN\n"
        "[station.2]\nname = Loop\nkind = pcm\nfile = L.PCM\n"
        "[station.3]\nname = Once\nkind = pcm\nfile = O.PCM\nloop = no\n"
        "[station.4]\nname = Gone\nkind = pcm\nfile = G.PCM\n";
    static const char tune[] = "version 1\nC4 D4 R/8\n";
    uint8_t *track;
    uint32_t i;

    fake_reset();
    dx_ui_sound_block(0);
    dx_radio_load(&radio, (const uint8_t *)ini, (int32_t)strlen(ini));
    dx_radio_set_tune(&radio, 0, (const uint8_t *)tune, (int32_t)strlen(tune));
    track = fake_alloc(track_size);
    for (i = 0; i < track_size; i++) {
        track[i] = (uint8_t)(i * 7 + i / 300);
    }
    fake_add_copy("/PIPBOY/DATA/RADIO/O.PCM", track, track_size);
    fake_add_owned("/PIPBOY/DATA/RADIO/L.PCM", track, track_size);
    dx_radio_set_pcm(&radio, 1, (int32_t)track_size);
    dx_radio_set_pcm(&radio, 2, (int32_t)track_size);
    dx_radio_set_pcm(&radio, 3, DX_FILE_MISSING);
    if (!loop2) {
        radio.stations[1].loop = 0;
    }
    dx_radio_attach(&radio);
    dx_service_radio.init(fake.ticks);
}

/* Runs the service as the loop would: tick at each wake time, then
 * moves the clock to the next one. */
static void run_for(uint32_t ms, uint32_t wake)
{
    uint32_t end = fake.ticks + ms;

    while (wake != 0 && fake.ticks < end) {
        if (dx_ticks_due(fake.ticks, wake)) {
            wake = dx_service_radio.tick(fake.ticks, &svc_flags);
        } else {
            fake.ticks += dx_ticks_since(fake.ticks, wake);
        }
    }
    if (fake.ticks < end) {
        fake.ticks = end;
    }
}

static uint32_t loop_wake;

/* The same, but the wake keeps across calls. */
static void play_for(uint32_t ms)
{
    uint32_t end = (fake.ticks + ms) & DX_TICKS_MASK;

    while (loop_wake != 0 && fake.ticks != end) {
        if (dx_ticks_due(fake.ticks, loop_wake)) {
            loop_wake = dx_service_radio.tick(fake.ticks, &svc_flags);
        } else {
            uint32_t step = dx_ticks_since(fake.ticks, loop_wake);
            uint32_t left = dx_ticks_since(fake.ticks, end);

            fake.ticks = (fake.ticks + (step < left ? step : left)) & DX_TICKS_MASK;
        }
    }
    fake.ticks = end;
}

TEST(tune_plays_and_replays)
{
    setup(16000, 1);
    CHECK_INT(dx_radio_play(0, fake.ticks), 0);
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNE);
    CHECK_INT(dx_radio_current(), 0);
    CHECK_INT(fake.seq_count, 1);
    CHECK_INT(fake.seq_ms, 1250);
    CHECK_INT(fake.audio[0].first, 262);
    /* UI tones do not cut the radio. */
    dx_ui_sound(DX_SND_MOVE);
    CHECK_INT(fake.tone_count, 0);
    loop_wake = dx_service_radio.tick(fake.ticks, &svc_flags);
    play_for(1240);
    CHECK_INT(fake.seq_count, 1);
    play_for(20);
    CHECK_INT(fake.seq_count, 2); /* it ended: it plays again */
    play_for(1250 * 3);
    CHECK_INT(fake.seq_count, 5);
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), 0);
}

TEST(tune_waits_while_the_sound_lasts)
{
    setup(16000, 1);
    dx_radio_play(0, fake.ticks);
    /* The kernel plays late: the replay waits for the sound to end. */
    fake.au_end = (fake.au_end + 500) & DX_TICKS_MASK;
    loop_wake = dx_service_radio.tick(fake.ticks, &svc_flags);
    play_for(1300);
    CHECK_INT(fake.seq_count, 1);
    play_for(500);
    CHECK_INT(fake.seq_count, 2);
}

/* The bytes that reached the kernel are the file's, pass after pass. */
static uint32_t stream_crc(uint32_t size, uint32_t bytes)
{
    const fake_file_t *f = NULL;
    uint32_t crc = 0;
    int i;

    for (i = 0; i < fake.file_count; i++) {
        if (strcmp(fake.files[i].path, "/PIPBOY/DATA/RADIO/L.PCM") == 0) {
            f = &fake.files[i];
        }
    }
    while (f != NULL && bytes > 0) {
        uint32_t n = bytes < size ? bytes : size;

        crc = crc32_update(crc, f->data, n);
        bytes -= n;
    }
    return crc;
}

TEST(pcm_streams_in_chunks)
{
    setup(40000, 1); /* five chunks */
    CHECK_INT(dx_radio_play(1, fake.ticks), 0);
    CHECK_INT(dx_radio_state(), DX_RADIO_PCM);
    /* One plays, one waits in the kernel, one waits in RAM. */
    CHECK_INT(fake_audio_ops(FAKE_AU_SAMPLE), 1);
    CHECK_INT(fake_audio_ops(FAKE_AU_QUEUE), 1);
    CHECK_INT(fake_audio_ops(FAKE_AU_BUSY), 1);
    CHECK_INT(fake.audio[0].n, DX_RADIO_CHUNK);
    loop_wake = dx_service_radio.tick(fake.ticks, &svc_flags);
    CHECK_INT(dx_ticks_since(fake.ticks, loop_wake), DX_RADIO_POLL_MS);
    play_for(10000);
    CHECK_INT(fake.au_starts, 1);
    CHECK_INT(dx_radio_underruns(), 0);
    CHECK(fake.au_nexts >= 10);
    CHECK_INT(fake.au_crc, stream_crc(40000, fake.au_bytes));
    CHECK_INT(fake.handles_open, 1);
    dx_radio_stop();
    CHECK_INT(fake.handles_open, 0);
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
}

/* A track that is not a whole number of chunks: the chunk at the end
 * fills on from the start of the next pass, so no chunk is short. */
TEST(pcm_loop_join)
{
    setup(8000 * 2 + 1234, 1);
    dx_radio_play(1, fake.ticks);
    loop_wake = dx_service_radio.tick(fake.ticks, &svc_flags);
    play_for(12000);
    CHECK_INT(fake.au_starts, 1);
    CHECK_INT(dx_radio_underruns(), 0);
    CHECK(fake.au_bytes > 3 * (8000 * 2 + 1234));
    CHECK_INT(fake.au_crc, stream_crc(8000 * 2 + 1234, fake.au_bytes));
    CHECK_INT(fake.handles_open, 1);
    for (int i = 0; i < fake.audio_count; i++) {
        CHECK(fake.audio[i].op != FAKE_AU_QUEUE || fake.audio[i].n == DX_RADIO_CHUNK);
    }
    /* A track of exactly one chunk loops too. */
    setup(8000, 1);
    dx_radio_play(1, fake.ticks);
    loop_wake = dx_service_radio.tick(fake.ticks, &svc_flags);
    play_for(5000);

    CHECK_INT(fake.au_starts, 1);
    CHECK_INT(fake.au_crc, stream_crc(8000, fake.au_bytes));
}

TEST(pcm_busy_answers_keep_the_chunk)
{
    int busy;

    setup(80000, 1);
    dx_radio_play(1, fake.ticks);
    loop_wake = dx_service_radio.tick(fake.ticks, &svc_flags);
    play_for(3000);
    busy = fake_audio_ops(FAKE_AU_BUSY);
    CHECK(busy >= 3);
    /* Each busy chunk is sent again, not skipped: the stream is whole. */
    CHECK_INT(fake.au_crc, stream_crc(80000, fake.au_bytes));
}

TEST(pcm_underrun_restarts)
{
    setup(80000, 1);
    dx_radio_play(1, fake.ticks);
    loop_wake = dx_service_radio.tick(fake.ticks, &svc_flags);
    play_for(1500);
    /* The ROM stalls for 3 s: the queue runs dry. */
    fake.ticks += 3000;
    loop_wake = dx_service_radio.tick(fake.ticks, &svc_flags);
    CHECK_INT(dx_radio_underruns(), 1);
    CHECK_INT(fake.au_starts, 2); /* the next chunk started the sound again */
    CHECK(strstr(fake.log, "deitrix: radio underrun\n") != NULL);
    play_for(4000);
    CHECK_INT(dx_radio_underruns(), 1);
    CHECK_INT(fake.au_crc, stream_crc(80000, fake.au_bytes));
}

TEST(pcm_once_ends)
{
    setup(20000, 1);
    CHECK_INT(dx_radio_play(2, fake.ticks), 0);
    loop_wake = dx_service_radio.tick(fake.ticks, &svc_flags);
    play_for(2400);
    CHECK_INT(dx_radio_state(), DX_RADIO_PCM);
    play_for(1000);
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(loop_wake, 0);
    CHECK_INT(fake.au_bytes, 20000);
    CHECK_INT(fake.handles_open, 0);
    /* UI sounds play again. */
    dx_ui_sound(DX_SND_MOVE);
    CHECK_INT(fake.tone_count, 1);
}

TEST(stop_in_every_state)
{
    setup(40000, 1);
    dx_radio_stop(); /* off: no audio call */
    CHECK_INT(fake.audio_count, 0);
    dx_radio_play(0, fake.ticks);
    dx_radio_stop();
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), 1);
    CHECK_INT(fake_audio_busy(), 0);
    dx_radio_play(1, fake.ticks);
    run_for(1200, dx_service_radio.tick(fake.ticks, &svc_flags));
    dx_radio_stop();
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), 2);
    CHECK_INT(fake.handles_open, 0);
    CHECK_INT(dx_service_radio.tick(fake.ticks, &svc_flags), 0);
    /* Playing another station stops the first one. */
    dx_radio_play(1, fake.ticks);
    dx_radio_play(0, fake.ticks);
    CHECK_INT(fake.handles_open, 0);
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNE);
    dx_service_radio.stop();
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    dx_ui_sound(DX_SND_MOVE);
    CHECK_INT(fake.tone_count, 1);
}

TEST(station_cannot_play)
{
    setup(40000, 1);
    CHECK_INT(dx_radio_play(3, fake.ticks), -1); /* file missing */
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(dx_radio_play(9, fake.ticks), -1);
    CHECK_INT(dx_radio_play(-1, fake.ticks), -1);
    /* Listed with a size, but gone from the card when played. */
    fake_remove_file("/PIPBOY/DATA/RADIO/L.PCM");
    CHECK_INT(dx_radio_play(1, fake.ticks), -1);
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(fake.audio_count, 0);
    /* A read error while streaming stops the radio. */
    setup(40000, 1);
    dx_radio_play(1, fake.ticks);
    fake.read_fail = 1;
    run_for(3000, dx_service_radio.tick(fake.ticks, &svc_flags));
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(fake.handles_open, 0);
}

/* Ticks the radio for `ms` as the loop would and returns every flag
 * the ticks reported. */
static unsigned flags_for(uint32_t ms)
{
    uint32_t end = fake.ticks + ms;
    unsigned all = 0;

    while (loop_wake != 0 && fake.ticks < end) {
        if (dx_ticks_due(fake.ticks, loop_wake)) {
            svc_flags = 0;
            loop_wake = dx_service_radio.tick(fake.ticks, &svc_flags);
            all |= svc_flags;
        } else {
            fake.ticks += dx_ticks_since(fake.ticks, loop_wake);
        }
    }
    fake.ticks = end;
    return all;
}

TEST(radio_reports_what_a_screen_shows)
{
    /* A tune's replay changes nothing shown. */
    setup(40000, 1);
    dx_radio_play(0, fake.ticks);
    svc_flags = 0;
    loop_wake = dx_service_radio.tick(fake.ticks, &svc_flags);
    CHECK_INT(svc_flags, 0);
    CHECK_INT(flags_for(1250 * 3), 0);
    CHECK(fake.seq_count >= 3); /* it replayed */
    /* A stream that plays on: nothing. */
    dx_radio_play(1, fake.ticks);
    loop_wake = dx_service_radio.tick(fake.ticks, &svc_flags);
    CHECK_INT(flags_for(3000), 0);
    /* A read error stops it: a redraw. */
    fake.read_fail = 1;
    CHECK_INT(flags_for(3000), DX_UI_DIRTY);
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    /* The end of a track played once: a redraw. */
    setup(20000, 1);
    dx_radio_play(2, fake.ticks);
    loop_wake = dx_service_radio.tick(fake.ticks, &svc_flags);
    CHECK_INT(flags_for(2400), 0);
    CHECK_INT(flags_for(1000), DX_UI_DIRTY);
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    /* Off: a tick reports nothing. */
    svc_flags = 0;
    CHECK_INT(dx_service_radio.tick(fake.ticks, &svc_flags), 0);
    CHECK_INT(svc_flags, 0);
}

TEST(volume)
{
    setup(8000, 1);
    CHECK_INT(dx_radio_set_volume(40), 0);
    CHECK_INT(fake.volume, 40);
    CHECK_INT(dx_radio_set_volume(101), -1);
    CHECK_INT(dx_radio_set_volume(-1), -1);
    CHECK_INT(fake.volume, 40);
    CHECK_INT(dx_radio_set_volume(0), 0);
    CHECK_INT(fake.volume, 0);
}

TEST(radio_failed_names_the_station)
{
    setup(40000, 1);
    CHECK_INT(dx_radio_failed(), -1);
    /* A file listed missing. */
    CHECK_INT(dx_radio_play(3, fake.ticks), -1);
    CHECK_INT(dx_radio_failed(), 3);
    /* A good start clears it, a stop too. */
    CHECK_INT(dx_radio_play(0, fake.ticks), 0);
    CHECK_INT(dx_radio_failed(), -1);
    dx_radio_play(3, fake.ticks);
    dx_radio_stop();
    CHECK_INT(dx_radio_failed(), -1);
    /* A bad index names nothing. */
    CHECK_INT(dx_radio_play(9, fake.ticks), -1);
    CHECK_INT(dx_radio_failed(), -1);
    /* Gone from the card when played. */
    fake_remove_file("/PIPBOY/DATA/RADIO/O.PCM");
    CHECK_INT(dx_radio_play(2, fake.ticks), -1);
    CHECK_INT(dx_radio_failed(), 2);
    /* A read error while streaming. */
    dx_radio_play(1, fake.ticks);
    CHECK_INT(dx_radio_failed(), -1);
    fake.read_fail = 1;
    run_for(3000, dx_service_radio.tick(fake.ticks, &svc_flags));
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(dx_radio_failed(), 1);
    fake.read_fail = 0;
    /* A track played once that ends is no failure. */
    setup(20000, 1);
    dx_radio_play(2, fake.ticks);
    run_for(4000, dx_service_radio.tick(fake.ticks, &svc_flags));
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(dx_radio_failed(), -1);
    dx_service_radio.init(fake.ticks);
    CHECK_INT(dx_radio_failed(), -1);
}

/* ---- Autosave ------------------------------------------------------------ */

static dx_settings_t settings;
static dx_items_t items;

static void save_setup(void)
{
    static const char ini[] = "version = 1\n[categories]\nm = MISC\n[item.a]\nname = A\ncat = m\n";

    fake_reset();
    dx_settings_defaults(&settings, 50);
    dx_items_load(&items, (const uint8_t *)ini, (int32_t)strlen(ini));
    dx_autosave_attach(&settings, &items);
    dx_service_autosave.init(fake.ticks);
}

TEST(autosave_quiet_period)
{
    uint32_t t0, wake;

    save_setup();
    CHECK_INT(dx_service_autosave.tick(fake.ticks, &svc_flags), 0); /* nothing changed */
    t0 = fake.ticks;
    dx_settings_set_tab(&settings, 2);
    wake = dx_service_autosave.tick(fake.ticks, &svc_flags);
    CHECK_INT(dx_ticks_since(t0, wake), DX_SAVE_QUIET_MS);
    /* Another change 1500 ms later moves the wake. */
    fake.ticks += 1500;
    dx_items_add(&items, 0, 1);
    wake = dx_service_autosave.tick(fake.ticks, &svc_flags);
    CHECK_INT(dx_ticks_since(t0, wake), 1500 + DX_SAVE_QUIET_MS);
    fake.ticks += 1999;
    CHECK_INT(dx_service_autosave.tick(fake.ticks, &svc_flags), wake);
    CHECK_INT(fake.save_writes, 0);
    fake.ticks += 1;
    CHECK_INT(dx_service_autosave.tick(fake.ticks, &svc_flags), 0);
    CHECK_INT(fake.save_writes, 2); /* both saves, once */
    CHECK(fake_find_save("DEITRIX") != NULL && fake_find_save("INV") != NULL);
    CHECK_INT(fake_find_save("DEITRIX")->size, 20);
    CHECK_INT(fake_find_save("DEITRIX")->data[12], 2);
    CHECK_INT(fake_find_save("INV")->size, 28);
    CHECK(strstr(fake.log, "deitrix: save DEITRIX.SAV ok\ndeitrix: save INV.SAV ok\n") != NULL);
    CHECK_INT(dx_autosave_pending(), 0);
}

TEST(autosave_burst_writes_once_at_the_max)
{
    uint32_t t0 = 0, wake = 0;
    int i;

    save_setup();
    for (i = 0; i < 40; i++) {
        if (i == 0) {
            t0 = fake.ticks;
        }
        dx_items_add(&items, 0, 1);
        wake = dx_service_autosave.tick(fake.ticks, &svc_flags);
        if (fake.save_writes > 0) {
            break;
        }
        CHECK(wake != 0 && dx_ticks_since(t0, wake) <= DX_SAVE_MAX_MS);
        fake.ticks += 500;
    }
    /* A change every 500 ms: one write, 10 s after the first change. */
    CHECK_INT(fake.save_writes, 1);
    CHECK_INT(dx_ticks_since(t0, fake.ticks), DX_SAVE_MAX_MS);
    CHECK(fake_find_save("DEITRIX") == NULL);
}

TEST(autosave_flush)
{
    save_setup();
    dx_settings_set_volume(&settings, 10);
    CHECK_INT(dx_autosave_flush(fake.ticks), 0);
    CHECK_INT(fake.save_writes, 1);
    CHECK_INT(dx_service_autosave.tick(fake.ticks, &svc_flags), 0);
    CHECK_INT(dx_autosave_flush(fake.ticks), 0); /* nothing left */
    CHECK_INT(fake.save_writes, 1);
    /* stop flushes too. */
    dx_items_toggle_marked(&items, 0);
    dx_service_autosave.stop();
    CHECK_INT(fake.save_writes, 2);
}

TEST(autosave_retry_bounded)
{
    uint32_t wake, t;

    save_setup();
    svc_flags = 0;
    dx_settings_set_tab(&settings, 1);
    fake.save_fail = 100;
    wake = dx_service_autosave.tick(fake.ticks, &svc_flags);
    fake.ticks += DX_SAVE_QUIET_MS;
    wake = dx_service_autosave.tick(fake.ticks, &svc_flags);
    CHECK_INT(fake.save_writes, 1);
    CHECK(strstr(fake.log, "deitrix: save DEITRIX.SAV failed\n") != NULL);
    CHECK_INT(dx_ticks_since(fake.ticks, wake), DX_SAVE_RETRY_MS);
    CHECK_INT(dx_autosave_pending(), 1);
    /* Not before the retry time, even with a new change. */
    t = fake.ticks;
    fake.ticks += 100;
    dx_settings_set_tab(&settings, 2);
    CHECK_INT(dx_service_autosave.tick(fake.ticks, &svc_flags), wake);
    CHECK_INT(fake.save_writes, 1);
    fake.ticks = t + DX_SAVE_RETRY_MS;
    wake = dx_service_autosave.tick(fake.ticks, &svc_flags);
    CHECK_INT(fake.save_writes, 2);
    fake.ticks += DX_SAVE_RETRY_MS;
    wake = dx_service_autosave.tick(fake.ticks, &svc_flags);
    fake.ticks += DX_SAVE_RETRY_MS;
    wake = dx_service_autosave.tick(fake.ticks, &svc_flags);
    /* 1 try and 3 retries, then it gives up until the next change. */
    CHECK_INT(fake.save_writes, 4);
    CHECK_INT(wake, 0);
    CHECK_INT(dx_autosave_pending(), 0);
    CHECK_INT(dx_autosave_unsaved(), 1);
    CHECK(strstr(fake.log, "deitrix: save gave up\n") != NULL);
    /* The changes stayed unsaved past DX_SAVE_MARK_MS: the mark is on,
     * with one redraw for it. */
    CHECK_INT(svc_flags, DX_UI_DIRTY);
    CHECK_INT(dx_autosave_marked(), 1);
    /* The next change tries again, and a retry that works ends it. */
    fake.save_fail = 1;
    dx_settings_set_tab(&settings, 3);
    dx_service_autosave.tick(fake.ticks, &svc_flags);
    fake.ticks += DX_SAVE_QUIET_MS;
    wake = dx_service_autosave.tick(fake.ticks, &svc_flags);
    CHECK_INT(fake.save_writes, 5);
    fake.ticks += DX_SAVE_RETRY_MS;
    CHECK_INT(dx_service_autosave.tick(fake.ticks, &svc_flags), 0);
    CHECK_INT(fake.save_writes, 6);
    CHECK_INT(fake_find_save("DEITRIX")->data[12], 3);
}

/* Runs the autosave's tick at every wake it asks for, and at `step`
 * ms at most, until `until` ms after t0. Returns the redraws it asked. */
static int run_saves(uint32_t t0, uint32_t until, uint32_t step)
{
    int redraws = 0;

    while (dx_ticks_since(t0, fake.ticks) < until) {
        unsigned flags = 0;
        uint32_t wake = dx_service_autosave.tick(fake.ticks, &flags);
        uint32_t d = step;

        if (flags & DX_UI_DIRTY) {
            redraws++;
        }
        if (wake != 0 && dx_ticks_since(fake.ticks, wake) < d) {
            d = dx_ticks_since(fake.ticks, wake);
        }
        fake.ticks += d == 0 ? 1 : d;
    }
    return redraws;
}

TEST(autosave_mark_on_a_failing_card_and_off_when_it_recovers)
{
    uint32_t t0;
    unsigned flags = 0;
    uint32_t wake;

    save_setup();
    fake.save_fail = 1000;
    t0 = fake.ticks;
    dx_settings_set_tab(&settings, 1);
    /* Not before DX_SAVE_MARK_MS, though the first write failed. */
    CHECK_INT(run_saves(t0, DX_SAVE_MARK_MS - 1, 1000), 0);
    CHECK_INT(dx_autosave_marked(), 0);
    CHECK(fake.save_writes >= 1);
    /* The tick wakes at DX_SAVE_MARK_MS itself, even between retries. */
    fake.ticks = t0 + DX_SAVE_MARK_MS - 1;
    wake = dx_service_autosave.tick(fake.ticks, &flags);
    CHECK_INT(dx_ticks_since(t0, wake), DX_SAVE_MARK_MS);
    fake.ticks = wake;
    dx_service_autosave.tick(fake.ticks, &flags);
    CHECK_INT(flags, DX_UI_DIRTY);
    CHECK_INT(dx_autosave_marked(), 1);
    CHECK(strstr(fake.log, "deitrix: unsaved mark on\n") != NULL);
    /* It stays on after the retries give up, with no more redraws. */
    CHECK_INT(run_saves(t0, 60000, 1000), 0);
    CHECK_INT(dx_autosave_marked(), 1);
    CHECK(strstr(fake.log, "deitrix: save gave up\n") != NULL);
    /* The card heals; the next change reaches it and the mark goes. */
    fake.save_fail = 0;
    dx_settings_set_tab(&settings, 2);
    t0 = fake.ticks;
    CHECK_INT(run_saves(t0, DX_SAVE_QUIET_MS + 1, 1000), 1);
    CHECK_INT(dx_autosave_unsaved(), 0);
    CHECK_INT(dx_autosave_marked(), 0);
    CHECK(strstr(fake.log, "deitrix: unsaved mark off\n") != NULL);
}

TEST(autosave_mark_never_on_a_healthy_card)
{
    uint32_t t0;
    int i;

    save_setup();
    t0 = fake.ticks;
    /* A change every 500 ms for a minute, then quiet. */
    for (i = 0; i < 120; i++) {
        dx_items_add(&items, 0, i % 2 ? -1 : 1);
        CHECK_INT(run_saves(fake.ticks, 500, 100), 0);
        CHECK_INT(dx_autosave_marked(), 0);
    }
    CHECK_INT(run_saves(fake.ticks, 20000, 1000), 0);
    CHECK_INT(dx_autosave_marked(), 0);
    CHECK_INT(dx_autosave_unsaved(), 0);
    CHECK(dx_ticks_since(t0, fake.ticks) > 60000);
    CHECK(strstr(fake.log, "unsaved mark") == NULL);
}

static int count_in_log(const char *what)
{
    int n = 0;
    const char *p = fake.log;

    while ((p = strstr(p, what)) != NULL) {
        n++;
        p += strlen(what);
    }
    return n;
}

/* Runs the service's ticks for `ms`, waking when it asks to. */
static void run_ticks(uint32_t ms)
{
    uint32_t end = fake.ticks + ms;

    while (fake.ticks < end) {
        uint32_t wake = dx_service_autosave.tick(fake.ticks, &svc_flags);

        fake.ticks = (wake != 0 && wake > fake.ticks && wake < end) ? wake : fake.ticks + 1000;
    }
}

/* After the give-up the changes stay unsaved, the ticks stop writing,
 * and each flush tries once more until the card works again. */
TEST(autosave_gave_up_keeps_changes_unsaved)
{
    int i, writes;

    save_setup();
    fake.save_fail = 1000000;
    dx_settings_set_tab(&settings, 1);
    run_ticks(DX_SAVE_QUIET_MS + DX_SAVE_RETRIES * DX_SAVE_RETRY_MS + 1000);
    CHECK_INT(fake.save_writes, 1 + DX_SAVE_RETRIES);
    CHECK_INT(count_in_log("deitrix: save gave up\n"), 1);
    CHECK_INT(dx_autosave_unsaved(), 1);
    CHECK_INT(dx_autosave_pending(), 0);
    /* An hour of ticks writes nothing more. */
    run_ticks(3600u * 1000u);
    CHECK_INT(fake.save_writes, 1 + DX_SAVE_RETRIES);
    CHECK_INT(count_in_log("deitrix: save gave up\n"), 1);
    /* Each flush makes one attempt and says the change is not saved. */
    for (i = 0; i < 3; i++) {
        writes = fake.save_writes;
        CHECK_INT(dx_autosave_flush(fake.ticks), 1);
        CHECK_INT(fake.save_writes, writes + 1);
        CHECK_INT(dx_autosave_unsaved(), 1);
    }
    CHECK_INT(count_in_log("deitrix: save gave up\n"), 1);
    run_ticks(60000);
    CHECK_INT(fake.save_writes, 1 + DX_SAVE_RETRIES + 3);
    /* The card works again: the next flush writes it. */
    fake.save_fail = 0;
    CHECK_INT(dx_autosave_flush(fake.ticks), 0);
    CHECK_INT(fake.save_writes, 1 + DX_SAVE_RETRIES + 4);
    CHECK_INT(dx_autosave_unsaved(), 0);
    CHECK(fake_find_save("DEITRIX") != NULL && fake_find_save("DEITRIX")->data[12] == 1);
    CHECK_INT(dx_autosave_flush(fake.ticks), 0);
    CHECK_INT(fake.save_writes, 1 + DX_SAVE_RETRIES + 4);
}

/* A new change after a give-up starts a fresh round of retries. */
TEST(autosave_change_after_give_up_retries_again)
{
    save_setup();
    fake.save_fail = 1000000;
    dx_settings_set_tab(&settings, 1);
    run_ticks(DX_SAVE_QUIET_MS + DX_SAVE_RETRIES * DX_SAVE_RETRY_MS + 1000);
    CHECK_INT(fake.save_writes, 1 + DX_SAVE_RETRIES);
    dx_settings_set_tab(&settings, 2);
    CHECK(dx_service_autosave.tick(fake.ticks, &svc_flags) != 0);
    CHECK_INT(dx_autosave_pending(), 1);
    run_ticks(DX_SAVE_QUIET_MS + DX_SAVE_RETRIES * DX_SAVE_RETRY_MS + 1000);
    CHECK_INT(fake.save_writes, 2 * (1 + DX_SAVE_RETRIES));
    CHECK_INT(count_in_log("deitrix: save gave up\n"), 2);
    CHECK_INT(dx_autosave_unsaved(), 1);
    /* A retry that works ends it. */
    dx_settings_set_tab(&settings, 3);
    fake.save_fail = 1;
    run_ticks(DX_SAVE_QUIET_MS + DX_SAVE_RETRY_MS + 1000);
    CHECK_INT(fake.save_writes, 2 * (1 + DX_SAVE_RETRIES) + 2);
    CHECK_INT(dx_autosave_unsaved(), 0);
    CHECK(fake_find_save("DEITRIX") != NULL && fake_find_save("DEITRIX")->data[12] == 3);
}

/* A save that fails does not hold back the other one. */
TEST(autosave_saves_are_independent)
{
    save_setup();
    fake.save_fail = 1000000;
    fake.save_fail_only = DX_SETTINGS_NAME;
    dx_settings_set_tab(&settings, 1);
    dx_items_add(&items, 0, 2);
    run_ticks(DX_SAVE_QUIET_MS + DX_SAVE_RETRIES * DX_SAVE_RETRY_MS + 1000);
    CHECK(fake_find_save("INV") != NULL);
    CHECK(fake_find_save("DEITRIX") == NULL);
    CHECK_INT(count_in_log("deitrix: save INV.SAV ok\n"), 1);
    CHECK_INT(count_in_log("deitrix: save DEITRIX.SAV failed\n"), 1 + DX_SAVE_RETRIES);
    CHECK_INT(dx_autosave_unsaved(), 1);
    /* A new INV change writes INV only: the stalled save waits for a
     * flush or its own change. */
    dx_items_add(&items, 0, 1);
    run_ticks(DX_SAVE_QUIET_MS + 1000);
    CHECK_INT(count_in_log("deitrix: save INV.SAV ok\n"), 2);
    CHECK_INT(count_in_log("deitrix: save DEITRIX.SAV failed\n"), 1 + DX_SAVE_RETRIES);
    CHECK_INT(dx_autosave_flush(fake.ticks), 1);
    CHECK_INT(count_in_log("deitrix: save DEITRIX.SAV failed\n"), 2 + DX_SAVE_RETRIES);
    CHECK_INT(count_in_log("deitrix: save INV.SAV ok\n"), 2);
    fake.save_fail_only = NULL;
    fake.save_fail = 0;
}

/* The retries keep their 5 s spacing across the tick wrap, and the
 * give-up still stops them. */
TEST(autosave_retries_across_the_tick_wrap)
{
    uint32_t wake;
    int i;

    save_setup();
    fake.save_fail = 1000000;
    fake.ticks = DX_TICKS_MASK - DX_SAVE_QUIET_MS - 4998;
    dx_settings_set_tab(&settings, 1);
    dx_service_autosave.tick(fake.ticks, &svc_flags);
    fake.ticks = dx_ticks_add(fake.ticks, DX_SAVE_QUIET_MS);
    wake = dx_service_autosave.tick(fake.ticks, &svc_flags);
    CHECK_INT(fake.save_writes, 1);
    CHECK_INT(wake, 1); /* 5000 ms later, past the wrap */
    for (i = 0; i < DX_SAVE_RETRIES; i++) {
        uint32_t before = wake;

        fake.ticks = (before + DX_TICKS_MASK) & DX_TICKS_MASK; /* 1 ms early */
        CHECK_INT(dx_service_autosave.tick(fake.ticks, &svc_flags), before);
        CHECK_INT(fake.save_writes, 1 + i);
        fake.ticks = before;
        wake = dx_service_autosave.tick(fake.ticks, &svc_flags);
        CHECK_INT(fake.save_writes, 2 + i);
    }
    CHECK_INT(wake, 0);
    CHECK_INT(count_in_log("deitrix: save gave up\n"), 1);
    CHECK_INT(dx_autosave_unsaved(), 1);
    fake.save_fail = 0;
}

TEST(autosave_across_the_tick_wrap)
{
    uint32_t wake;

    save_setup();
    fake.ticks = DX_TICKS_MASK - 999; /* 1000 ms before the wrap */
    dx_settings_set_tab(&settings, 4);
    wake = dx_service_autosave.tick(fake.ticks, &svc_flags);
    CHECK_INT(wake, 1000); /* 2000 ms later, past the wrap */
    fake.ticks = 999;
    CHECK_INT(dx_service_autosave.tick(fake.ticks, &svc_flags), wake);
    CHECK_INT(fake.save_writes, 0);
    fake.ticks = 1000;
    CHECK_INT(dx_service_autosave.tick(fake.ticks, &svc_flags), 0);
    CHECK_INT(fake.save_writes, 1);
}

TEST(radio_across_the_tick_wrap)
{
    setup(40000, 1);
    fake.ticks = DX_TICKS_MASK - 2000;
    dx_radio_play(1, fake.ticks);
    loop_wake = dx_service_radio.tick(fake.ticks, &svc_flags);
    CHECK(loop_wake != 0);
    play_for(6000);
    CHECK(fake.ticks < 10000);
    CHECK_INT(dx_radio_underruns(), 0);
    CHECK_INT(fake.au_crc, stream_crc(40000, fake.au_bytes));
}

/* ---- Uptime -------------------------------------------------------------- */

TEST(uptime_across_one_and_two_wraps)
{
    unsigned flags = 0;
    uint32_t ms = 0;

    dx_uptime_reset(0);
    dx_service_uptime.init(0);
    /* The service samples at least once an hour. */
    CHECK_INT(dx_service_uptime.tick(1000, &flags), 1000 + DX_UPTIME_SAMPLE_MS);
    CHECK_INT(flags, 0);
    CHECK_INT(dx_uptime_s(0x7fffffffu, &ms), 2147483);
    CHECK_INT(ms, 647);
    /* One wrap: 2^31 + 352 ms. */
    CHECK_INT(dx_service_uptime.tick(352, &flags), 352 + DX_UPTIME_SAMPLE_MS);
    CHECK_INT(dx_uptime_s(352, &ms), 2147484);
    CHECK_INT(ms, 0);
    /* Hourly samples up to the next wrap, then past it: 2^32 + 10 ms. */
    {
        uint32_t t = 352;

        while (t < 0x7fffffffu - DX_UPTIME_SAMPLE_MS) {
            t = dx_service_uptime.tick(t, &flags);
        }
    }
    CHECK_INT(dx_uptime_s(0x7fffffffu, &ms), 4294967);
    CHECK_INT(ms, 295);
    CHECK_INT(dx_uptime_s(10, &ms), 4294967);
    CHECK_INT(ms, 306);
    CHECK_INT(dx_uptime_s(1000, NULL), 4294968);
    /* A clock read a little out of order is not a wrap. */
    CHECK_INT(dx_uptime_s(900, NULL), 4294968);
    CHECK_INT(dx_uptime_s(2000, NULL), 4294969);
    CHECK_INT(flags, 0);
}

/* ---- The stored sound levels ------------------------------------------- */

/* save_setup on a fake kernel of ABI 1.6. */
static void levels_setup(void)
{
    save_setup();
    fake.sysinfo.abi_version = DX_ABI_1_6;
}

static int stores_tried(void)
{
    return count_in_log("deitrix: save PIPOS.SET ");
}

TEST(levels_store_after_the_quiet_time)
{
    uint32_t t0, wake;

    levels_setup();
    t0 = fake.ticks;
    dx_autosave_note_levels();
    wake = dx_service_autosave.tick(fake.ticks, &svc_flags);
    CHECK_INT(dx_ticks_since(t0, wake), DX_SAVE_QUIET_MS);
    CHECK_INT(dx_autosave_pending(), 1);
    fake.ticks += DX_SAVE_QUIET_MS - 1;
    CHECK_INT(dx_service_autosave.tick(fake.ticks, &svc_flags), wake);
    CHECK_INT(fake.store_count, 0);
    fake.ticks += 1;
    CHECK_INT(dx_service_autosave.tick(fake.ticks, &svc_flags), 0);
    CHECK_INT(fake.store_count, 1);
    CHECK_INT(fake.save_writes, 0); /* the two saves had no change */
    CHECK(strstr(fake.log, "deitrix: save PIPOS.SET ok\n") != NULL);
    CHECK_INT(dx_autosave_pending(), 0);
    CHECK_INT(dx_autosave_unsaved(), 0);
}

TEST(levels_burst_stores_once)
{
    int i;

    levels_setup();
    /* Twenty steps 100 ms apart, then quiet: one store. */
    for (i = 0; i < 20; i++) {
        dx_autosave_note_levels();
        dx_service_autosave.tick(fake.ticks, &svc_flags);
        fake.ticks += 100;
    }
    run_ticks(DX_SAVE_QUIET_MS + 1000);
    CHECK_INT(fake.store_count, 1);
    CHECK_INT(stores_tried(), 1);
}

TEST(levels_steps_that_go_on_store_at_the_max)
{
    uint32_t t0;
    int i;

    levels_setup();
    t0 = fake.ticks;
    for (i = 0; i < 40 && fake.store_count == 0; i++) {
        dx_autosave_note_levels();
        dx_service_autosave.tick(fake.ticks, &svc_flags);
        if (fake.store_count == 0) {
            fake.ticks += 500;
        }
    }
    CHECK_INT(fake.store_count, 1);
    CHECK_INT(dx_ticks_since(t0, fake.ticks), DX_SAVE_MAX_MS);
}

/* A store that fails retries as a save does, with the code in its line. */
static void store_fails_with(int32_t rc)
{
    char want[48];
    uint32_t t0;
    int tries;

    levels_setup();
    tfmt(want, sizeof(want), "deitrix: save PIPOS.SET failed rc=%d\n", (int)rc);
    fake.store_fail = 1000000;
    fake.store_rc = rc;
    t0 = fake.ticks;
    dx_autosave_note_levels();
    /* The first try and three retries, 5 s apart, then the give-up. */
    CHECK_INT(run_saves(t0, DX_SAVE_MARK_MS - 1, 500), 0);
    CHECK_INT(count_in_log(want), 2); /* at 2 s and 7 s */
    CHECK_INT(dx_autosave_marked(), 0);
    CHECK_INT(run_saves(t0, DX_SAVE_MARK_MS + 1, 1), 1);
    CHECK_INT(dx_autosave_marked(), 1);
    run_ticks(60000);
    CHECK_INT(count_in_log(want), 1 + DX_SAVE_RETRIES);
    CHECK_INT(count_in_log("deitrix: save gave up\n"), 1);
    CHECK_INT(dx_autosave_pending(), 0);
    CHECK_INT(dx_autosave_unsaved(), 1);
    CHECK_INT(fake.store_count, 0);
    /* A flush tries once. */
    CHECK_INT(dx_autosave_flush(fake.ticks), 1);
    CHECK_INT(count_in_log(want), 2 + DX_SAVE_RETRIES);
    /* A new step starts a fresh round. */
    dx_autosave_note_levels();
    CHECK(dx_service_autosave.tick(fake.ticks, &svc_flags) != 0);
    CHECK_INT(dx_autosave_pending(), 1);
    run_ticks(DX_SAVE_QUIET_MS + DX_SAVE_RETRIES * DX_SAVE_RETRY_MS + 1000);
    tries = count_in_log(want);
    CHECK_INT(tries, 2 + 2 * DX_SAVE_RETRIES + 1);
    /* The card heals: the next step stores and the mark goes. */
    fake.store_fail = 0;
    dx_autosave_note_levels();
    t0 = fake.ticks;
    CHECK_INT(run_saves(t0, DX_SAVE_QUIET_MS + 1, 1000), 1);
    CHECK_INT(fake.store_count, 1);
    CHECK_INT(dx_autosave_unsaved(), 0);
    CHECK_INT(dx_autosave_marked(), 0);
}

TEST(levels_store_fails_on_a_card_error)
{
    store_fails_with(DX_EIO);
}

TEST(levels_store_fails_on_a_full_card)
{
    store_fails_with(DX_ENOSPC);
}

/* A failing store leaves the two saves alone, and they come first. */
TEST(levels_store_failing_leaves_the_saves)
{
    const char *at_save, *at_store;

    levels_setup();
    fake.store_fail = 1000000;
    fake.store_rc = DX_EIO;
    dx_settings_set_tab(&settings, 1);
    dx_items_add(&items, 0, 2);
    dx_autosave_note_levels();
    run_ticks(DX_SAVE_QUIET_MS + DX_SAVE_RETRIES * DX_SAVE_RETRY_MS + 1000);
    CHECK_INT(count_in_log("deitrix: save DEITRIX.SAV ok\n"), 1);
    CHECK_INT(count_in_log("deitrix: save INV.SAV ok\n"), 1);
    CHECK_INT(count_in_log("deitrix: save PIPOS.SET failed rc=-5\n"), 1 + DX_SAVE_RETRIES);
    at_save = strstr(fake.log, "deitrix: save INV.SAV ok\n");
    at_store = strstr(fake.log, "deitrix: save PIPOS.SET failed");
    CHECK(at_save != NULL && at_store != NULL && at_save < at_store);
    CHECK_INT(fake.save_writes, 2);
    CHECK_INT(dx_autosave_unsaved(), 1);
    fake.store_fail = 0;
}

/* Before ABI 1.6 a level change counts nothing and calls nothing. */
TEST(levels_nothing_before_1_6)
{
    save_setup();
    fake.sysinfo.abi_version = DX_ABI_1_5;
    dx_autosave_note_levels();
    CHECK_INT(dx_service_autosave.tick(fake.ticks, &svc_flags), 0);
    run_ticks(DX_SAVE_MAX_MS + 1000);
    CHECK_INT(fake.level_calls, 0);
    CHECK_INT(dx_autosave_unsaved(), 0);
    CHECK_INT(dx_autosave_flush(fake.ticks), 0);
    CHECK_INT(fake.level_calls, 0);
}

/* The Volume row of RADIO, with no station, on a fake of `abi`. */
static void master_setup(uint32_t abi)
{
    fake_reset();
    fake.sysinfo.abi_version = abi;
    dx_ui_sound_block(0);
    dx_content_load();
    dx_content_load_saves(80);
    dx_radio_attach(dx_content_radio());
    dx_radio_screen_reset();
    dx_autosave_attach(dx_content_settings(), dx_content_items());
    dx_service_autosave.init(fake.ticks);
}

static unsigned master_key(int type)
{
    dx_ui_event_t ev = { type, 0, 0 };

    return dx_screen_radio.event(dx_screen_radio.st, &ev);
}

TEST(levels_master_change_stores_on_1_6)
{
    master_setup(DX_ABI_1_6);
    master_key(DX_UI_PAGE_PREV);
    CHECK_INT(dx_content_settings()->volume, 70);
    run_ticks(DX_SAVE_QUIET_MS + 1000);
    CHECK(fake_find_save("DEITRIX") != NULL);
    CHECK_INT(fake.store_count, 1);
    CHECK_INT(fake.stored[4], 70);
    CHECK_INT(stores_tried(), 1);
}

TEST(levels_master_change_saves_only_on_1_5)
{
    master_setup(DX_ABI_1_5);
    master_key(DX_UI_PAGE_PREV);
    run_ticks(DX_SAVE_QUIET_MS + 1000);
    CHECK(fake_find_save("DEITRIX") != NULL);
    CHECK_INT(fake.level_calls, 0);
    CHECK_INT(stores_tried(), 0);
}

/* A tab change, a station and the UI sounds setting ask for no store. */
TEST(levels_other_changes_store_nothing)
{
    static const uint32_t abis[] = { 0, DX_ABI_1_5, DX_ABI_1_6 };
    size_t i;

    for (i = 0; i < sizeof(abis) / sizeof(abis[0]); i++) {
        save_setup();
        fake.sysinfo.abi_version = abis[i];
        dx_settings_set_tab(&settings, 2);
        dx_settings_set_station(&settings, 3);
        dx_settings_set_ui_sound(&settings, DX_UI_SOUND_OFF);
        run_ticks(DX_SAVE_MAX_MS + 1000);
        CHECK(fake_find_save("DEITRIX") != NULL);
        CHECK_INT(fake.level_calls, 0);
        CHECK_INT(count_in_log("deitrix: save PIPOS.SET"), 0);
        setup(40000, 1);
        fake.sysinfo.abi_version = abis[i];
        dx_service_autosave.init(fake.ticks);
        CHECK_INT(dx_radio_play(0, fake.ticks), 0);
        run_for(3000, dx_service_radio.tick(fake.ticks, &svc_flags));
        CHECK_INT(dx_radio_play(1, fake.ticks), 0);
        run_for(3000, dx_service_radio.tick(fake.ticks, &svc_flags));
        run_ticks(DX_SAVE_MAX_MS + 1000);
        CHECK_INT(fake.level_calls, 0);
        CHECK_INT(fake.store_count, 0);
        CHECK_INT(count_in_log("deitrix: save PIPOS.SET"), 0);
    }
}

/* The master at start, as dx_main runs it: the kernel started at
 * `kernel`, the save holds `saved`. Returns the stores after the quiet
 * time. */
static int start_with(uint32_t abi, uint32_t kernel, uint8_t saved)
{
    dx_settings_t saved_settings;
    uint8_t buf[DX_SETTINGS_SIZE];
    int32_t volume;

    fake_reset();
    fake.sysinfo.abi_version = abi;
    dx_settings_defaults(&saved_settings, saved);
    dx_settings_encode(&saved_settings, buf);
    fake_put_save(DX_SETTINGS_NAME, buf, DX_SETTINGS_SIZE);
    fake.volume = kernel;
    dx_content_load();
    volume = dx_start_volume();
    dx_content_load_saves(volume < 0 ? 100 : (uint8_t)volume);
    CHECK_INT(dx_content_settings()->volume, saved);
    dx_autosave_attach(dx_content_settings(), dx_content_items());
    dx_service_autosave.init(fake.ticks);
    dx_start_levels(volume);
    run_ticks(DX_SAVE_QUIET_MS + 1000);
    return fake.store_count;
}

TEST(start_stores_a_saved_master_that_differs)
{
    CHECK_INT(start_with(DX_ABI_1_6, 80, 40), 1);
    CHECK_INT(fake.stored[4], 40);
    CHECK_INT(fake.volume, 40);
    CHECK_INT(count_in_log("deitrix: save PIPOS.SET ok\n"), 1);
}

TEST(start_stores_nothing_when_they_agree)
{
    CHECK_INT(start_with(DX_ABI_1_6, 60, 60), 0);
    CHECK_INT(count_in_log("deitrix: save PIPOS.SET"), 0);
}

TEST(start_stores_nothing_before_1_6)
{
    CHECK_INT(start_with(DX_ABI_1_5, 80, 40), 0);
    CHECK_INT(count_in_log("deitrix: save PIPOS.SET"), 0);
    CHECK_INT(fake.level_calls, 0);
}
