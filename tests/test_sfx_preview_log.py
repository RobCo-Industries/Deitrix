"""Saves the serial log of one session with the table sounds, for `make sfx-preview`.

It runs only with --sfx-preview-log PATH. The card is the one make
sdimage writes, its PIPOS.CFG set as for make boot-sound, with the
system sound on, and a DEITRIX.SAV with "UI sounds" on "Full + hum".
The hum runs under the session, so it never goes quiet. The session:

- the boot, up to the weep and the hum's start after it
- the mode selector through the other four modes, STAT to RADIO
- a station on, then off, each with the tuner sound
- four rows down on RADIO, the stations 2 to 5
- the mode selector to INV, RIGHT to the next category, SELECT, BACK
- the mode selector to DATA, RIGHT to TAPES, a tape launched and left by Quit,
  with the tape start and stop sounds, then the hum's return

The kernel keeps only the newest sound request inside one 10 ms tick,
so each input waits for its sound before the next one. Each part ends
with about half a second of quiet. RobCo-Core's tools/audio_preview.py
turns the log into a WAV file.
"""

import re
import time

import pytest

from pipos_testing import TIMEOUT, no_exception
import controls
from test_boot_sound_log import CFG, CFG_PATH
from test_deitrix import boot_rom, wait_ready, wait_tabs
from test_model import card_target, mtools, wait_line
from test_sfx import TABLES, plays_after
from test_sfx_hum import audio
from test_sfx_tape_tuner import TAPE_START, TAPE_STOP, TUNER
from test_weep import WEEP, write_settings

GAP_S = 0.5
STATION_S = 3.0
SOUND = re.compile(r"ev=audio op=(?:pcm|tone) ")


def wait_for(vm, what, done):
    deadline = time.monotonic() + TIMEOUT
    while not done():
        assert time.monotonic() < deadline, f"{what}\n{vm.serial}"
        time.sleep(0.05)


def sounded(vm, what, act):
    """Runs `act`, waits for a sound to start after it, then the gap."""
    mark = len(vm.serial)
    act()
    wait_for(vm, f"no sound after {what}", lambda: SOUND.search(vm.serial, mark))
    time.sleep(GAP_S)


def to_mode(vm, tab, count):
    sounded(vm, f"to {tab}", lambda: controls.to_tab(vm, tab))
    assert wait_tabs(vm, count)[-1] == tab, vm.serial


def keyed(vm, verb, line):
    """Taps a key, waits for the ROM's line and for a sound."""
    name = verb.__name__

    def act():
        before = vm.serial.count(line)
        verb(vm)
        wait_for(vm, f"no {line!r} after {name}", lambda: vm.serial.count(line) > before)
    sounded(vm, name, act)


def test_save_session_log(request, board, kernel_image, card, tmp_path, need_mtools):
    path = request.config.getoption("--sfx-preview-log")
    cfg = tmp_path / "PIPOS.CFG"
    cfg.write_text(CFG)
    mtools("mcopy", "-o", "-i", card_target(card), str(cfg), CFG_PATH)
    write_settings(card, tmp_path, ui_sound=3)
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        wait_line(vm, "deitrix: load DEITRIX.SAV ok tab=0 volume=80 sound=3 station=0")
        vm.wait_for(WEEP, timeout=TIMEOUT)
        wait_for(vm, "no hum after the weep", lambda: ("pcm", "HUM_1") in audio(vm))
        time.sleep(GAP_S)
        start = len(vm.serial)
        # The other four modes.
        for i, tab in enumerate(("INV", "DATA", "MAP", "RADIO"), 1):
            to_mode(vm, tab, i)
        time.sleep(GAP_S)
        # A station on and off. The radio blocks the UI sounds while it plays.
        keyed(vm, controls.select, "deitrix: radio station=1")
        time.sleep(STATION_S)
        mark = len(vm.serial)
        controls.select(vm)
        wait_line(vm, "deitrix: radio off")
        wait_for(vm, "no stop after the station", lambda: "op=stop" in vm.serial[mark:])
        time.sleep(GAP_S * 2)
        # Four rows down, the stations 2 to 5.
        for row in range(1, 5):
            keyed(vm, controls.down, f"deitrix: radio row={row}")
        time.sleep(GAP_S)
        # A sub-tab, SELECT and BACK on INV.
        to_mode(vm, "INV", 5)
        keyed(vm, controls.page_next, "deitrix: inv cat=1")
        keyed(vm, controls.select, "deitrix: inv open=")
        keyed(vm, controls.back, "deitrix: inv back")
        time.sleep(GAP_S)
        # A tape launched and left: Quit on its title.
        to_mode(vm, "DATA", 6)
        keyed(vm, controls.page_next, "deitrix: data tapes ")
        mark = len(vm.serial)
        controls.select(vm)
        wait_line(vm, "culvert: title")
        assert "ev=holo_start" in vm.serial[mark:], vm.serial[mark:]
        time.sleep(GAP_S * 2)
        controls.down(vm)
        wait_line(vm, "culvert: menu item=1")
        time.sleep(GAP_S)
        controls.select(vm)
        wait_line(vm, "deitrix: data tape rc=0")
        back = vm.serial.index("deitrix: data tape rc=0", mark)
        wait_for(vm, "no hum after the tape", lambda: ("pcm", "HUM_1") in audio(vm, back))
        hum = vm.serial.index("len=%d " % TABLES["HUM_1"][0], back)
        wait_for(vm, "no part two after the tape",
                 lambda: ("pcm_next", "HUM_2") in audio(vm, hum))
        no_exception(vm)
        log = vm.serial
        got = plays_after(vm, start)
        queued = [a[1] for a in audio(vm, start) if a[0] == "pcm_next"]
    with open(path, "w", encoding="utf-8") as f:
        f.write(log)
    for name, table in (("tuner", TUNER), ("tape start", TAPE_START), ("tape stop", TAPE_STOP),
                        ("the hum's part one", (37500,) + TABLES["HUM_1"])):
        if table not in got:
            pytest.fail("the session played no %s\n%s" % (name, log[start:]))
    # The UI sounds play over the hum: each head, then its rest.
    for name in ("MODE", "TAB", "SCROLL", "SELECT", "HIGHLIGHT"):
        if (37500,) + TABLES[name + "_HEAD"] not in got or name + "_REST" not in queued:
            pytest.fail("the session played no %s over the hum\n%s" % (name.lower(), log[start:]))
