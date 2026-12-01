/*
 * The radio service is the voice service. Two sources share the one
 * voice of Pip-OS: a station of the radio, or an audio item of a tape
 * or of the boot card. A tune goes to play_seq in one call and starts
 * again when the sound ends. A PCM track streams from its file: one
 * chunk plays, one waits in the kernel, one waits in chunk[], and the
 * service tops the queue up every DX_RADIO_POLL_MS. Every chunk but the
 * last of a track that does not loop is DX_RADIO_CHUNK bytes long.
 * With the tuner sound a station waits in DX_RADIO_TUNING first, and
 * the tick starts it once the tuner sound has ended, as dx_radio_tuned
 * says. An audio item streams the same way in DX_RADIO_ITEM, with
 * chunks of one second at the item's rate.
 */
#include "services/services.h"

#include "platform/platform.h"
#include "ui/ui.h"

#define PATH_MAX_LEN 48

/* The kinds of sound the stations play: a tune is radio, a recorded
 * track a recording. Pip-OS plays each kind at its own level. */
#define TUNE_SOUND DX_SOUND_RADIO
#define PCM_SOUND  DX_SOUND_RECORDINGS

static const dx_radio_t *table;
static int state = DX_RADIO_OFF;
static int current = -1;
static int32_t fd = -1;
static uint8_t chunk[DX_VOICE_CHUNK_MAX];
static uint32_t pending;  /* bytes in chunk not handed to the kernel */
static int started;       /* a chunk of this stream reached the kernel */
static int at_end;        /* loop = no and the file is done */
static uint32_t underruns;
static int failed = -1;   /* the station an error stopped, or -1 */
static uint32_t tuned_at; /* DX_RADIO_TUNING: when the tuner sound started */

#define ITEM_HEAD 0x140u /* the stub, the header, the META block and the data block */

static struct {
    int state;            /* DX_VOICE_* */
    int32_t fd;           /* its file: open while state is not DX_VOICE_NONE */
    char file[DX_NAME83_SIZE];
    char title[DX_HOLO_TITLE_MAX + 1];
    int slot;             /* 1 when it sits on the tape */
    uint32_t crc;         /* the crc32 field of its header: the key of its place */
    uint32_t data_offset; /* from the data block, never a constant */
    uint32_t data_size;
    uint32_t rate;        /* DX_RATE_LO or DX_RATE_HI: also the bytes of one chunk */
    int loop;
    uint32_t next;        /* payload offset of the next byte to read */
    uint32_t sent;        /* payload offset behind the last byte the kernel took */
    uint32_t unheard;     /* bytes the kernel held at unheard_at */
    uint32_t unheard_at;
    uint32_t place;       /* paused: the payload offset to resume at */
} item = { .fd = -1 };

static int reason; /* DX_VOICE_OK, _PULLED or _UNREADABLE */

static struct {
    uint32_t crc;
    uint32_t place;
    uint32_t used; /* 0: free. Else the count at its last use. */
} places[DX_VOICE_PLACES];
static uint32_t place_clock;

static void item_gone(int why);

void dx_radio_attach(const dx_radio_t *stations)
{
    table = stations;
}

int dx_radio_current(void)
{
    return current;
}

int dx_radio_state(void)
{
    return state;
}

uint32_t dx_radio_underruns(void)
{
    return underruns;
}

int dx_radio_failed(void)
{
    return failed;
}

int dx_radio_set_volume(int level)
{
    if (level < 0 || level > 100) {
        return -1;
    }
    return dx_plat_volume((uint32_t)level) < 0 ? -1 : 0;
}

static void close_file(void)
{
    if (fd >= 0) {
        dx_plat_file_close(fd);
        fd = -1;
    }
}

/* Back to off without touching the sound. */
static void off(void)
{
    close_file();
    state = DX_RADIO_OFF;
    current = -1;
    pending = 0;
    dx_ui_sound_block(0);
}

