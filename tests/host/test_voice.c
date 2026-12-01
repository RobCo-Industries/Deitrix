/* The voice service plays an audio item beside the radio, against the
 * fake audio, card and clock. */
#include "rc_test.h"
#include "tfmt.h"

#include <string.h>

#include <robco/crc32.h>

#include "app.h"
#include "fake_platform.h"
#include "services/services.h"

#define CHECK_INT(a, b) CHECK_EQ((int64_t)(a), (int64_t)(b))

static dx_radio_t radio;
static unsigned svc_flags;
static uint32_t loop_wake;

/* Station 1 a tune, station 2 a track whose file is missing. */
static void setup(void)
{
    static const char ini[] = "version = 1\n"
                              "[station.1]\nname = Tune\nkind = tune\nfile = T.TUN\n"
                              "[station.2]\nname = Gone\nkind = pcm\nfile = G.PCM\n";
    static const char tune[] = "version 1\nC4 D4 R/8\n";

    fake_reset();
    fake.ticks = 1000;
    dx_ui_sound_block(0);
    dx_radio_load(&radio, (const uint8_t *)ini, (int32_t)strlen(ini));
    dx_radio_set_tune(&radio, 0, (const uint8_t *)tune, (int32_t)strlen(tune));
    dx_radio_set_pcm(&radio, 1, DX_FILE_MISSING);
    dx_radio_attach(&radio);
    dx_service_radio.init(fake.ticks);
    loop_wake = 0;
    svc_flags = 0;
}

static const dx_holo_t *row(const char *file)
{
    int i;

    for (i = 0; i < fake.holo_count; i++) {
        if (strcmp(fake.holos[i].file, file) == 0) {
            return &fake.holos[i];
        }
    }
    return NULL;
}

/* Runs the service as the loop would: tick at each wake time, then
 * moves the clock to the next one. */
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

static void tick(void)
{
    loop_wake = dx_service_radio.tick(fake.ticks, &svc_flags);
}

/* Plays the item of `file` and runs the first tick. */
static int play(const char *file)
{
    int rc = dx_voice_play(row(file));

    tick();
    return rc;
}

static uint8_t *add_v(int slot)
{
    return fake_add_item("VOICE.HTP", DX_HOLO_AUDIO, "Field recording", slot, DX_RATE_LO, 0,
                         48000);
}

