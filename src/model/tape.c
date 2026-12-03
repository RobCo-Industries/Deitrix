/* The rules of a tape, see tape.h. */
#include "model/tape.h"

#include "model/util.h"

int dx_tape_shown(int kind)
{
    return kind != DX_HOLO_DATA && kind != DX_HOLO_LABEL;
}

int dx_tape_program(int kind)
{
    return kind == DX_HOLO_GAME || kind == DX_HOLO_UTILITY;
}

int dx_tape_known(int kind)
{
    return dx_tape_program(kind) || kind == DX_HOLO_AUDIO || kind == DX_HOLO_TEXT;
}

static char upper(char c)
{
    return c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
}

/* Names compare without case. */
static int same_name(const char *a, const char *b)
{
    while (*a != '\0' && upper(*a) == upper(*b)) {
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

/* A row of the tape that the list shows. */
static int visible(const dx_holo_t *h)
{
    return h->slot && dx_tape_shown(h->kind);
}

int dx_tape_count(const dx_holo_t *rows, int n)
{
    int i, count = 0;

    for (i = 0; i < n; i++) {
        count += visible(&rows[i]);
    }
    return count;
}

int dx_tape_label_row(const dx_holo_t *rows, int n)
{
    int i;

    for (i = 0; i < n; i++) {
        if (rows[i].slot && rows[i].kind == DX_HOLO_LABEL &&
            same_name(rows[i].file, DX_TAPE_LABEL_FILE)) {
            return i;
        }
    }
    return -1;
}

int dx_tape_start(const dx_holo_t *rows, int n, const dx_tape_label_t *label)
{
    int i, found = -1;
    int count = dx_tape_count(rows, n);

    if (count == 1) {
        for (i = 0; i < n && found < 0; i++) {
            if (visible(&rows[i])) {
                found = i;
            }
        }
    } else if (count > 1 && label != NULL && label->start[0] != '\0') {
        for (i = 0; i < n && found < 0; i++) {
            if (visible(&rows[i]) && same_name(rows[i].file, label->start)) {
                found = i;
            }
        }
    }
    if (found >= 0 && !dx_tape_known(rows[found].kind)) {
        found = -1;
    }
    return found;
}

void dx_tape_order(dx_holo_t *rows, int n, const dx_tape_label_t *label)
{
    static dx_holo_t moving;
    int key, place = 0;

    if (label == NULL) {
        return;
    }
    for (key = 0; key < DX_TAPE_ITEMS_MAX; key++) {
        int j;

        if (label->order[key][0] == '\0') {
            continue;
        }
        for (j = place; j < n; j++) {
            if (rows[j].slot && same_name(rows[j].file, label->order[key])) {
                break;
            }
        }
        if (j == n) {
            continue;
        }
        /* The rows of the tape come first, so the move stays among them. */
        dx_mem_copy(&moving, &rows[j], sizeof(moving));
        for (; j > place; j--) {
            dx_mem_copy(&rows[j], &rows[j - 1], sizeof(rows[j]));
        }
        dx_mem_copy(&rows[place], &moving, sizeof(moving));
        place++;
    }
}

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

int dx_tape_label_head(const uint8_t *head, uint32_t *offset, uint32_t *size,
                       uint32_t *file_size)
{
    uint32_t file = get32(head + 0x34);
    uint32_t off = get32(head + 0x120);
    uint32_t n = get32(head + 0x124);
    uint32_t format = (uint32_t)head[0x128] | (uint32_t)head[0x129] << 8;

    if (get32(head + 0x48) != DX_HOLO_LABEL || format != 0 || n == 0 ||
        n > DX_TAPE_LABEL_MAX || off < DX_TAPE_HEAD || off > file || n > file - off) {
        return 0;
    }
    *offset = off;
    *size = n;
    *file_size = file;
    return 1;
}

int dx_tape_crc_ok(uint8_t *file, uint32_t file_size)
{
    uint8_t field[4];
    uint32_t crc;

    if (file_size < 0x40) {
        return 0;
    }
    dx_mem_copy(field, file + 0x3C, 4);
    dx_mem_set(file + 0x3C, 0, 4);
    crc = dx_crc32(file, file_size);
    dx_mem_copy(file + 0x3C, field, 4);
    return crc == get32(field);
}

typedef struct parse_state {
    dx_tape_label_t *out;
    int version_ok; /* the last version before any section is 1 */
} parse_state_t;

/* A value of 13 bytes or more is no 8.3 name: it counts as missing. */
static void keep_name(char *dst, const char *value)
{
    int i, n = dx_str_len(value);

    if (n >= DX_NAME83_SIZE) {
        n = 0;
    }
    for (i = 0; i < n; i++) {
        dst[i] = upper(value[i]);
    }
    dst[n] = '\0';
}

/* The key of [items]: 1 to 31 with no leading zero, else 0. */
static int item_key(const char *key)
{
    int n = 0;

    if (key[0] < '1' || key[0] > '9') {
        return 0;
    }
    for (; *key != '\0'; key++) {
        if (*key < '0' || *key > '9' || n > DX_TAPE_ITEMS_MAX) {
            return 0;
        }
        n = n * 10 + (*key - '0');
    }
    return n <= DX_TAPE_ITEMS_MAX ? n : 0;
}

static int on_key(const char *section, const char *key, const char *value, unsigned line,
                  void *ctx)
{
    parse_state_t *st = ctx;
    int n;

    (void)line;
    if (section[0] == '\0' && dx_str_eq(key, "version")) {
        st->version_ok = dx_str_eq(value, "1");
    } else if (dx_str_eq(section, "tape") && dx_str_eq(key, "start")) {
        keep_name(st->out->start, value);
    } else if (dx_str_eq(section, "items") && (n = item_key(key)) > 0) {
        keep_name(st->out->order[n - 1], value);
    }
    return 0;
}

int dx_tape_label_parse(dx_tape_label_t *out, const char *text, uint32_t len)
{
    parse_state_t st;

    dx_mem_set(out, 0, sizeof(*out));
    st.out = out;
    st.version_ok = 0;
    if (dx_ini_parse(text, len, on_key, &st, NULL) != 0 || !st.version_ok) {
        dx_mem_set(out, 0, sizeof(*out));
        return 0;
    }
    return 1;
}

const char *dx_tape_result(int32_t rc, char *status, int cap)
{
    dx_sb_t sb;

    if (rc >= 0) {
        dx_sb_init(&sb, status, (uint32_t)cap);
        dx_sb_str(&sb, "Tape ended, status ");
        dx_sb_int(&sb, rc);
        dx_sb_char(&sb, '.');
        return status;
    }
    switch (rc) {
    case DX_EFAULT:
        return "Tape was stopped by the system.";
    case DX_ENOEXEC:
        return "Not a holotape.";
    case DX_EIO:
        return "Card error.";
    case DX_ENOENT:
        return "Tape not found.";
    case DX_ENODEV:
        return "Tape pulled while running.";
    case DX_ECANCELED:
        return "Tape ended by the mode selector.";
    case DX_ETIMEDOUT:
        return "Tape stopped: it did not answer.";
    default:
        return "The tape could not start.";
    }
}