void dx_radio_stop(void)
{
    if (state == DX_RADIO_ITEM) {
        dx_voice_pause();
        failed = -1;
        return;
    }
    /* While tuning only the tuner sound plays: a stop leaves it be. */
    if (state != DX_RADIO_OFF && state != DX_RADIO_TUNING) {
        dx_plat_audio_stop();
    }
    off();
    failed = -1;
}

void dx_voice_pause(void);

/* Stops on an error and keeps which station it was. */
static void fail(void)
{
    int was = current;

    dx_radio_stop();
    failed = was;
}

static int open_track(void)
{
    char p[PATH_MAX_LEN];
    dx_sb_t sb;

    dx_sb_init(&sb, p, sizeof(p));
    dx_sb_str(&sb, "/PIPBOY/DATA/RADIO/");
    dx_sb_str(&sb, table->stations[current].file);
    fd = dx_plat_file_open(p);
    return fd >= 0;
}

/*
 * Fills chunk[] from the file. At the end of a looping track the file
 * opens again and the chunk fills on from its first byte, so every
 * chunk is whole and the join plays with no gap. Returns 1 with pending
 * set, 0 at the end of a track that does not loop, -1 on an error.
 */
static int read_chunk(void)
{
    uint32_t got = 0;
    int reopened = 0;

    while (got < DX_RADIO_CHUNK) {
        int32_t n = dx_plat_file_read(fd, chunk + got, DX_RADIO_CHUNK - got);

        if (n < 0) {
            return -1;
        }
        if (n > 0) {
            got += (uint32_t)n;
            reopened = 0;
            continue;
        }
        if (!table->stations[current].loop) {
            at_end = 1;
            break;
        }
        if (reopened) {
            return -1; /* the file is empty */
        }
        close_file();
        if (!open_track()) {
            return -1;
        }
        reopened = 1;
    }
    pending = got;
    return got > 0 ? 1 : 0;
}

/* ---- The item's place ---------------------------------------------------- */

/* The bytes the kernel still holds at now_ms. Two chunks last 2000 ms,
 * so after 4000 ms it holds none. */
static uint32_t item_unheard(uint32_t now_ms)
{
    uint32_t ms = dx_ticks_since(item.unheard_at, now_ms);
    uint32_t played;

    if (ms >= 4000u) {
        return 0;
    }
    played = ms * item.rate / 1000u;
    return played >= item.unheard ? 0 : item.unheard - played;
}

/* The kernel took n bytes at now_ms. */
static void item_sent(uint32_t n, uint32_t now_ms)
{
    item.unheard = item_unheard(now_ms) + n;
    item.unheard_at = now_ms;
    item.sent += n;
    if (item.loop) {
        item.sent %= item.data_size;
    }
}

/* The payload offset the wearer hears at now_ms. */
static uint32_t item_heard(uint32_t now_ms)
{
    uint32_t back = item_unheard(now_ms);

    if (!item.loop) {
        return back >= item.sent ? 0 : item.sent - back;
    }
    return (item.sent + item.data_size - back % item.data_size) % item.data_size;
}

static uint32_t place_get(uint32_t crc)
{
    int i;

    for (i = 0; i < DX_VOICE_PLACES; i++) {
        if (places[i].used != 0 && places[i].crc == crc) {
            return places[i].place;
        }
    }
    return 0;
}

/* Keeps `place` for the item `crc`. Place 0 is the start: it frees the
 * entry. A full table gives up the entry used longest ago. */
static void place_set(uint32_t crc, uint32_t place)
{
    int i, at = -1, old = 0;

    for (i = 0; i < DX_VOICE_PLACES; i++) {
        if (places[i].used != 0 && places[i].crc == crc) {
            at = i;
        }
        if (places[i].used < places[old].used) {
            old = i;
        }
    }
    if (place == 0) {
        if (at >= 0) {
            places[at].used = 0;
        }
        return;
    }
    if (at < 0) {
        at = old;
    }
    places[at].crc = crc;
    places[at].place = place;
    places[at].used = ++place_clock;
}