static uint8_t payload(uint32_t i)
{
    return (uint8_t)(i * 7u + i / 300u);
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static int log_has(const char *s)
{
    return strstr(fake.log, s) != NULL;
}

static int log_count(const char *s)
{
    const char *p = fake.log;
    int n = 0;

    while ((p = strstr(p, s)) != NULL) {
        n++;
        p += strlen(s);
    }
    return n;
}

/* The audio call after the last of op `op`, or NULL. */
static const fake_audio_t *last_op(int op)
{
    int i;

    for (i = fake.audio_count - 1; i >= 0; i--) {
        if (fake.audio[i].op == op) {
            return &fake.audio[i];
        }
    }
    return NULL;
}

/* A field of the last call of op `op`, or -1 when none came. */
static int64_t last_first(int op)
{
    const fake_audio_t *a = last_op(op);

    return a != NULL ? (int64_t)a->first : -1;
}

static int64_t last_n(int op)
{
    const fake_audio_t *a = last_op(op);

    return a != NULL ? (int64_t)a->n : -1;
}

static int last_call(void)
{
    return fake.audio_count > 0 ? fake.audio[fake.audio_count - 1].op : -1;
}

TEST(item_streams_one_second_chunks_as_a_recording)
{
    int i;

    setup();
    add_v(0);
    CHECK_INT(play("VOICE.HTP"), 0);
    play_for(3000);
    CHECK_INT(dx_radio_state(), DX_RADIO_ITEM);
    CHECK_INT(dx_radio_current(), -1);
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    CHECK_INT(fake.audio[0].op, FAKE_AU_RATE);
    CHECK_INT(fake.audio[0].n, DX_RATE_LO);
    CHECK_INT(fake.audio[1].op, FAKE_AU_SAMPLE);
    CHECK_INT(fake.audio[1].n, 8000);
    CHECK_INT(fake.audio[1].first, 0);
    CHECK_INT(fake.audio[2].op, FAKE_AU_QUEUE);
    CHECK_INT(fake.audio[2].n, 8000);
    CHECK_INT(fake.audio[3].op, FAKE_AU_BUSY);
    for (i = 0; i < fake.audio_count; i++) {
        if (fake.audio[i].op == FAKE_AU_SAMPLE || fake.audio[i].op == FAKE_AU_QUEUE) {
            CHECK_INT(fake.audio[i].kind, DX_SOUND_RECORDINGS);
            CHECK_INT(fake.audio[i].n, 8000);
        }
    }
    CHECK_INT(fake.au_starts, 1);
    CHECK_INT(dx_radio_underruns(), 0);
    CHECK_INT(fake.handles_open, 1);
    CHECK(log_has("deitrix: item play VOICE.HTP rate=8000 at=0\n"));
    dx_voice_stop();
}

TEST(item_ends_and_goes_back_to_its_start)
{
    setup();
    fake_add_item("VOICE.HTP", DX_HOLO_AUDIO, "", 0, DX_RATE_LO, 0, 20000);
    CHECK_INT(play("VOICE.HTP"), 0);
    play_for(2400);
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    play_for(200);
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(loop_wake, 0);
    CHECK_INT(fake.au_bytes, 20000);
    CHECK_INT(fake.handles_open, 0);
    CHECK(log_has("deitrix: item end VOICE.HTP\n"));
    CHECK_INT(last_call(), FAKE_AU_RATE);
    CHECK_INT(last_n(FAKE_AU_RATE), DX_RATE_LO);
    CHECK_INT(dx_voice_reason(), DX_VOICE_OK);
    dx_ui_sound(DX_SND_MOVE);
    CHECK_INT(fake.tone_count, 1);
    CHECK_INT(play("VOICE.HTP"), 0);
    CHECK_INT(log_count("rate=8000 at=0\n"), 2);
    dx_voice_stop();
}

TEST(item_at_37500)
{
    const fake_audio_t *a;
    int i;

    setup();
    fake_add_item("MUSIC.HTP", DX_HOLO_AUDIO, "", 0, DX_RATE_HI, 0, 112500);
    CHECK_INT(play("MUSIC.HTP"), 0);
    play_for(1500);
    CHECK_INT(fake.audio[0].op, FAKE_AU_RATE);
    CHECK_INT(fake.audio[0].n, DX_RATE_HI);
    for (i = 0; i < fake.audio_count; i++) {
        a = &fake.audio[i];
        if (a->op == FAKE_AU_SAMPLE || a->op == FAKE_AU_QUEUE) {
            CHECK_INT(a->n, 37500);
            CHECK_INT(a->rate, DX_RATE_HI);
        }
    }
    dx_voice_pause();
    CHECK(log_has("deitrix: item pause MUSIC.HTP at=56250\n"));
    CHECK_INT(dx_voice_place_s(), 1);
    CHECK_INT(fake.rate, DX_RATE_LO);
    dx_voice_stop();
}

TEST(pause_keeps_the_place_and_resume_seeks_there)
{
    int stops, rates, calls, seeks;

    setup();
    add_v(0);
    play("VOICE.HTP");
    play_for(2500);
    stops = fake_audio_ops(FAKE_AU_STOP);
    rates = fake_audio_ops(FAKE_AU_RATE);
    dx_voice_pause();
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), stops + 1);
    CHECK_INT(fake_audio_ops(FAKE_AU_RATE), rates + 1);
    CHECK_INT(last_n(FAKE_AU_RATE), DX_RATE_LO);
    CHECK_INT(dx_voice_state(), DX_VOICE_PAUSED);
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(fake.handles_open, 1);
    CHECK_INT(dx_voice_place_s(), 2);
    CHECK(log_has("deitrix: item pause VOICE.HTP at=20000\n"));
    calls = fake.audio_count;
    tick();
    play_for(5000);
    CHECK_INT(fake.audio_count, calls);
    seeks = fake.seek_count;
    CHECK_INT(play("VOICE.HTP"), 0);
    CHECK(log_has("deitrix: item play VOICE.HTP rate=8000 at=20000\n"));
    CHECK_INT(fake.seek_count, seeks + 1);
    CHECK_INT(last_first(FAKE_AU_SAMPLE), payload(20000));
    dx_voice_stop();
}

