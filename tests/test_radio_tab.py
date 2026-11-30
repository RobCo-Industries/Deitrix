"""The RADIO tab in QEMU: its views and the radio it drives.

The tab logs one "deitrix: radio ..." line for each key it takes, before
the redraw. A key that changes nothing logs "deitrix: radio idle". So a
test that needs a frame on screen sends Back, which the tab never uses,
and waits for that line: the shell draws before it takes the next event.

QEMU has no sound device: Pip-OS prints each audio call as a trace line
"@RC stage=pipos ev=audio op=...". The trace is flushed late, so a test
looks for the ops it wants after a mark and waits for them.
"""

import re
import time

import pytest

from test_deitrix import boot_rom, golden, tabs, wait_ready, wait_tabs
from test_model import AUDIO, audio_after, card_target, mtools, wait_line
from pipos_testing import TIMEOUT, no_exception, screenshot
import controls

# Whole lines only: the serial buffer can end in the middle of one. The
# lines a frame or the service logs are not key lines.
KEY_LINE = re.compile(r"^deitrix: radio (?!shows |underrun|cannot play)(.*?)\r?\n", re.M)
SAVE_OK = re.compile(r"^deitrix: save DEITRIX\.SAV ok\r?\n", re.M)
UNDERRUN = "deitrix: radio underrun"
# The UI tones of src/ui/core.c: MOVE, SELECT, BACK, DENY.
UI_HZ = {1400, 1900, 900, 180}

# The sample card: stations 1 to 3 are tunes, 4 and 5 PCM tracks, rows
# 0 to 4. The tab has no settings: the cursor covers the stations only.
LAST_ROW = 4
DENY_HZ = 180


def key_lines(vm):
    return KEY_LINE.findall(vm.serial)


def key(vm, verb, want):
    """Taps a key and waits for the tab's next line, which must be `want`."""
    name = verb.__name__
    before = len(key_lines(vm))
    verb(vm)
    deadline = time.monotonic() + TIMEOUT
    while len(key_lines(vm)) <= before:
        assert time.monotonic() < deadline, f"no radio line after {name}\n{vm.serial}"
        time.sleep(0.05)
    got = key_lines(vm)[before]
    assert got == want, f"{name}: {got!r} != {want!r}\n{vm.serial}"


def shot(vm, tmp_path, name):
    """Makes sure the last frame is on screen, then compares it."""
    key(vm, controls.back, "idle")
    golden(screenshot(vm, tmp_path), name)


def walk(vm, start, end):
    """Moves the cursor from row `start` to row `end`."""
    step = controls.down if end > start else controls.up
    d = 1 if end > start else -1
    for row in range(start + d, end + d, d):
        key(vm, step, f"row={row}")


def ops_after(vm, mark):
    """The audio ops after the last serial line `mark`: [op]."""
    at = vm.serial.rindex(mark)
    return [m[1] for m in AUDIO.finditer(vm.serial, at)]


def wait_ops(vm, mark, op, count=1, timeout=TIMEOUT):
    """Waits for `count` audio ops `op` after the last line `mark`, returns all ops."""
    deadline = time.monotonic() + timeout
    while True:
        ops = ops_after(vm, mark)
        if ops.count(op) >= count:
            return ops
        assert time.monotonic() < deadline, f"wanted {count} op={op}\n{vm.serial}"
        time.sleep(0.1)