/*
 * Fills chunk[] with one second of the payload. At the end of an item
 * that loops it seeks back to the first payload byte and fills on, so
 * every chunk is whole. Returns 1 with pending set, 0 at the end of an
 * item that does not loop, DX_ENODEV when its tape left, or
 * DX_FILE_ERROR.
 */
static int read_item_chunk(void)
{
    uint32_t got = 0;

    while (got < item.rate) {
        uint32_t left = item.data_size - item.next;
        uint32_t want = item.rate - got < left ? item.rate - got : left;
        int32_t n;

        if (left == 0) {
            if (!item.loop) {
                at_end = 1;
                break;
            }
            n = dx_plat_file_seek(item.fd, item.data_offset);
            if (n < 0) {
                return n;
            }
            item.next = 0;
            continue;
        }
        n = dx_plat_file_read(item.fd, chunk + got, want);
        if (n < 0) {
            return n;
        }
        if (n == 0) {
            return DX_FILE_ERROR; /* the file ends before its payload does */
        }
        got += (uint32_t)n;
        item.next += (uint32_t)n;
    }
    pending = got;
    return got > 0 ? 1 : 0;
}

/* The stream stops on an error. */
static void stream_fail(int r)
{
    if (state == DX_RADIO_ITEM) {
        item_gone(r == DX_ENODEV ? DX_VOICE_PULLED : DX_VOICE_UNREADABLE);
    } else {
        fail();
    }
}

/* Hands chunks to the kernel until it has one waiting. */
static void feed(void)
{
    int k;

    for (k = 0; k < 3 && (state == DX_RADIO_PCM || state == DX_RADIO_ITEM); k++) {
        int32_t rc;

        if (pending == 0) {
            int r = at_end ? 0 : state == DX_RADIO_ITEM ? read_item_chunk() : read_chunk();

            if (r < 0) {
                stream_fail(r);
                return;
            }
            if (r == 0) {
                return;
            }
        }
        if (started && !dx_plat_audio_status()) {
            /* The queue ran dry: this chunk starts the sound again. */
            underruns++;
            dx_plat_log("deitrix: radio underrun\n");
        }
        rc = started ? dx_plat_sample_queue(PCM_SOUND, chunk, pending)
                     : dx_plat_sample(PCM_SOUND, chunk, pending);
        if (rc == DX_EBUSY) {
            return;
        }
        if (rc != 0) {
            stream_fail(DX_FILE_ERROR);
            return;
        }
        started = 1;
        if (state == DX_RADIO_ITEM) {
            item_sent(pending, dx_plat_ticks());
        }
        pending = 0;
    }
}

/* 1 when station i can start, else 0 with failed set. */
static int can_play(int i)
{
    if (table == NULL || i < 0 || i >= table->count) {
        return 0;
    }
    if (!table->stations[i].playable) {
        failed = i;
        return 0;
    }
    return 1;
}

/* Starts station i, which can_play allowed, from off. */
static int start(int i)
{
    const dx_station_t *s = &table->stations[i];

    current = i;
    started = 0;
    at_end = 0;
    pending = 0;
    if (s->kind == DX_KIND_TUNE) {
        if (dx_plat_play_seq(TUNE_SOUND, s->notes, (uint32_t)s->note_count) != 0) {
            off();
            failed = i;
            return -1;
        }
        state = DX_RADIO_TUNE;
    } else {
        if (!open_track()) {
            off();
            failed = i;
            return -1;
        }
        state = DX_RADIO_PCM;
        feed();
        if (state != DX_RADIO_PCM) {
            return -1;
        }
    }
    dx_ui_sound_block(1);
    return 0;
}

/* ---- The life of an item ------------------------------------------------ */

static uint32_t le16(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8;
}

static uint32_t le32(const uint8_t *p)
{
    return le16(p) | le16(p + 2) << 16;
}

/* One line "deitrix: item <what> <FILE>", then " rate=<rate>" when rate
 * is not 0 and " at=<at>" when show_at is set. */