TEST(stop_goes_back_to_the_start)
{
    int stops;

    setup();
    add_v(0);
    play("VOICE.HTP");
    play_for(2500);
    stops = fake_audio_ops(FAKE_AU_STOP);
    dx_voice_stop();
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), stops + 1);
    CHECK_INT(fake.handles_open, 0);
    CHECK(log_has("deitrix: item stop VOICE.HTP\n"));
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    play("VOICE.HTP");
    CHECK_INT(log_count("rate=8000 at=0\n"), 2);
    dx_voice_pause();
    stops = fake_audio_ops(FAKE_AU_STOP);
    dx_voice_stop();
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), stops);
    CHECK_INT(fake.handles_open, 0);
}

/* The CRC of `bytes` of the payload of `file`, read in a ring. */
static uint32_t ring_crc(const char *path, uint32_t size, uint32_t bytes)
{
    const fake_file_t *f = NULL;
    uint32_t crc = 0;
    int i;

    for (i = 0; i < fake.file_count; i++) {
        if (strcmp(fake.files[i].path, path) == 0) {
            f = &fake.files[i];
        }
    }
    while (f != NULL && bytes > 0) {
        uint32_t n = bytes < size ? bytes : size;

        crc = crc32_update(crc, f->data + 0x140, n);
        bytes -= n;
    }
    return crc;
}

TEST(a_loop_joins_with_no_gap)
{
    int i;

    setup();
    fake_add_item("LOOP.HTP", DX_HOLO_AUDIO, "", 0, DX_RATE_LO, 1, 17234);
    play("LOOP.HTP");
    play_for(12000);
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    CHECK_INT(fake.au_starts, 1);
    CHECK_INT(dx_radio_underruns(), 0);
    for (i = 0; i < fake.audio_count; i++) {
        if (fake.audio[i].op == FAKE_AU_QUEUE) {
            CHECK_INT(fake.audio[i].n, 8000);
        }
    }
    CHECK(fake.au_bytes > 3u * 17234u);
    CHECK_INT(fake.au_crc, ring_crc("/PIPBOY/HOLO/LOOP.HTP", 17234, fake.au_bytes));
    dx_voice_stop();
}

TEST(a_loop_keeps_its_place_inside_the_payload)
{
    setup();
    fake_add_item("LOOP.HTP", DX_HOLO_AUDIO, "", 0, DX_RATE_LO, 1, 8000);
    play("LOOP.HTP");
    play_for(2500);
    dx_voice_pause();
    CHECK(log_has("deitrix: item pause LOOP.HTP at=4000\n"));
    dx_voice_stop();
}

TEST(the_reader_uses_the_data_block)
{
    uint8_t *b;

    setup();
    b = fake_add_item("SHORT.HTP", DX_HOLO_AUDIO, "", 0, DX_RATE_LO, 0, 24000);
    put32(b + 0x124, 16000);
    play("SHORT.HTP");
    play_for(3000);
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    CHECK_INT(fake.au_bytes, 16000);
    CHECK(log_has("deitrix: item end SHORT.HTP\n"));
    b = fake_add_item("LATE.HTP", DX_HOLO_AUDIO, "", 0, DX_RATE_LO, 0, 24000);
    put32(b + 0x120, 0x150);
    put32(b + 0x124, 23984);
    CHECK_INT(play("LATE.HTP"), 0);
    CHECK_INT(last_first(FAKE_AU_SAMPLE), 112);
    dx_voice_stop();
}

