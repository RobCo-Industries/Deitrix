"""The volume wheel in QEMU: the footer indicator, the stores and the start rule.

Pip-OS owns the master. A turn of the wheel moves it and prints
"what=master value=<n>", then the ROM gets one system event with the new
level. The ROM shows a gauge row in the footer for 1500 ms after the last
event, keeps a copy in DEITRIX.SAV and asks the kernel to store PIPOS.SET,
both by the autosave's rules. The shell logs "deitrix: volume shown=<n>"
and "deitrix: volume hidden" after the frame is on screen.

A tab change leaves a save pending for about two seconds, and its save
line can land in any wait. A test that looks for a save marks the serial
position at the change it means first.
"""

import re
import subprocess
import time

from pipos_testing import TIMEOUT, minimal_env, no_exception, screenshot
from conftest import serial_line
from test_data import NOTES, SETTINGS, TAPE_RC, add_tapes, holo_files, tapes, to_data, to_tapes
from test_data_audio import next_line
from test_deitrix import boot_rom, golden, wait_ready
from test_model import card_target, mtools, wait_line
from test_sound_kinds import set_levels, tones_after, wait_for
from test_stat import key as line_key
from test_stat import settled
import controls

assert tapes  # a fixture, used by name

MOVE_HZ = 1400
DENY_HZ = 180
MASTER = re.compile(r"ev=control what=master value=(\d+)\b")
SHOWN = serial_line(r"deitrix: volume shown=(\d+)")
HIDDEN = serial_line(r"deitrix: volume hidden")
SET_OK = serial_line(r"deitrix: save PIPOS\.SET ok")
SAVE_OK = serial_line(r"deitrix: save DEITRIX\.SAV ok")
LOAD_LINE = re.compile(r"^deitrix: load DEITRIX\.SAV ok tab=\d+ volume=(\d+) ", re.M)
READY = "deitrix: ready"
SET_PATH = "::PIPBOY/PIPOS.SET"
# The stock card starts the master at 80.
STOCK_MASTER = 80
# The wait for a line that must not come.
QUIET_S = 3


def turn(vm, detents, mark=None):
    """Turns the wheel and returns the level of the kernel's master line
    after `mark`, and that line's end."""
    if mark is None:
        mark = len(vm.serial)
    controls.raw_volume(vm, detents)
    m = wait_for(lambda: MASTER.search(vm.serial, mark), "no master line", vm)
    return int(m[1]), m.end()


def wait_after(vm, pattern, at, what):
    return wait_for(lambda: pattern.search(vm.serial, at), what, vm)


def wait_saves(vm, at):
    """Both save lines after offset `at`: the end of each."""
    deadline = time.monotonic() + 20
    while not (SET_OK.search(vm.serial, at) and SAVE_OK.search(vm.serial, at)):
        assert time.monotonic() < deadline, vm.serial[at:]
        time.sleep(0.05)
    return SET_OK.search(vm.serial, at).end(), SAVE_OK.search(vm.serial, at).end()


def audio_open(vm):
    """From DATA's NOTES back to SETTINGS, then the push: the open line."""
    line_key(vm, controls.page_prev, SETTINGS)
    got = next_line(vm, controls.select)
    assert got.startswith("open volume="), got
    return got


def open_volume(vm):
    """The master the audio page opens at, from another tab."""
    to_data(vm)
    return int(re.match(r"open volume=(\d+) ", audio_open(vm))[1])


def write_set_volume(card, tmp_path, level):
    """Rewrites the volume of PIPOS.SET, the file the kernel starts from."""
    text = subprocess.run(["mtype", "-i", card_target(card), SET_PATH], check=True,
                          env=minimal_env(MTOOLS_SKIP_CHECK="1"),
                          capture_output=True, text=True).stdout
    text, n = re.subn(r"(?m)^volume *=.*$", f"volume = {level}", text)
    assert n == 1, text
    path = tmp_path / "PIPOS.SET"
    path.write_text(text)
    mtools("mcopy", "-o", "-i", card_target(card), str(path), SET_PATH)


def test_wheel_shows_and_ends(board, kernel_image, card, tmp_path, need_mtools):
    """A turn shows the gauge row in the footer, plays the move tone, and
    the footer gets its hint back 1500 ms later."""
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        level, at = turn(vm, -2)
        assert level == STOCK_MASTER - 10, level
        wait_after(vm, re.compile(rf"^deitrix: volume shown={level}\r?$", re.M), at,
                   "no shown line")
        golden(screenshot(vm, tmp_path), "volume_wheel")
        wait_for(lambda: [t for t in tones_after(vm, at) if t[0] == MOVE_HZ],
                 "no move tone", vm)
        wait_after(vm, HIDDEN, at, "no hidden line")
        golden(settled(vm, tmp_path), "stat")
        no_exception(vm)


