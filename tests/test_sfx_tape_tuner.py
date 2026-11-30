"""The tape and tuner sounds in QEMU: "UI sounds" on Full.

The test reads the audio trace and finds each table by the length and
CRC-32 of src/services/sfx_table.h. The trace is flushed late, so each
step waits for its sound's line before the next input.
"""

import time

from conftest import serial_line
from pipos_testing import TIMEOUT, no_exception
import controls
from test_deitrix import boot_rom, wait_ready, wait_tabs
from test_model import card_target, mtools, wait_line
from test_sfx import SELECT, TABLES, plays_after, wait_for
from test_weep import SETTLE_S, sound_on, write_settings

TUNER = (37500,) + TABLES["TUNER"]
TAPE_START = (37500,) + TABLES["TAPE_START"]
TAPE_STOP = (37500,) + TABLES["TAPE_STOP"]
# One table play with its t_ms.
PLAY = serial_line(r"@RC stage=pipos ev=audio op=pcm rate=(\d+) len=(\d+) .*?crc=([0-9a-fA-F]+) "
                   r"t_ms=(\d+).*?")
TONE_T = serial_line(r"@RC stage=pipos ev=audio op=tone hz=[1-9]\d* .*?t_ms=(\d+).*?")
PCM_END = "ev=audio op=pcm_end"
# The kernel's timer tick: the trace's own jitter.
TICK_MS = 10


def timed_plays(vm, at, table):
    """The t_ms of each play of `table` after serial offset `at`."""
    return [int(m[4]) for m in PLAY.finditer(vm.serial, at)
            if (int(m[1]), int(m[2]), int(m[3], 16)) == table]


def boot_full(kernel_image, board, card, tmp_path):
    sound_on(card, tmp_path)
    write_settings(card, tmp_path, ui_sound=2)
    vm = boot_rom(kernel_image, board, sd=card)
    return vm


def test_tape_start_ends_before_the_launch(board, kernel_image, card, tmp_path, need_mtools):
    with boot_full(kernel_image, board, card, tmp_path) as vm:
        wait_ready(vm)
        wait_line(vm, "deitrix: load DEITRIX.SAV ok tab=0 volume=80 sound=2 station=0")
        time.sleep(SETTLE_S)
        controls.to_tab(vm, "DATA")
        assert wait_tabs(vm, 1)[-1] == "DATA", vm.serial
        mark = len(vm.serial)
        controls.page_next(vm)
        wait_for(vm, "no tapes line", lambda: "deitrix: data tapes " in vm.serial[mark:])
        time.sleep(SETTLE_S)
        mark = len(vm.serial)
        controls.select(vm)
        wait_line(vm, "culvert: title")
        start = vm.serial.index("ev=holo_start", mark)
        before = vm.serial[mark:start]
        # The start sound played and ended before the kernel started the tape.
        assert timed_plays(vm, mark, TAPE_START) != [], vm.serial[mark:]
        assert vm.serial.index("len=%d " % TAPE_START[1], mark) < start, vm.serial[mark:]
        assert PCM_END in before[before.index("len=%d " % TAPE_START[1]):], before
        assert SELECT not in plays_after(vm, mark), vm.serial[mark:]
        # Quit the tape: the stop sound follows its return.
        controls.down(vm)
        wait_line(vm, "culvert: menu item=1")
        controls.select(vm)
        wait_line(vm, "deitrix: data tape rc=0")
        back = vm.serial.index("deitrix: data tape rc=0", mark)
        wait_for(vm, "no tape stop sound", lambda: timed_plays(vm, back, TAPE_STOP) != [])
        time.sleep(SETTLE_S)
        assert [p for p in plays_after(vm, back) if p in (TAPE_STOP, SELECT)] == [TAPE_STOP], \
            vm.serial[back:]
        no_exception(vm)


def test_tape_start_ends_before_the_launch_under_a_key_burst(board, kernel_image, card, tmp_path,
                                                             need_mtools):
    # Keys right after SELECT end each round of the wait at once. The
    # clock still bounds the wait, so the sound ends before the tape.
    with boot_full(kernel_image, board, card, tmp_path) as vm:
        wait_ready(vm)
        wait_line(vm, "deitrix: load DEITRIX.SAV ok tab=0 volume=80 sound=2 station=0")
        time.sleep(SETTLE_S)
        controls.to_tab(vm, "DATA")
        assert wait_tabs(vm, 1)[-1] == "DATA", vm.serial
        mark = len(vm.serial)
        controls.page_next(vm)
        wait_for(vm, "no tapes line", lambda: "deitrix: data tapes " in vm.serial[mark:])
        time.sleep(SETTLE_S)
        mark = len(vm.serial)
        controls.select(vm)
        # The burst waits for the start sound. On a slow host 60 detents can
        # reach the kernel before the ROM reads its click, and a full queue
        # drops the click.
        wait_for(vm, "no tape start sound",
                 lambda: "len=%d " % TAPE_START[1] in vm.serial[mark:])
        for _ in range(60):
            controls.page_prev(vm)
            if "ev=holo_start" in vm.serial[mark:]:
                break
        wait_line(vm, "culvert: title")
        start = vm.serial.index("ev=holo_start", mark)
        before = vm.serial[mark:start]
        assert vm.serial.index("len=%d " % TAPE_START[1], mark) < start, vm.serial[mark:]
        assert PCM_END in before[before.index("len=%d " % TAPE_START[1]):], before
        no_exception(vm)