static void log_item(const char *what, uint32_t rate, int show_at, uint32_t at)
{
    char line[80];
    dx_sb_t sb;

    dx_sb_init(&sb, line, sizeof(line));
    dx_sb_str(&sb, "deitrix: item ");
    dx_sb_str(&sb, what);
    dx_sb_char(&sb, ' ');
    dx_sb_str(&sb, item.file);
    if (rate != 0) {
        dx_sb_str(&sb, " rate=");
        dx_sb_uint(&sb, rate);
    }
    if (show_at) {
        dx_sb_str(&sb, " at=");
        dx_sb_uint(&sb, at);
    }
    dx_sb_char(&sb, '\n');
    dx_plat_log(line);
}

static void item_close(void)
{
    if (item.state != DX_VOICE_NONE) {
        dx_plat_file_close(item.fd);
        item.fd = -1;
        item.state = DX_VOICE_NONE;
    }
}

/* The voice goes quiet and back to 8000 Hz. The item's file stays open. */
static void item_silence(void)
{
    dx_plat_audio_stop();
    dx_plat_sample_rate(DX_RATE_LO);
    off();
}

/* Opens the item of row h and checks its data block. The item is then
 * paused at place 0. 0, DX_VOICE_BAD or DX_VOICE_NEWER. */
static int item_open(const dx_holo_t *h)
{
    int32_t fd = dx_plat_holo_open(h->file);
    uint32_t got = 0, file_size, offset, size, rate;
    int rc = DX_VOICE_BAD;

    if (fd < 0) {
        return DX_VOICE_BAD;
    }
    while (got < ITEM_HEAD) {
        int32_t n = dx_plat_file_read(fd, chunk + got, ITEM_HEAD - got);

        if (n <= 0) {
            break;
        }
        got += (uint32_t)n;
    }
    file_size = le32(chunk + 0x34);
    offset = le32(chunk + 0x120);
    size = le32(chunk + 0x124);
    rate = le32(chunk + 0x12C);
    if (got == ITEM_HEAD && le32(chunk + 0x48) == DX_HOLO_AUDIO) {
        if (le16(chunk + 0x128) != 0) {
            rc = DX_VOICE_NEWER;
        } else if ((rate == DX_RATE_LO || rate == DX_RATE_HI) && offset >= ITEM_HEAD &&
                   offset <= file_size && size >= rate && size <= file_size - offset) {
            rc = 0;
        }
    }
    if (rc != 0) {
        dx_plat_file_close(fd);
        return rc;
    }
    dx_mem_set(&item, 0, sizeof(item));
    item.fd = fd;
    item.state = DX_VOICE_PAUSED;
    dx_str_cut(item.file, sizeof(item.file), h->file, dx_str_len(h->file));
    dx_str_cut(item.title, sizeof(item.title), h->title, dx_str_len(h->title));
    item.slot = h->slot != 0;
    item.crc = le32(chunk + 0x3C);
    item.data_offset = offset;
    item.data_size = size;
    item.rate = rate;
    item.loop = (le16(chunk + 0x12A) & 1u) != 0;
    return 0;
}

/* Plays the open item from `place`. 0, or -1 when it cannot. */
static int item_begin(uint32_t place)
{
    if (place >= item.data_size) {
        place = 0;
    }
    if (dx_plat_file_seek(item.fd, item.data_offset + place) < 0 ||
        dx_plat_sample_rate(item.rate) < 0) {
        return -1;
    }
    item.next = place;
    item.sent = place;
    item.unheard = 0;
    item.unheard_at = dx_plat_ticks();
    started = 0;
    at_end = 0;
    pending = 0;
    state = DX_RADIO_ITEM;
    current = -1;
    item.state = DX_VOICE_PLAYING;
    log_item("play", item.rate, 1, place);
    feed();
    if (state != DX_RADIO_ITEM) {
        return -1;
    }
    dx_ui_sound_block(1);
    return 0;
}