TEST(flag_bits_this_rom_does_not_know_are_ignored)
{
    setup();
    fake_add_item("ODD.HTP", DX_HOLO_AUDIO, "", 0, DX_RATE_LO, 0xFFFE, 16000);
    play("ODD.HTP");
    play_for(2250);
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    fake_add_item("ODD2.HTP", DX_HOLO_AUDIO, "", 0, DX_RATE_LO, 0x8001, 16000);
    play("ODD2.HTP");
    play_for(5000);
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    dx_voice_stop();
}

enum { BAD_NO_FILE, BAD_KIND, BAD_FORMAT, BAD_RATE, BAD_SHORT, BAD_OFFSET, BAD_SIZE,
       BAD_HEAD, BAD_OPEN, BAD_RATE_CALL, BAD_CASES };

TEST(bad_items_are_refused)
{
    int c;

    for (c = 0; c < BAD_CASES; c++) {
        uint8_t *b;
        int rc;

        setup();
        dx_voice_reason();
        b = add_v(0);
        switch (c) {
        case BAD_NO_FILE:
            fake_add_holo("NONE.HTP", DX_HOLO_AUDIO, "", NULL);
            break;
        case BAD_KIND:
            put32(b + 0x48, 4);
            break;
        case BAD_FORMAT:
            b[0x128] = 1;
            break;
        case BAD_RATE:
            put32(b + 0x12C, 44100);
            break;
        case BAD_SHORT:
            put32(b + 0x124, DX_RATE_LO - 1);
            break;
        case BAD_OFFSET:
            put32(b + 0x120, 0x13C);
            break;
        case BAD_SIZE:
            put32(b + 0x124, 48001);
            break;
        case BAD_HEAD:
            fake_add_fill("/PIPBOY/HOLO/HEAD.HTP", 0x130, 0);
            fake_add_holo("HEAD.HTP", DX_HOLO_AUDIO, "", NULL);
            break;
        case BAD_OPEN:
            fake.holo_open_rc = DX_EIO;
            break;
        default:
            fake.rate_result = DX_EINVAL;
            break;
        }
        rc = dx_voice_play(row(c == BAD_NO_FILE ? "NONE.HTP"
                               : c == BAD_HEAD  ? "HEAD.HTP"
                                                : "VOICE.HTP"));
        CHECK_INT(rc, c == BAD_FORMAT ? DX_VOICE_NEWER : DX_VOICE_BAD);
        CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
        CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
        CHECK_INT(fake.handles_open, 0);
        CHECK_INT(fake_audio_ops(FAKE_AU_SAMPLE) + fake_audio_ops(FAKE_AU_QUEUE), 0);
        CHECK_INT(dx_voice_reason(), DX_VOICE_OK);
        dx_voice_stop();
    }
}

TEST(a_station_takes_the_voice_and_the_item_keeps_its_place)
{
    int stops;

    setup();
    add_v(0);
    play("VOICE.HTP");
    play_for(2500);
    CHECK_INT(dx_radio_play(0, fake.ticks), 0);
    CHECK(log_has("deitrix: item pause VOICE.HTP at=20000\n"));
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    CHECK_INT(fake.handles_open, 0);
    CHECK_INT(dx_radio_state(), DX_RADIO_TUNE);
    CHECK_INT(fake.seq_count, 1);
    stops = fake_audio_ops(FAKE_AU_STOP);
    CHECK_INT(play("VOICE.HTP"), 0);
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), stops + 1);
    CHECK_INT(dx_radio_current(), -1);
    CHECK(log_has("deitrix: item play VOICE.HTP rate=8000 at=20000\n"));
    dx_voice_stop();
}

