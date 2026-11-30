"""The audio page of DATA's SETTINGS in QEMU: the four levels, their gains, the store.

A push on the Audio row of SETTINGS opens the page. Each event it takes
logs one "deitrix: audio ..." line before the redraw, so key() reads
them. A push on a row starts adjusting it, and the list knob then
steps its level. A test takes its screenshot once two in a row match.

Every test but the last one boots a card whose PIPOS.CFG sets the
master and the four levels, so no test depends on a default. Pip-OS
computes one gain per play:

    gain = (master * level * level * trim + 5000) / 10000

with a trim of 100 for the ROM. A start line shows vol= as gain / 100
rounded down, and ends with gain=<n> only when the gain is not a
multiple of 100.
"""

import re
import subprocess
import time

from pipos_testing import TIMEOUT, minimal_env, no_exception
from test_data import NOTES, SETTINGS, to_data
from test_deitrix import boot_rom, golden, tabs, wait_ready, wait_tabs
from test_model import card_target
from test_radio_tab import UI_HZ, walk
from test_radio_tab import key as radio_key
from test_stat import count, settled, wait_count
from test_stat import key as line_key
import controls
from test_sound_kinds import LEVELS, TONE, set_levels, tones_after, wait_for

MOVE_HZ = 1400
DENY_HZ = 180
KEY_LINE = re.compile(r"^deitrix: audio (.*?)\r?\n", re.M)
GAIN = re.compile(r"^@RC stage=pipos ev=audio op=gain gain=(\d+) t_ms=\d+\r?$", re.M)
AUDIO = re.compile(r"^@RC stage=pipos ev=audio op=(\w+)", re.M)
SET_PATH = "::PIPBOY/PIPOS.SET"
SET_OK = re.compile(r"^deitrix: save PIPOS\.SET ok\r?$", re.M)
SAVE_OK = re.compile(r"^deitrix: save DEITRIX\.SAV ok\r?$", re.M)
# The rows by their keys, in order.
ROWS = ["radio", "sfx", "recordings", "games"]
# The time a test waits for a line that must not come.
QUIET_S = 1.5


def gain(master, level):
    """The gain of a ROM's play, by the spec's formula."""
    return (master * level * level * 100 + 5000) // 10000


def fields(master, level):
    """The vol= value and the gain= tail of a start line at these levels."""
    g = gain(master, level)
    return str(g // 100), "" if g % 100 == 0 else f" gain={g}"


def open_line(levels):
    return (f"open radio={levels['radio']} sfx={levels['sfx']} "
            f"recordings={levels['recordings']} games={levels['games']}")


def key(vm, verb, want):
    """Taps a key and waits for the page's next line, which must be `want`."""
    name = verb.__name__
    before = len(KEY_LINE.findall(vm.serial))
    verb(vm)
    deadline = time.monotonic() + TIMEOUT
    while len(KEY_LINE.findall(vm.serial)) <= before:
        assert time.monotonic() < deadline, f"no audio line after {name}\n{vm.serial}"
        time.sleep(0.05)
    got = KEY_LINE.findall(vm.serial)[before]
    assert got == want, f"{name}: {got!r} != {want!r}\n{vm.serial}"


def open_page(vm, levels):
    """From another tab to DATA, back to SETTINGS, then the push."""
    to_data(vm)
    line_key(vm, controls.page_prev, SETTINGS)
    key(vm, controls.select, open_line(levels))


def row_walk(vm, start, end):
    """Moves the page's cursor from row `start` to row `end`."""
    step = controls.down if end > start else controls.up
    d = 1 if end > start else -1
    for row in range(start + d, end + d, d):
        key(vm, step, f"row={ROWS[row]}")


def tone_of(vm, at, hz):
    """Waits for the first op=tone of `hz` after offset `at`."""
    return wait_for(lambda: [t for t in tones_after(vm, at) if t[0] == hz],
                    f"no tone of {hz} Hz", vm)[0]


def test_audio_page_and_keys(board, kernel_image, card, tmp_path, need_mtools):
    set_levels(card, tmp_path, LEVELS)
    master = LEVELS["volume"]
    assert fields(master, 45) == ("16", " gain=1620")
    assert fields(master, 35) == ("9", " gain=980")
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        open_page(vm, LEVELS)
        golden(settled(vm, tmp_path), "data_audio")
        # A step on Radio tunes: its tone carries the new radio gain.
        key(vm, controls.select, "adjust radio")
        key(vm, controls.more, "radio=45")
        at = vm.serial.rindex("deitrix: audio radio=45")
        tone = tone_of(vm, at, MOVE_HZ)
        assert (tone[1], tone[3]) == fields(master, 45), tone
        key(vm, controls.select, "done radio")
        # Walk to Games. A turn on past the last row plays the deny tone:
        # once it is in the trace, the next move tone is the step's.
        row_walk(vm, 0, 3)
        mark = len(vm.serial)
        key(vm, controls.down, "end row=games")
        deny = vm.serial.index("deitrix: audio end row=games", mark)
        tone_of(vm, deny, DENY_HZ)
        after = max(m.end() for m in TONE.finditer(vm.serial) if m[1] == str(DENY_HZ))
        key(vm, controls.select, "adjust games")
        key(vm, controls.more, "games=35")
        tone = tone_of(vm, after, MOVE_HZ)
        assert (tone[1], tone[3]) == fields(master, 35), tone
        golden(settled(vm, tmp_path), "data_audio_adjust")
        # No level change while nothing plays prints op=gain.
        assert " op=gain " not in vm.serial[at:], vm.serial[at:]
        # The push ends adjusting, the long push closes the page.
        key(vm, controls.select, "done games")
        key(vm, controls.back, "closed")
        # Open again and move the mode selector: the tab changes and the
        # page closes. Back on DATA, SETTINGS shows.
        levels = dict(LEVELS, radio=45, games=35)
        key(vm, controls.select, open_line(levels))
        controls.to_tab(vm, "STAT")
        assert wait_tabs(vm, 2)[-1] == "STAT", vm.serial
        before = count(vm, SETTINGS)
        controls.to_tab(vm, "DATA")
        assert wait_tabs(vm, 3)[-1] == "DATA", vm.serial
        assert wait_count(vm, SETTINGS, before + 1)[-1] == ("0", "1"), vm.serial
        # Open again: one wheel detent forward shows NOTES, with no tab line.
        key(vm, controls.select, open_line(levels))
        line_key(vm, controls.page_next, NOTES)
        assert tabs(vm) == ["DATA", "STAT", "DATA"], vm.serial
        no_exception(vm)


def test_station_follows_its_level(board, kernel_image, card, tmp_path, need_mtools):
    set_levels(card, tmp_path, LEVELS)
    master = LEVELS["volume"]
    assert gain(master, 55) == 2420
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "RADIO")
        # Station 4 is a recorded track: it plays as recordings.
        walk(vm, 0, 3)
        radio_key(vm, controls.select, "station=4")
        start = vm.serial.rindex("deitrix: radio station=4")
        wait_for(lambda: "op=pcm_next" in vm.serial[start:], "no op=pcm_next", vm)
        open_page(vm, LEVELS)
        row_walk(vm, 0, 2)
        key(vm, controls.select, "adjust recordings")
        key(vm, controls.more, "recordings=55")
        at = vm.serial.rindex("deitrix: audio recordings=55")
        got = wait_for(lambda: GAIN.findall(vm.serial, at), "no op=gain", vm)
        key(vm, controls.select, "done recordings")
        row_walk(vm, 2, 0)
        key(vm, controls.select, "adjust radio")
        key(vm, controls.more, "radio=45")
        mid = vm.serial.rindex("deitrix: audio radio=45")
        time.sleep(QUIET_S)
        assert GAIN.findall(vm.serial, at) == [str(gain(master, 55))], vm.serial[at:]
        assert got == [str(gain(master, 55))], got
        assert not GAIN.findall(vm.serial, mid), vm.serial[mid:]
        # The stream goes on: one start, no tone, no stop, no end.
        ops = [m[1] for m in AUDIO.finditer(vm.serial, start)]
        first = ops.index("pcm")
        assert "tone" not in ops[first:], ops
        assert "stop" not in ops[first:] and "pcm_end" not in ops[first:], ops
        assert ops[first:].count("pcm") == 1, ops
        no_exception(vm)