def test_tuner_before_a_station_and_after_its_stop(board, kernel_image, card, tmp_path,
                                                  need_mtools):
    with boot_full(kernel_image, board, card, tmp_path) as vm:
        wait_ready(vm)
        wait_line(vm, "deitrix: load DEITRIX.SAV ok tab=0 volume=80 sound=2 station=0")
        time.sleep(SETTLE_S)
        controls.to_tab(vm, "RADIO")
        assert wait_tabs(vm, 1)[-1] == "RADIO", vm.serial
        time.sleep(SETTLE_S)
        mark = len(vm.serial)
        controls.select(vm)
        wait_line(vm, "deitrix: radio station=1")
        wait_for(vm, "no tuner", lambda: timed_plays(vm, mark, TUNER) != [])
        tuner = timed_plays(vm, mark, TUNER)[0]
        wait_for(vm, "no station sound",
                 lambda: [int(m[1]) for m in TONE_T.finditer(vm.serial, mark)] != [])
        first = [int(m[1]) for m in TONE_T.finditer(vm.serial, mark)][0]
        assert first >= tuner + 100 - TICK_MS, (tuner, first, vm.serial[mark:])
        # The tuner ends before the station's first sound line.
        at = vm.serial.index("len=%d " % TUNER[1], mark)
        tone_at = next(TONE_T.finditer(vm.serial, mark)).start()
        assert PCM_END in vm.serial[at:tone_at], vm.serial[mark:]
        assert SELECT not in plays_after(vm, mark), vm.serial[mark:]
        time.sleep(SETTLE_S)
        # SELECT again stops the station, and the tuner plays again.
        mark = len(vm.serial)
        controls.select(vm)
        wait_line(vm, "deitrix: radio off")
        wait_for(vm, "no tuner after the stop", lambda: timed_plays(vm, mark, TUNER) != [])
        time.sleep(SETTLE_S)
        assert [p for p in plays_after(vm, mark) if p in (TUNER, SELECT)] == [TUNER], \
            vm.serial[mark:]
        no_exception(vm)


def test_tuner_with_a_station_file_missing(board, kernel_image, card, tmp_path, need_mtools):
    # Station 3's tune is gone: on Full the radio says so, as on On.
    mtools("mdel", "-i", card_target(card), "::PIPBOY/DATA/RADIO/LULLABY.TUN")
    with boot_full(kernel_image, board, card, tmp_path) as vm:
        wait_ready(vm)
        wait_line(vm, "deitrix: load DEITRIX.SAV ok tab=0 volume=80 sound=2 station=0")
        time.sleep(SETTLE_S)
        controls.to_tab(vm, "RADIO")
        assert wait_tabs(vm, 1)[-1] == "RADIO", vm.serial
        time.sleep(SETTLE_S)
        controls.down(vm)
        wait_line(vm, "deitrix: radio row=1")
        controls.down(vm)
        wait_line(vm, "deitrix: radio row=2")
        controls.select(vm)
        wait_line(vm, "deitrix: radio station=3")
        wait_line(vm, "deitrix: radio cannot play")
        wait_line(vm, "deitrix: radio shows Cannot play Lullaby")
        no_exception(vm)


def test_tuner_step_plays_the_tuner_sound(board, kernel_image, card, tmp_path, need_mtools):
    with boot_full(kernel_image, board, card, tmp_path) as vm:
        wait_ready(vm)
        wait_line(vm, "deitrix: load DEITRIX.SAV ok tab=0 volume=80 sound=2 station=0")
        time.sleep(SETTLE_S)
        controls.to_tab(vm, "RADIO")
        assert wait_tabs(vm, 1)[-1] == "RADIO", vm.serial
        time.sleep(SETTLE_S)
        mark = len(vm.serial)
        controls.tune_up(vm)
        wait_line(vm, "deitrix: radio station=2")
        wait_for(vm, "no tuner", lambda: timed_plays(vm, mark, TUNER) != [])
        tuner = timed_plays(vm, mark, TUNER)[0]
        wait_for(vm, "no station sound",
                 lambda: [int(m[1]) for m in TONE_T.finditer(vm.serial, mark)] != [])
        first = [int(m[1]) for m in TONE_T.finditer(vm.serial, mark)][0]
        assert first >= tuner + 100 - TICK_MS, (tuner, first, vm.serial[mark:])
        # The tuner ends before the station's first sound line.
        at = vm.serial.index("len=%d " % TUNER[1], mark)
        tone_at = next(TONE_T.finditer(vm.serial, mark)).start()
        assert PCM_END in vm.serial[at:tone_at], vm.serial[mark:]
        assert timed_plays(vm, mark, TUNER) == [tuner], vm.serial[mark:]
        no_exception(vm)