def test_wheel_turn_survives_a_reboot(board, kernel_image, card, need_mtools):
    """A turn reaches both saves, and the next boot starts at it with
    nothing more to store."""
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        mark = len(vm.serial)
        level, at = turn(vm, -2, mark)
        turned = time.monotonic()
        seen = {}
        deadline = time.monotonic() + 20
        while len(seen) < 2:
            for name, pattern in (("PIPOS.SET", SET_OK), ("DEITRIX.SAV", SAVE_OK)):
                if name not in seen and pattern.search(vm.serial, mark):
                    seen[name] = time.monotonic() - turned
            assert time.monotonic() < deadline, vm.serial[mark:]
            time.sleep(0.05)
        print(f"save lines after the turn: {seen}")
        no_exception(vm)
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        assert LOAD_LINE.findall(vm.serial) == [str(level)], vm.serial
        ready = vm.serial.index(READY)
        time.sleep(QUIET_S)
        assert not SET_OK.search(vm.serial, ready), vm.serial[ready:]
        assert "deitrix: save PIPOS.SET" not in vm.serial, vm.serial
        assert open_volume(vm) == level, vm.serial
        no_exception(vm)


def test_kernel_master_wins_at_start(board, kernel_image, card, tmp_path, need_mtools):
    """DEITRIX.SAV says 70 and PIPOS.SET says 40: the kernel's 40 wins,
    and both saves are written once."""
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        mark = len(vm.serial)
        level, _ = turn(vm, -2, mark)
        assert level == 70, level
        wait_saves(vm, mark)
        no_exception(vm)
    write_set_volume(card, tmp_path, 40)
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        assert LOAD_LINE.findall(vm.serial) == ["70"], vm.serial
        wait_saves(vm, 0)
        time.sleep(QUIET_S)
        assert len(SET_OK.findall(vm.serial)) == 1, vm.serial
        assert len(SAVE_OK.findall(vm.serial)) == 1, vm.serial
        assert not MASTER.search(vm.serial), vm.serial
        assert "op=gain" not in vm.serial, vm.serial
        assert open_volume(vm) == 40, vm.serial
        no_exception(vm)
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        assert LOAD_LINE.findall(vm.serial) == ["40"], vm.serial
        no_exception(vm)


def test_wheel_at_the_limit(board, kernel_image, card, tmp_path, need_mtools):
    """At 100 a clockwise detent changes nothing: the row shows 100, the
    deny tone plays, and nothing is stored."""
    set_levels(card, tmp_path, {"volume": 100})
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        level, at = turn(vm, 1)
        assert level == 100, level
        wait_after(vm, re.compile(r"^deitrix: volume shown=100\r?$", re.M), at,
                   "no shown line")
        wait_for(lambda: [t for t in tones_after(vm, at) if t[0] == DENY_HZ],
                 "no deny tone", vm)
        time.sleep(QUIET_S)
        assert not SET_OK.search(vm.serial, at), vm.serial[at:]
        no_exception(vm)


def test_wheel_while_a_tape_runs(board, kernel_image, card, tapes, need_mtools):
    """The tape gets the wheel's event, not the ROM. After the tape the
    ROM reads the master once, with no indicator, and stores it."""
    target = card_target(card)
    for name in holo_files(target):
        mtools("mdel", "-i", target, f"::PIPBOY/HOLO/{name}")
    add_tapes(card, tapes, ["linetest"])
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        to_tapes(vm)
        mark = len(vm.serial)
        controls.select(vm)
        wait_line(vm, 'linetest: ready args ""')
        level, _ = turn(vm, -2, mark)
        assert level == STOCK_MASTER - 10, level
        before = len(TAPE_RC.findall(vm.serial))
        controls.select(vm)
        wait_for(lambda: len(TAPE_RC.findall(vm.serial)) > before, "no tape end", vm)
        end = vm.serial.index("deitrix: data tape rc=", mark)
        wait_saves(vm, end)
        assert "deitrix: volume shown" not in vm.serial[mark:], vm.serial[mark:]
        # Back from TAPES through NOTES to SETTINGS.
        line_key(vm, controls.page_prev, NOTES)
        got = audio_open(vm)
        assert got.startswith(f"open volume={level} "), got
        no_exception(vm)