def test_levels_survive_a_reboot(board, kernel_image, card, tmp_path, need_mtools):
    """Two steps reach PIPOS.SET. The next boot starts at them, though
    PIPOS.CFG still says otherwise."""
    set_levels(card, tmp_path, LEVELS)
    master = LEVELS["volume"]
    stored = dict(LEVELS, radio=45, recordings=55)
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        open_page(vm, LEVELS)
        key(vm, controls.select, "adjust radio")
        key(vm, controls.more, "radio=45")
        key(vm, controls.select, "done radio")
        row_walk(vm, 0, 2)
        key(vm, controls.select, "adjust recordings")
        key(vm, controls.more, "recordings=55")
        key(vm, controls.select, "done recordings")
        key(vm, controls.back, "closed")
        at = vm.serial.rindex("deitrix: audio closed")
        deadline = time.monotonic() + 20
        while not (SET_OK.search(vm.serial, at) and SAVE_OK.search(vm.serial)):
            assert time.monotonic() < deadline, vm.serial[at:]
            time.sleep(0.1)
        no_exception(vm)
    text = subprocess.run(["mtype", "-i", card_target(card), SET_PATH], check=True,
                          env=minimal_env(MTOOLS_SKIP_CHECK="1"),
                          capture_output=True).stdout
    assert text == (b"[audio]\nvolume = 80\nradio = 45\nsfx = 100\n"
                    b"recordings = 55\ngames = 30\n"), text
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        assert " ev=levels " not in vm.serial, vm.serial
        assert tabs(vm) == [], vm.serial
        # The save brings the boot back to DATA.
        assert "deitrix: start tab=DATA " in vm.serial, vm.serial
        line_key(vm, controls.page_prev, SETTINGS)
        key(vm, controls.select, open_line(stored))
        key(vm, controls.back, "closed")
        controls.to_tab(vm, "RADIO")
        assert wait_tabs(vm, 1)[-1] == "RADIO", vm.serial
        radio_key(vm, controls.select, "station=1")
        mark = vm.serial.rindex("deitrix: radio station=1")
        tune = wait_for(lambda: [t for t in tones_after(vm, mark) if t[0] not in UI_HZ],
                        "no tune", vm)
        assert all((v, tail) == fields(master, 45) for _, v, _, tail in tune), tune
        assert "deitrix: save PIPOS.SET" not in vm.serial, vm.serial
        no_exception(vm)


def test_nothing_stores_by_itself(board, kernel_image, card, need_mtools):
    """The stock card: no level changes, so nothing is stored."""
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        time.sleep(3)
        assert "deitrix: save PIPOS.SET" not in vm.serial, vm.serial
        no_exception(vm)