/* The item leaves by itself: its tape left, or it cannot be read. */
static void item_gone(int why)
{
    if (item.state == DX_VOICE_PLAYING) {
        place_set(item.crc, item_heard(dx_plat_ticks()));
        item_silence();
        reason = why;
    }
    item_close();
    log_item(why == DX_VOICE_PULLED ? "pulled" : "unreadable", 0, 0, 0);
}

/* The natural end of an item that does not loop. */
static void item_end(void)
{
    dx_plat_sample_rate(DX_RATE_LO);
    off();
    item_close();
    place_set(item.crc, 0);
    log_item("end", 0, 0, 0);
}

/* The current item is no longer current. Its place stays in the table. */
static void item_drop(void)
{
    if (item.state == DX_VOICE_PLAYING) {
        dx_voice_pause();
    }
    item_close();
}

/* A read of no byte: 1 when the item's tape left, and the item is gone. */
static int item_probe(void)
{
    if (dx_plat_file_read(item.fd, chunk, 0) == DX_ENODEV) {
        item_gone(DX_VOICE_PULLED);
        return 1;
    }
    return 0;
}

int dx_voice_play(const dx_holo_t *h)
{
    int rc;

    failed = -1;
    if (h != NULL && dx_voice_is(h)) {
        if (item.state == DX_VOICE_PLAYING) {
            return 0;
        }
        rc = item_begin(item.place) == 0 ? 0 : DX_VOICE_BAD;
    } else {
        dx_radio_stop();
        item_drop();
        rc = h != NULL ? item_open(h) : DX_VOICE_BAD;
        if (rc == 0) {
            rc = item_begin(place_get(item.crc)) == 0 ? 0 : DX_VOICE_BAD;
        }
    }
    failed = -1;
    if (rc != 0) {
        item_close();
        reason = DX_VOICE_OK;
    }
    return rc;
}

void dx_voice_pause(void)
{
    uint32_t place;

    if (item.state != DX_VOICE_PLAYING) {
        return;
    }
    place = item_heard(dx_plat_ticks());
    if (place >= item.data_size) {
        place = 0;
    }
    item.place = place;
    place_set(item.crc, place);
    item_silence();
    item.state = DX_VOICE_PAUSED;
    log_item("pause", 0, 1, place);
}

void dx_voice_stop(void)
{
    if (item.state == DX_VOICE_NONE) {
        return;
    }
    if (item.state == DX_VOICE_PLAYING) {
        item_silence();
    }
    item_close();
    place_set(item.crc, 0);
    reason = DX_VOICE_OK;
    log_item("stop", 0, 0, 0);
}

int dx_voice_state(void)
{
    return item.state;
}

int dx_voice_is(const dx_holo_t *h)
{
    return item.state != DX_VOICE_NONE && h != NULL && dx_str_eq(item.file, h->file) &&
           item.slot == (h->slot != 0);
}

const char *dx_voice_file(void)
{
    return item.state != DX_VOICE_NONE ? item.file : "";
}

const char *dx_voice_title(void)
{
    if (item.state == DX_VOICE_NONE) {
        return "";
    }
    return item.title[0] != '\0' ? item.title : item.file;
}

uint32_t dx_voice_place_s(void)
{
    if (item.state == DX_VOICE_PLAYING) {
        return item_heard(dx_plat_ticks()) / item.rate;
    }
    return item.state == DX_VOICE_PAUSED ? item.place / item.rate : 0;
}

uint32_t dx_voice_length_s(void)
{
    return item.state != DX_VOICE_NONE ? item.data_size / item.rate : 0;
}

int dx_voice_reason(void)
{
    int r = reason;

    reason = DX_VOICE_OK;
    return r;
}

int dx_radio_play(int i, uint32_t now_ms)
{
    (void)now_ms;
    dx_radio_stop();
    if (!can_play(i)) {
        return -1;
    }
    item_drop();
    return start(i);
}