def test_radio_views(board, kernel_image, card, tmp_path, need_mtools):
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "RADIO")
        shot(vm, tmp_path, "radio")
        # UP at the top. LEFT on a station row logs nothing: the next
        # line is Back's.
        key(vm, controls.up, "end row=0")
        controls.page_prev(vm)
        key(vm, controls.back, "idle")
        # A tune: its first note is G4, 392 Hz.
        key(vm, controls.select, "station=1")
        wait_line(vm, "deitrix: radio shows Playing Morning")
        shot(vm, tmp_path, "radio_playing")
        tones = [rest for op, rest in audio_after(vm, "deitrix: radio station=1")
                 if op == "tone"]
        assert any(" hz=392 " in t for t in tones), vm.serial
        # Switch to a PCM station: the tune stops, the stream starts.
        walk(vm, 0, 3)
        key(vm, controls.select, "station=4")
        wait_line(vm, "deitrix: radio shows Playing Hearth")
        ops = wait_ops(vm, "deitrix: radio station=4", "pcm_next")
        assert ops.count("pcm") == 1, ops
        # The ROM stops the tune first. The trace may show no op=stop for
        # it: the library takes the stop and the PCM start in one tick and
        # traces only op=pcm. The tune is silent from op=pcm on.
        assert "tone" not in ops[ops.index("pcm"):], ops
        assert "pcm_end" not in ops, ops
        # SELECT on the playing station stops it.
        key(vm, controls.select, "off")
        wait_line(vm, "deitrix: radio shows Off")
        wait_ops(vm, "deitrix: radio off", "stop")
        # From PCM back to a tune: op=stop ends the stream before the tune.
        key(vm, controls.select, "station=4")
        wait_ops(vm, "deitrix: radio station=4", "pcm_next", count=1)
        walk(vm, 3, 0)
        key(vm, controls.select, "station=1")
        ops = wait_ops(vm, "deitrix: radio station=1", "tone")
        assert "stop" in ops and ops.index("stop") < ops.index("tone"), ops
        key(vm, controls.select, "off")
        # The cursor stops at the last station, with the deny tone.
        walk(vm, 0, LAST_ROW)
        key(vm, controls.down, f"end row={LAST_ROW}")
        mark = f"deitrix: radio end row={LAST_ROW}"
        deadline = time.monotonic() + TIMEOUT
        while not any(op == "tone" and f" hz={DENY_HZ} " in rest
                      for op, rest in audio_after(vm, mark)):
            assert time.monotonic() < deadline, vm.serial
            time.sleep(0.1)
        assert tabs(vm) == ["RADIO"], vm.serial
        no_exception(vm)


def test_radio_survives_a_reboot(board, kernel_image, card, tmp_path, need_mtools):
    """The station reaches DEITRIX.SAV. The next boot opens on RADIO with
    the station picked, not playing."""
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "RADIO")
        walk(vm, 0, 3)
        key(vm, controls.select, "station=4")
        key(vm, controls.select, "off")
        # A save after the last change. The station is the change: turning
        # the radio off stores nothing, so the save may come before "off".
        at = vm.serial.index("deitrix: radio station=4")
        deadline = time.monotonic() + 20
        while not SAVE_OK.search(vm.serial, at):
            assert time.monotonic() < deadline, vm.serial[at:]
            time.sleep(0.1)
        no_exception(vm)
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        loaded = re.compile(r"^deitrix: load DEITRIX\.SAV ok tab=4 volume=\d+ sound=1 station=4\r?$",
                            re.M)
        deadline = time.monotonic() + TIMEOUT
        while not loaded.search(vm.serial):
            assert time.monotonic() < deadline, vm.serial
            time.sleep(0.1)
        assert tabs(vm) == [], vm.serial
        key(vm, controls.back, "idle")
        golden(screenshot(vm, tmp_path), "radio_restored")
        # The radio does not resume at start.
        assert "op=pcm" not in vm.serial, vm.serial
        key(vm, controls.select, "station=4")
        no_exception(vm)


def test_radio_plays_across_the_tabs(board, kernel_image, card, need_mtools):
    """Station 5 keeps streaming through a walk over every tab."""
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "RADIO")
        walk(vm, 0, 4)
        key(vm, controls.select, "station=5")
        mark = "deitrix: radio station=5"
        ops = wait_ops(vm, mark, "pcm_next")
        start = ops.index("pcm")
        for i, name in enumerate(("STAT", "INV", "DATA", "MAP", "RADIO"), start=2):
            controls.to_tab(vm, name)
            assert wait_tabs(vm, i)[-1] == name, vm.serial
        ops = wait_ops(vm, mark, "pcm_next", ops.count("pcm_next") + 3)
        assert ops[start:].count("pcm") == 1, ops
        assert "stop" not in ops[start:] and "pcm_end" not in ops[start:], ops
        assert "tone" not in ops[start:], ops
        assert UNDERRUN not in vm.serial
        # Back on RADIO the cursor and the mark are where they were.
        key(vm, controls.select, "off")
        no_exception(vm)