TEST(a_dead_station_leaves_the_item_paused)
{
    setup();
    add_v(0);
    play("VOICE.HTP");
    play_for(2500);
    dx_radio_stop();
    CHECK_INT(dx_radio_play(1, fake.ticks), -1);
    CHECK_INT(dx_voice_state(), DX_VOICE_PAUSED);
    CHECK_INT(fake.handles_open, 1);
    CHECK_INT(play("VOICE.HTP"), 0);
    CHECK(log_has("deitrix: item play VOICE.HTP rate=8000 at=20000\n"));
    dx_voice_stop();
}

TEST(radio_stop_pauses_the_item)
{
    int calls;

    setup();
    add_v(0);
    play("VOICE.HTP");
    dx_radio_stop();
    CHECK_INT(dx_voice_state(), DX_VOICE_PAUSED);
    CHECK_INT(dx_radio_failed(), -1);
    calls = fake.audio_count;
    dx_radio_stop();
    CHECK_INT(dx_voice_state(), DX_VOICE_PAUSED);
    CHECK_INT(fake.audio_count, calls);
    CHECK_INT(log_count("deitrix: item pause"), 1);
    CHECK_INT(dx_radio_failed(), -1);
    dx_voice_stop();
}

TEST(a_second_item_pauses_the_first)
{
    const char *p;

    setup();
    fake_add_item("A.HTP", DX_HOLO_AUDIO, "", 0, DX_RATE_LO, 0, 48000);
    fake_add_item("B.HTP", DX_HOLO_AUDIO, "", 0, DX_RATE_LO, 0, 40000);
    play("A.HTP");
    CHECK(dx_voice_is(row("A.HTP")));
    play_for(2500);
    CHECK_INT(fake.handles_open, 1);
    play("B.HTP");
    CHECK(dx_voice_is(row("B.HTP")));
    CHECK(!dx_voice_is(row("A.HTP")));
    CHECK_INT(fake.handles_open, 1);
    play_for(1500);
    play("A.HTP");
    CHECK(dx_voice_is(row("A.HTP")));
    CHECK_INT(fake.handles_open, 1);
    p = strstr(fake.log, "deitrix: item pause A.HTP at=20000\n");
    CHECK(p != NULL);
    p = p != NULL ? strstr(p, "deitrix: item play B.HTP rate=8000 at=0\n") : NULL;
    CHECK(p != NULL);
    p = p != NULL ? strstr(p, "deitrix: item pause B.HTP at=12000\n") : NULL;
    CHECK(p != NULL);
    p = p != NULL ? strstr(p, "deitrix: item play A.HTP rate=8000 at=20000\n") : NULL;
    CHECK(p != NULL);
    dx_voice_stop();
}

TEST(places_are_kept_for_sixteen_items)
{
    char name[DX_NAME83_SIZE];
    int k;

    setup();
    for (k = 0; k < 17; k++) {
        tfmt(name, sizeof(name), "I%02d.HTP", k);
        fake_add_item(name, DX_HOLO_AUDIO, "", 0, DX_RATE_LO, 0, 24000u + (uint32_t)k);
    }
    for (k = 0; k < 17; k++) {
        tfmt(name, sizeof(name), "I%02d.HTP", k);
        play(name);
        play_for(1500);
    }
    play("I00.HTP");
    CHECK(log_has("deitrix: item play I00.HTP rate=8000 at=0\n"));
    CHECK_INT(log_count("deitrix: item play I00.HTP"), 2);
    play("I01.HTP");
    CHECK(log_has("deitrix: item play I01.HTP rate=8000 at=12000\n"));
    dx_voice_stop();
}