int dx_radio_tuned(uint32_t start_ms, uint32_t now_ms, int idle)
{
    uint32_t since = dx_ticks_since(start_ms, now_ms);

    return since >= DX_RADIO_TUNING_MAX_MS || (since >= DX_RADIO_TUNING_MS && idle);
}

int dx_radio_tune(int i, uint32_t now_ms)
{
    dx_radio_stop();
    if (!can_play(i)) {
        return -1;
    }
    item_drop();
    current = i;
    tuned_at = now_ms;
    state = DX_RADIO_TUNING;
    dx_ui_sound_block(1);
    return 0;
}

static uint32_t step(uint32_t now_ms)
{
    const dx_station_t *s;

    switch (state) {
    case DX_RADIO_TUNING:
        if (!dx_radio_tuned(tuned_at, now_ms, !dx_plat_audio_status())) {
            if (dx_ticks_since(tuned_at, now_ms) < DX_RADIO_TUNING_MS) {
                return dx_ticks_add(tuned_at, DX_RADIO_TUNING_MS);
            }
            return dx_ticks_add(now_ms, DX_RADIO_TUNING_POLL_MS);
        }
        /* The tuner sound has ended, or the limit passed: no stop, the
         * play replaces it. A failure logs the line of a failed
         * immediate start. */
        state = DX_RADIO_OFF;
        if (start(current) != 0) {
            dx_plat_log("deitrix: radio cannot play\n");
            return 0;
        }
        return dx_ticks_add(now_ms, state == DX_RADIO_PCM ? DX_RADIO_POLL_MS
                                                          : DX_RADIO_TUNE_POLL_MS);
    case DX_RADIO_TUNE:
        s = &table->stations[current];
        if (dx_plat_audio_status()) {
            return dx_ticks_add(now_ms, DX_RADIO_TUNE_POLL_MS);
        }
        /* The tune ended: it plays again from its start. */
        if (dx_plat_play_seq(TUNE_SOUND, s->notes, (uint32_t)s->note_count) != 0) {
            failed = current;
            off();
            return 0;
        }
        return dx_ticks_add(now_ms, s->tune_ms);
    case DX_RADIO_PCM:
        feed();
        if (state == DX_RADIO_PCM && at_end && pending == 0 && !dx_plat_audio_status()) {
            off(); /* a track that does not loop has ended */
        }
        return state == DX_RADIO_PCM ? dx_ticks_add(now_ms, DX_RADIO_POLL_MS) : 0;
    case DX_RADIO_ITEM:
        if (item_probe()) {
            return 0;
        }
        feed();
        if (state == DX_RADIO_ITEM && at_end && pending == 0 && !dx_plat_audio_status()) {
            item_end();
        }
        return state == DX_RADIO_ITEM ? dx_ticks_add(now_ms, DX_RADIO_POLL_MS) : 0;
    default:
        /* No tick is due while an item is paused, but every event wakes
         * the services, a slot event too. */
        if (item.state == DX_VOICE_PAUSED) {
            item_probe();
        }
        return 0;
    }
}

/* A screen shows the state, the station and may show the underruns: a
 * change of any asks for a redraw. A tune's replay and a chunk handed
 * to the kernel change none of them. */
static uint32_t tick(uint32_t now_ms, unsigned *flags)
{
    int was_state = state;
    int was_item = item.state;
    int was_current = current;
    uint32_t was_underruns = underruns;
    uint32_t next = step(now_ms);

    if (state != was_state || item.state != was_item || current != was_current || underruns != was_underruns) {
        *flags |= DX_UI_DIRTY;
    }
    return next;
}

static void init(uint32_t now_ms)
{
    (void)now_ms;
    off();
    underruns = 0;
    failed = -1;
    if (item.state != DX_VOICE_NONE) {
        dx_plat_file_close(item.fd);
    }
    dx_mem_set(&item, 0, sizeof(item));
    item.fd = -1;
    dx_mem_set(places, 0, sizeof(places));
    place_clock = 0;
    reason = DX_VOICE_OK;
}

const dx_service_t dx_service_radio = { "radio", init, tick, dx_radio_stop };