def test_radio_no_file(board, kernel_image, card, tmp_path, need_mtools):
    mtools("mdel", "-i", card_target(card), "::PIPBOY/DATA/RADIO.INI")
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "RADIO")
        shot(vm, tmp_path, "radio_empty")
        # No stations: the tab takes no event.
        key(vm, controls.up, "idle")
        key(vm, controls.down, "idle")
        key(vm, controls.select, "idle")
        assert "deitrix: audio" not in vm.serial, vm.serial
        for word in ("station", "sound", "volume"):
            assert f"deitrix: radio {word}" not in vm.serial, vm.serial
        no_exception(vm)


def test_radio_station_missing(board, kernel_image, card, tmp_path, need_mtools):
    """A station whose tune is gone: listed dim, SELECT says so, no sound."""
    mtools("mdel", "-i", card_target(card), "::PIPBOY/DATA/RADIO/LULLABY.TUN")
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "RADIO")
        walk(vm, 0, 2)
        key(vm, controls.select, "station=3")
        wait_line(vm, "deitrix: radio cannot play")
        wait_line(vm, "deitrix: radio shows Cannot play Lullaby")
        shot(vm, tmp_path, "radio_nothing")
        # Only UI tones follow: the radio stays off, so they play.
        hz = [int(re.search(r" hz=(\d+)", rest)[1])
              for op, rest in audio_after(vm, "deitrix: radio station=3") if op == "tone"]
        assert set(hz) <= UI_HZ, hz
        no_exception(vm)


def ui_tones_only(vm, at):
    """The hz of each tone after serial offset `at`, all of them UI tones."""
    hz = [int(re.search(r" hz=(\d+)", m[2])[1]) for m in AUDIO.finditer(vm.serial, at)
          if m[1] == "tone"]
    assert set(hz) <= UI_HZ, (hz, vm.serial[at:])
    return hz


def test_tuner_moves_and_tunes(board, kernel_image, card, need_mtools):
    """A tuner detent moves the cursor one station and tunes it."""
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "RADIO")
        key(vm, controls.back, "idle")
        key(vm, controls.tune_up, "station=2")
        wait_line(vm, "deitrix: radio shows Playing Walking")
        key(vm, controls.tune_down, "station=1")
        wait_line(vm, "deitrix: radio shows Playing Morning")
        # Morning's first note is G4, 392 Hz.
        wait_for_tone = time.monotonic() + TIMEOUT
        while not any(op == "tone" and " hz=392 " in rest
                      for op, rest in audio_after(vm, "deitrix: radio station=1")):
            assert time.monotonic() < wait_for_tone, vm.serial
            time.sleep(0.1)
        key(vm, controls.tune_down, "end row=0")
        key(vm, controls.select, "off")
        wait_ops(vm, "deitrix: radio off", "stop")
        no_exception(vm)


def test_tuner_spin_starts_one_station(board, kernel_image, card, need_mtools):
    """One event of three detents: three station lines, one start."""
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "RADIO")
        key(vm, controls.back, "idle")
        before = len(key_lines(vm))
        controls.raw_turn(vm, 3, dial=controls.TUNE)
        wait_line(vm, "deitrix: radio shows Playing Hearth")
        assert key_lines(vm)[before:before + 3] == ["station=2", "station=3", "station=4"], \
            vm.serial
        ops = wait_ops(vm, "deitrix: radio station=2", "pcm_next")
        pcm = [rest for op, rest in audio_after(vm, "deitrix: radio station=2") if op == "pcm"]
        assert len(pcm) == 1 and " rate=8000 " in pcm[0], (pcm, vm.serial)
        ui_tones_only(vm, vm.serial.index("deitrix: radio station=2"))
        assert "shows Playing Walking" not in vm.serial, vm.serial
        assert "shows Playing Lullaby" not in vm.serial, vm.serial
        assert "pcm_end" not in ops, ops
        key(vm, controls.select, "off")
        no_exception(vm)


