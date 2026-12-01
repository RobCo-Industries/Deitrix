/*
 * The rules of a tape, as pure code: which items are visible, the start
 * item, the label TAPE.HTP and the order it gives the list. The slot
 * service reads the label from the tape and hands its bytes here.
 */
#ifndef DX_MODEL_TAPE_H
#define DX_MODEL_TAPE_H

#include <stdint.h>

#include "platform/platform.h"

/* The label of a tape: the item TAPE.HTP of kind DX_HOLO_LABEL in the
 * root of the tape. */
#define DX_TAPE_LABEL_FILE "TAPE.HTP"
#define DX_TAPE_LABEL_MAX  2048   /* bytes of its payload */
#define DX_TAPE_ITEMS_MAX  31     /* the keys 1 to 31 of [items] */
#define DX_TAPE_HEAD       0x140u /* the stub, the header, the META block and the data block */

typedef struct dx_tape_label {
    char start[DX_NAME83_SIZE];                    /* upper case, "" for none */
    char order[DX_TAPE_ITEMS_MAX][DX_NAME83_SIZE]; /* [n - 1] for key n, "" for none */
} dx_tape_label_t;

/* 1 for a kind the list shows: every kind but program data and the label. */
int dx_tape_shown(int kind);
/* 1 for a kind Pip-OS runs: a game and a utility. */
int dx_tape_program(int kind);
/* 1 for a kind this ROM names: a program, an audio item and a text item. */
int dx_tape_known(int kind);

/* The count of visible items of the tape among the n rows of a listing. */
int dx_tape_count(const dx_holo_t *rows, int n);
/* The row of the label, or -1: a row of the tape, of kind DX_HOLO_LABEL,
 * named DX_TAPE_LABEL_FILE in any case. */
int dx_tape_label_row(const dx_holo_t *rows, int n);
/* The start item of the tape: its row, or -1 for none. Rows of the boot
 * card and hidden rows do not count. One visible item is the start item.
 * With several, it is the visible item label->start names. label is NULL
 * with no usable label. An item of a kind this ROM does not know is never
 * the start item. */
int dx_tape_start(const dx_holo_t *rows, int n, const dx_tape_label_t *label);
/* Puts the rows of the tape in the label's order: the rows the keys 1 to
 * 31 name, in key order, then the other rows of the tape as they stand.
 * The rows of the boot card keep their place behind them. A name that
 * matches no row, or a row already placed, is skipped. NULL changes
 * nothing. */
void dx_tape_order(dx_holo_t *rows, int n, const dx_tape_label_t *label);

/* Checks the first DX_TAPE_HEAD bytes of a label's file: kind 5, format
 * 0, and a payload of 1 to DX_TAPE_LABEL_MAX bytes that starts at or
 * behind DX_TAPE_HEAD and ends inside the file. 1 with the payload's
 * offset and size and the size of the file, else 0. */
int dx_tape_label_head(const uint8_t *head, uint32_t *offset, uint32_t *size,
                       uint32_t *file_size);
/* 1 when the crc32 field of an item held whole in `file` matches its
 * bytes. It writes the field to zero for the sum and puts it back. */
int dx_tape_crc_ok(uint8_t *file, uint32_t file_size);
/* Reads the INI text of a label. 1 when it parses and holds version = 1
 * before any section: *out then holds start and the order. Else 0 with
 * *out empty. A value longer than an 8.3 name counts as missing. When a
 * key repeats, its last value counts. */
int dx_tape_label_parse(dx_tape_label_t *out, const char *text, uint32_t len);

/* The line of a launch result: "Tape ended, status <n>." built in `status`
 * for a result of 0 or more, else the line of the kernel's error. */
const char *dx_tape_result(int32_t rc, char *status, int cap);

#endif