TEST(a_pull_stops_the_sound_within_one_top_up)
{
    uint32_t pulled;
    int stops;

    setup();
    add_v(1);
    play("VOICE.HTP");
    play_for(1300);
    stops = fake_audio_ops(FAKE_AU_STOP);
    fake_tape_pull();
    pulled = fake.ticks;
    svc_flags = 0;
    play_for(250);
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), stops + 1);
    CHECK(last_op(FAKE_AU_STOP) != NULL &&
          dx_ticks_since(pulled, last_op(FAKE_AU_STOP)->at) <= 250);
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    CHECK_INT(dx_radio_state(), DX_RADIO_OFF);
    CHECK_INT(loop_wake, 0);
    CHECK_INT(fake.handles_open, 0);
    CHECK_INT(fake.rate, DX_RATE_LO);
    CHECK(svc_flags & DX_UI_DIRTY);
    CHECK(log_has("deitrix: item pulled VOICE.HTP\n"));
    CHECK_INT(dx_voice_reason(), DX_VOICE_PULLED);
    CHECK_INT(dx_voice_reason(), DX_VOICE_OK);
}

TEST(a_pull_while_paused_drops_the_item_and_keeps_its_place)
{
    int stops;

    setup();
    add_v(1);
    play("VOICE.HTP");
    play_for(2500);
    dx_voice_pause();
    stops = fake_audio_ops(FAKE_AU_STOP);
    fake_tape_pull();
    tick();
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), stops);
    CHECK_INT(fake.handles_open, 0);
    CHECK_INT(dx_voice_reason(), DX_VOICE_OK);
    fake_tape_insert();
    fake_add_slot_holo("VOICE.HTP", DX_HOLO_AUDIO, "Field recording");
    CHECK_INT(play("VOICE.HTP"), 0);
    CHECK(log_has("deitrix: item play VOICE.HTP rate=8000 at=20000\n"));
    dx_voice_stop();
}

TEST(a_boot_card_item_plays_on_through_a_pull)
{
    setup();
    add_v(0);
    play("VOICE.HTP");
    fake_tape_pull();
    play_for(2000);
    CHECK_INT(dx_voice_state(), DX_VOICE_PLAYING);
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), 0);
    dx_voice_stop();
}

TEST(a_read_error_stops_the_item)
{
    setup();
    add_v(0);
    play("VOICE.HTP");
    play_for(1300);
    fake.read_fail = 1;
    play_for(1000);
    CHECK_INT(dx_voice_state(), DX_VOICE_NONE);
    CHECK_INT(fake_audio_ops(FAKE_AU_STOP), 1);
    CHECK(log_has("deitrix: item unreadable VOICE.HTP\n"));
    CHECK_INT(dx_voice_reason(), DX_VOICE_UNREADABLE);
    fake.read_fail = 0;
}

TEST(ui_sounds_wait_while_an_item_plays)
{
    setup();
    fake.sysinfo.abi_version = DX_ABI_1_5;
    fake.sysinfo.hw_flags = DX_HW_AUDIO | DX_HW_AUDIO_MID;
    dx_ui_sound_enable(DX_UI_SOUND_FULL);
    add_v(0);
    play("VOICE.HTP");
    dx_ui_sound(DX_SND_MOVE);
    CHECK_INT(fake.tone_count, 0);
    CHECK_INT(dx_sfx_play(DX_SFX_ID_SCROLL), 0);
    dx_voice_pause();
    dx_ui_sound(DX_SND_MOVE);
    CHECK_INT(fake.tone_count, 1);
    CHECK_INT(dx_sfx_play(DX_SFX_ID_SCROLL), 1);
    dx_ui_sound_enable(DX_UI_SOUND_ON);
    dx_voice_stop();
}

TEST(an_underrun_starts_the_sound_again_and_keeps_the_place)
{
    setup();
    add_v(0);
    play("VOICE.HTP");
    play_for(1500);
    fake.ticks += 3000;
    tick();
    dx_voice_pause();
    CHECK_INT(dx_radio_underruns(), 1);
    CHECK_INT(fake.au_starts, 2);
    CHECK(log_has("deitrix: radio underrun\n"));
    CHECK(log_has("deitrix: item pause VOICE.HTP at=24000\n"));
    dx_voice_stop();
}

TEST(zz_no_leaks)
{
    fake_reset();
    CHECK_INT(fake_live_blocks(), 0);
}