def test_tuner_stops_at_the_last_station(board, kernel_image, card, need_mtools):
    """A spin past the end tunes the last station; the rest is ignored."""
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "RADIO")
        key(vm, controls.back, "idle")
        before = len(key_lines(vm))
        controls.raw_turn(vm, 12, dial=controls.TUNE)
        wait_line(vm, "deitrix: radio shows Playing Drift")
        deadline = time.monotonic() + TIMEOUT
        while len(key_lines(vm)) < before + 8:
            assert time.monotonic() < deadline, vm.serial
            time.sleep(0.05)
        want = ["station=2", "station=3", "station=4", "station=5"] + ["end row=4"] * 4
        assert key_lines(vm)[before:] == want, vm.serial
        key(vm, controls.select, "off")
        no_exception(vm)


def test_tuner_dead_station(board, kernel_image, card, need_mtools):
    """A tuner step onto a station with nothing to play stops the radio."""
    mtools("mdel", "-i", card_target(card), "::PIPBOY/DATA/RADIO/LULLABY.TUN")
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "RADIO")
        key(vm, controls.back, "idle")
        key(vm, controls.tune_up, "station=2")
        wait_ops(vm, "deitrix: radio station=2", "tone")
        key(vm, controls.tune_up, "station=3")
        wait_line(vm, "deitrix: radio cannot play")
        wait_line(vm, "deitrix: radio shows Cannot play Lullaby")
        at = vm.serial.index("deitrix: radio station=3")
        assert vm.serial.index("deitrix: radio cannot play") > at, vm.serial
        wait_ops(vm, "deitrix: radio station=3", "stop")
        ui_tones_only(vm, at)
        no_exception(vm)


def test_tuner_off_radio_denies(board, kernel_image, card, need_mtools):
    """Off RADIO the tuner plays the deny tone and changes nothing."""
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        # The tab at start is STAT. Wait out the boot's own log.
        time.sleep(1)
        at = len(vm.serial)
        controls.tune_up(vm)
        deadline = time.monotonic() + TIMEOUT
        while not any(m[1] == "tone" and " hz=180 " in m[2]
                      for m in AUDIO.finditer(vm.serial, at)):
            assert time.monotonic() < deadline, vm.serial[at:]
            time.sleep(0.1)
        assert "deitrix: radio" not in vm.serial[at:], vm.serial[at:]
        assert "deitrix: tab=" not in vm.serial[at:], vm.serial[at:]
        no_exception(vm)


LONG_S = 60
LONG_BOARDS = ("raspi0", "raspi2b")


def test_radio_long_run(board, kernel_image, card, need_mtools):
    """Station 4 left playing for 60 s: a chunk a second, no end, no gap.

    An underrun shows twice: the service logs "deitrix: radio underrun"
    when it finds the queue dry, and Pip-OS traces op=pcm_end when the
    sound runs out. The track loops, so neither may come."""
    if board not in LONG_BOARDS:
        pytest.skip("the long run is for raspi0 and raspi2b")
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "RADIO")
        walk(vm, 0, 3)
        key(vm, controls.select, "station=4")
        mark = "deitrix: radio station=4"
        wait_ops(vm, mark, "pcm")
        began = time.monotonic()
        time.sleep(LONG_S)
        ops = [o for o, _ in audio_after(vm, mark)]
        start = ops.index("pcm")
        played = time.monotonic() - began
        # One chunk a second; the trace may lag a little.
        assert ops[start:].count("pcm_next") >= LONG_S - 5, (played, ops.count("pcm_next"))
        assert "pcm_end" not in ops[start:] and "stop" not in ops[start:], ops
        assert UNDERRUN not in vm.serial
        no_exception(vm)
