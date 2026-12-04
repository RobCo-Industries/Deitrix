"""The DATA tab in QEMU: NOTES, TAPES, CLOCK and SETTINGS.

DATA logs a "deitrix: data ..." line when a frame shows another view,
just before the present:

    deitrix: data notes sel=<n> top=<n> count=<n>
    deitrix: data note <FILE> top=<n> lines=<n>
    deitrix: data tapes sel=<n> top=<n> count=<n> | <result line>
    deitrix: data clock <HH:MM:SS> <YYYY-MM-DD> <weekday>, or "none"
    deitrix: data setter field=<n> <YYYY-MM-DD HH:MM> | <message>
    deitrix: data settings sel=<n> count=<n>

A launch logs "deitrix: data launch <FILE>" before the call and
"deitrix: data tape rc=<n>" after it. A test takes its screenshot once
two in a row match.
"""

import pathlib
import re
import struct
import subprocess
import time

import pytest

from test_deitrix import boot_rom, golden, rom_running, tabs, wait_ready, wait_tabs
from test_model import card_target, mtools, wait_line
from test_stat import count, key, quiet, settled, wait_count
from pipos_testing import TIMEOUT, minimal_env, no_exception, reseal, screenshot, script
from conftest import serial_line
import controls
import rimg  # RobCo-Core's tools are on sys.path through pipos_testing

ROOT = pathlib.Path(__file__).resolve().parent.parent
TAPES = {"linetest": "LINETEST.HTP", "fault": "FAULT.HTP", "hang": "HANG.HTP"}

NOTES = serial_line(r"deitrix: data notes sel=(\d+) top=(\d+) count=(\d+)")
NOTE = serial_line(r"deitrix: data note (\S+) top=(\d+) lines=(\d+)( cut)?")
TAPES_LINE = serial_line(r"deitrix: data tapes sel=(\d+) top=(\d+) count=(-?\d+) \| (.*?)")
TAPE_RC = serial_line(r"deitrix: data tape rc=(-?\d+)")
SETTINGS = serial_line(r"deitrix: data settings sel=(\d+) count=(\d+)")
AUTORUN = serial_line(r"deitrix: settings autorun=(on|off)")
SAVED = serial_line(r"deitrix: save DEITRIX.SAV ok")
AUDIO_LINE = serial_line(r"deitrix: audio (.*?)")
SHOWN = serial_line(r"deitrix: radio shows (.*?)")
RADIO_KEY = serial_line(r"deitrix: radio (station=\d+|off)")
AUDIO_T = serial_line(r"@RC stage=pipos ev=audio op=(\w+) .*?t_ms=(\d+).*?")
SAMPLE_NOTES = ["GARDEN01.TXT", "RECIPE01.TXT", "SHOP01.TXT", "WALK01.TXT"]


@pytest.fixture
def card(card, need_mtools):
    """The default card without its holotapes: each test adds the test
    tapes it lists, so the TAPES goldens and counts stay fixed."""
    target = card_target(card)
    for name in holo_files(target):
        mtools("mdel", "-i", target, f"::PIPBOY/HOLO/{name}")
    return card


def holo_files(target):
    """The file names in PIPBOY/HOLO on the card image `target`."""
    out = subprocess.run(["mdir", "-b", "-i", target, "::PIPBOY/HOLO"], env=minimal_env(
        MTOOLS_SKIP_CHECK="1"), capture_output=True, text=True)
    return [line.rsplit("/", 1)[-1] for line in out.stdout.split() if line]


def to_data(vm):
    """To DATA with the mode selector."""
    before = count(vm, NOTES)
    n = len(tabs(vm))
    controls.to_tab(vm, "DATA")
    assert wait_tabs(vm, n + 1)[-1] == "DATA", vm.serial
    return wait_count(vm, NOTES, before + 1)[-1]


def test_data_notes(board, kernel_image, card, tmp_path, need_mtools):
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        assert to_data(vm) == ("0", "0", "4")
        golden(settled(vm, tmp_path), "data_notes")
        # UP at the top and Back at the top level do nothing.
        controls.up(vm)
        controls.back(vm)
        quiet(vm, NOTES)
        for i in range(1, 4):
            assert key(vm, controls.down, NOTES) == (str(i), "0", "4")
        controls.down(vm)
        quiet(vm, NOTES)
        assert key(vm, controls.up, NOTES) == ("2", "0", "4")

        # SELECT opens SHOP01; UP and DOWN stay in it.
        name, top, lines, cut = key(vm, controls.select, NOTE)
        assert (name, top, cut) == ("SHOP01.TXT", "0", ""), vm.serial
        golden(settled(vm, tmp_path), "data_note")
        for k in (controls.up, controls.down):
            k(vm)
        quiet(vm, NOTES)
        assert tabs(vm) == ["DATA"], vm.serial
        # LEFT closes the note and pages to SETTINGS; RIGHT shows the
        # list with the same note selected.
        assert key(vm, controls.page_prev, SETTINGS) == ("0", "2"), vm.serial
        assert key(vm, controls.page_next, NOTES) == ("2", "0", "4")
        # RIGHT closes the note and pages to TAPES; LEFT shows the list.
        key(vm, controls.select, NOTE)
        before = count(vm, TAPES_LINE)
        controls.page_next(vm)
        assert wait_count(vm, TAPES_LINE, before + 1)[-1] == ("0", "0", "0", ""), vm.serial
        assert key(vm, controls.page_prev, NOTES) == ("2", "0", "4")
        # So does the long push.
        key(vm, controls.select, NOTE)
        assert key(vm, controls.back, NOTES) == ("2", "0", "4")
        # The mode selector leaves with a note open; the return shows the list.
        key(vm, controls.select, NOTE)
        controls.to_tab(vm, "MAP")
        assert wait_tabs(vm, 2) == ["DATA", "MAP"], vm.serial
        before = count(vm, NOTES)
        controls.to_tab(vm, "DATA")
        assert wait_tabs(vm, 3) == ["DATA", "MAP", "DATA"], vm.serial
        assert wait_count(vm, NOTES, before + 1)[-1] == ("2", "0", "4")
        # LEFT on NOTES wraps to SETTINGS.
        assert key(vm, controls.page_prev, SETTINGS) == ("0", "2"), vm.serial
        assert tabs(vm) == ["DATA", "MAP", "DATA"], vm.serial
        no_exception(vm)


def test_data_no_notes(board, kernel_image, card, tmp_path, need_mtools):
    for name in SAMPLE_NOTES:
        mtools("mdel", "-i", card_target(card), f"::PIPBOY/DATA/NOTES/{name}")
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        assert to_data(vm) == ("0", "0", "0")
        golden(settled(vm, tmp_path), "data_notes_empty")
        controls.select(vm)
        quiet(vm, NOTE)
        no_exception(vm)


@pytest.fixture(scope="session")
def tapes():
    """The test holotapes of tests/tapes/, built with the Pip-OS SDK
    into build/tapes/."""
    out = {}
    for name, image in TAPES.items():
        build = ROOT / "build" / "tapes" / name
        subprocess.run(["make", "-C", str(ROOT / "tests" / "tapes" / name),
                        f"PIPOS_SDK={ROOT / 'external' / 'pip-os' / 'sdk'}", f"BUILD={build}",
                        "CI=1"], check=True, env=minimal_env(), capture_output=True)
        out[name] = build / image
    return out


def add_tapes(card, tapes, names):
    target = card_target(card)
    try:
        mtools("mmd", "-i", target, "::PIPBOY/HOLO")
    except subprocess.CalledProcessError:
        pass  # make sdimage made the folder already
    for name in names:
        mtools("mcopy", "-o", "-i", target, str(tapes[name]), f"::PIPBOY/HOLO/{TAPES[name]}")


def to_tapes(vm):
    to_data(vm)
    before = count(vm, TAPES_LINE)
    controls.page_next(vm)
    return wait_count(vm, TAPES_LINE, before + 1)[-1]


def test_data_no_tapes(board, kernel_image, card, tmp_path, need_mtools):
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        assert to_tapes(vm) == ("0", "0", "0", "")
        golden(settled(vm, tmp_path), "data_tapes_empty")
        controls.select(vm)
        quiet(vm, TAPE_RC)
        no_exception(vm)


def wait_audio_after(vm, at, want):
    """Waits for the first audio marker after offset `at` whose op passes
    `want`. Returns (op, t_ms)."""
    deadline = time.monotonic() + TIMEOUT
    while True:
        for m in AUDIO_T.finditer(vm.serial, at):
            if want(m[1]):
                return m[1], int(m[2])
        assert time.monotonic() < deadline, vm.serial[at:]
        time.sleep(0.05)


def set_hang_ms(card, tmp_path, ms):
    """Adds [watchdog] hang_ms to the card's PIPOS.CFG."""
    target = card_target(card)
    cfg = subprocess.run(["mtype", "-i", target, "::PIPBOY/PIPOS.CFG"], check=True,
                         env=minimal_env(MTOOLS_SKIP_CHECK="1"), capture_output=True).stdout
    assert b"[watchdog]" not in cfg, cfg
    path = tmp_path / "PIPOS.CFG"
    path.write_bytes(cfg + f"\n[watchdog]\nhang_ms = {ms}\n".encode())
    mtools("mcopy", "-o", "-i", target, str(path), "::PIPBOY/PIPOS.CFG")


def test_data_tape_hang(board, kernel_image, card, tmp_path, need_mtools, tapes):
    """HANG spins with no call. With hang_ms at 5000, the shortest the
    kernel takes, the hang rule ends the tape, holo_launch returns -42,
    TAPES shows its line, and the list knob still moves the list."""
    add_tapes(card, tapes, ["hang", "linetest"])
    set_hang_ms(card, tmp_path, 5000)
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        assert "hang_ms=5000" in vm.serial, vm.serial
        sel, top, n, line = to_tapes(vm)
        assert (sel, line) == ("0", ""), vm.serial
        before = count(vm, TAPES_LINE)
        controls.select(vm)
        wait_line(vm, "hangtest: spin now")
        got = wait_count(vm, TAPES_LINE, before + 1)[-1]
        assert got == ("0", top, n, "Tape stopped: it did not answer."), vm.serial
        assert "ev=holo_kill reason=hang" in vm.serial, vm.serial
        assert TAPE_RC.findall(vm.serial)[-1] == "-42", vm.serial
        assert "ev=hang " not in vm.serial, vm.serial
        # Deitrix goes on: a turn of the list knob moves the list.
        assert key(vm, controls.down, TAPES_LINE)[0] == "1", vm.serial
        rom_running(vm)
        no_exception(vm)


def test_data_tapes(board, kernel_image, card, tmp_path, need_mtools, tapes):
    add_tapes(card, tapes, ["linetest", "fault"])
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        # The radio plays first, on RADIO.
        controls.to_tab(vm, "RADIO")
        wait_line(vm, "deitrix: tab=RADIO")
        controls.select(vm)
        wait_line(vm, "deitrix: radio station=1")
        assert to_tapes(vm) == ("0", "0", "2", "")
        golden(settled(vm, tmp_path), "data_tapes")

        # LINETEST runs, draws, and ends with status 42 on SELECT.
        mark = len(vm.serial)
        controls.select(vm)
        wait_line(vm, 'linetest: ready args ""')
        # The ROM stops the radio just before the launch. The kernel
        # prints the stop marker from its audio poll, which can come
        # after holo_start, so the test reads it by time once the tape ends.
        # test_data.c checks that the stop comes before the call.
        start = vm.serial.index("ev=holo_start", mark)
        assert "deitrix: data launch LINETEST.HTP" in vm.serial[mark:start], vm.serial
        assert TAPE_RC.findall(vm.serial) == [], vm.serial
        before = count(vm, TAPES_LINE)
        controls.select(vm)
        assert wait_count(vm, TAPES_LINE, before + 1)[-1] == \
            ("0", "0", "2", "Tape ended, status 42.")
        assert tabs(vm) == ["RADIO", "DATA"], vm.serial
        assert TAPE_RC.findall(vm.serial)[-1] == "42", vm.serial
        # The ROM stops the radio before the launch, and the tape-stop
        # sound plays after the return. The kernel prints audio markers
        # from its poll, so the stop marker can land after holo_exit or
        # after the ROM's rc line. The test reads the kernel's t_ms
        # instead: the stop comes no later than the first other sound
        # after the tape's end. LINETEST plays no sound.
        stop = wait_audio_after(vm, mark, lambda op: op == "stop")
        ended = vm.serial.index("ev=holo_exit", mark)
        after_end = wait_audio_after(vm, ended, lambda op: op != "stop")
        assert stop[1] <= after_end[1], (stop, after_end, vm.serial[mark:])
        golden(settled(vm, tmp_path), "data_tapes_status")
        # The radio did not start again.
        after = vm.serial[vm.serial.index("deitrix: data tape rc=42"):]
        assert "op=seq" not in after, after

        # FAULT is stopped by the kernel; the ROM goes on and redraws.
        assert key(vm, controls.down, TAPES_LINE) == ("1", "0", "2", "")
        before = count(vm, TAPES_LINE)
        controls.select(vm)
        assert wait_count(vm, TAPES_LINE, before + 1)[-1] == \
            ("1", "0", "2", "Tape was stopped by the system.")
        assert "faulttest: fault now" in vm.serial, vm.serial
        assert "ev=holo_kill" in vm.serial, vm.serial
        assert TAPE_RC.findall(vm.serial)[-1] == "-14", vm.serial
        golden(settled(vm, tmp_path), "data_tapes_fault")
        rom_running(vm)

        # The line goes when the selection moves.
        assert key(vm, controls.up, TAPES_LINE) == ("0", "0", "2", "")
        # RADIO shows nothing on air: "Radio off.", not a failure.
        launched = vm.serial.index("deitrix: data launch LINETEST.HTP")
        before = count(vm, SHOWN)
        controls.to_tab(vm, "RADIO")
        assert wait_count(vm, SHOWN, before + 1)[-1] == "Off", vm.serial
        assert "deitrix: radio shows Cannot play" not in vm.serial[launched:], vm.serial
        # The service agrees: SELECT on station 1 starts it again
        # instead of stopping it, and a second SELECT stops it.
        assert key(vm, controls.select, RADIO_KEY) == "station=1", vm.serial
        assert wait_count(vm, SHOWN, before + 2)[-1].startswith("Playing "), vm.serial
        assert key(vm, controls.select, RADIO_KEY) == "off", vm.serial
        assert wait_count(vm, SHOWN, before + 3)[-1] == "Off", vm.serial
        no_exception(vm)


CLOCK = serial_line(r"deitrix: data clock (.*?) \| (.*?)")
SETTER = serial_line(r"deitrix: data setter field=(\d) (\S+ \S+) \| (.*?)")
RTC_DEVICE = ["-device", "ds1338,bus=i2c-bus.1,address=0x68"]
SET_NOTE = "Time set."


def to_clock(vm):
    to_tapes(vm)
    before = count(vm, CLOCK)
    controls.page_next(vm)
    return wait_count(vm, CLOCK, before + 1)[-1]


def test_data_settings(board, kernel_image, card, tmp_path, need_mtools):
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        to_data(vm)
        assert key(vm, controls.page_prev, SETTINGS) == ("0", "2"), vm.serial
        golden(settled(vm, tmp_path), "data_settings")
        # A turn back and the long push do nothing on row 0.
        for k in (controls.up, controls.back):
            k(vm)
        quiet(vm, SETTINGS)
        assert count(vm, AUDIO_LINE) == 0, vm.serial
        # The push opens the audio page, the long push closes it.
        assert key(vm, controls.select, AUDIO_LINE).startswith("open volume="), vm.serial
        assert key(vm, controls.back, AUDIO_LINE) == "closed", vm.serial
        # One step down: Tape autorun. Each push steps it.
        assert key(vm, controls.down, SETTINGS) == ("1", "2"), vm.serial
        for want in ("off", "on", "off"):
            assert key(vm, controls.select, AUTORUN) == want, vm.serial
        # A save from before the pushes may stand in the log: wait for
        # the next one.
        saved = count(vm, SAVED)
        wait_count(vm, SAVED, saved + 1)
        # Forward from SETTINGS is NOTES, back from NOTES is SETTINGS.
        assert key(vm, controls.page_next, NOTES) == ("0", "0", "4")
        assert key(vm, controls.page_prev, SETTINGS) == ("1", "2"), vm.serial
        assert tabs(vm) == ["DATA"], vm.serial
        no_exception(vm)
        assert "deitrix: tape autorun on" in vm.serial, vm.serial
    # The card keeps the setting.
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_line(vm, "deitrix: tape autorun off")
        no_exception(vm)


def test_data_clock_without_rtc(board, kernel_image, card, tmp_path, need_mtools):
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        assert to_clock(vm) == ("none", "")
        golden(settled(vm, tmp_path), "data_clock_none")
        for k in (controls.up, controls.down, controls.back):
            k(vm)
        quiet(vm, SETTER)

        # The setter starts at 2026-01-01 00:00 without a clock.
        assert key(vm, controls.select, SETTER) == ("0", "2026-01-01 00:00", "")
        # The long push on the year cancels.
        assert key(vm, controls.back, CLOCK) == ("none", "")
        # The push goes to the next field, the turn sets it.
        key(vm, controls.select, SETTER)
        assert key(vm, controls.select, SETTER) == ("1", "2026-01-01 00:00", "")
        assert key(vm, controls.more, SETTER) == ("1", "2026-02-01 00:00", "")
        # The wheel closes the setter without storing and pages.
        assert key(vm, controls.page_next, SETTINGS) == ("0", "2"), vm.serial
        assert "data set_time" not in vm.serial, vm.serial
        assert key(vm, controls.page_prev, CLOCK) == ("none", "")

        # A known state for the golden: month active, 2026-02-01 07:00.
        key(vm, controls.select, SETTER)
        key(vm, controls.select, SETTER)
        key(vm, controls.more, SETTER)
        key(vm, controls.select, SETTER)
        key(vm, controls.select, SETTER)
        for _ in range(7):
            key(vm, controls.more, SETTER)
        assert key(vm, controls.back, SETTER) == ("2", "2026-02-01 07:00", "")
        assert key(vm, controls.back, SETTER) == ("1", "2026-02-01 07:00", "")
        golden(settled(vm, tmp_path), "data_setter")
        # Three pushes walk to the minute.
        for field in ("2", "3", "4"):
            assert key(vm, controls.select, SETTER)[0] == field

        # The push on the minute stores it: without a chip the clock
        # runs from there.
        before = count(vm, CLOCK)
        controls.select(vm)
        when, note = wait_count(vm, CLOCK, before + 1)[-1]
        assert "deitrix: data set_time 1769929200 rc=0" in vm.serial, vm.serial
        assert re.fullmatch(r"07:00:0\d 2026-02-01 Sunday", when), when
        assert note == SET_NOTE
        # The page ticks each second.
        later = wait_count(vm, CLOCK, count(vm, CLOCK) + 2)[-1]
        assert later[0] > when, (when, later)
        # The header clock now shows the time too.
        no_exception(vm)


def test_data_clock_with_rtc(board, kernel_image, card, tmp_path, need_mtools):
    with boot_rom(kernel_image, board, sd=card,
                  extra_args=RTC_DEVICE + ["-rtc", "base=2026-11-23T09:30:00"]) as vm:
        wait_ready(vm)
        when, note = to_clock(vm)
        assert re.fullmatch(r"09:30:\d\d 2026-11-23 Monday", when), when
        assert note == ""
        # The setter starts from the clock; one year up, four pushes to
        # the minute, then the push that stores.
        assert key(vm, controls.select, SETTER)[1] in ("2026-11-23 09:30", "2026-11-23 09:31")
        _, start, _ = key(vm, controls.more, SETTER)
        assert start.startswith("2027-11-23 09:3"), start
        for field in ("1", "2", "3", "4"):
            assert key(vm, controls.select, SETTER)[0] == field
        before = count(vm, CLOCK)
        controls.select(vm)
        when, note = wait_count(vm, CLOCK, before + 1)[-1]
        assert note == SET_NOTE
        assert when.startswith(start[11:] + ":0") and when.endswith("2027-11-23 Tuesday"), when
        vm.wait_for(re.compile(r"ev=rtc_set rc=0"), timeout=TIMEOUT)
        # The chip holds the new time.
        reply = script(vm, "rtc")
        line = reply.lines[0]
        assert "rc=0" in line and f"time=2027-11-23T{start[11:]}" in line, reply
        no_exception(vm)


HOLO_START = serial_line(r"[^\n]*\bev=holo_start name=(\S+)[^\n]*?")


def test_data_tapes_failed_save(board, kernel_image, card, tmp_path, need_mtools, tapes):
    """A file named SAVE where the save folder goes makes every save
    write fail. The tab change waits for the autosave, so the first
    SELECT refuses and the second runs the tape."""
    add_tapes(card, tapes, ["fault"])
    blocker = tmp_path / "SAVE"
    blocker.write_bytes(b"not a folder\n")
    mtools("mcopy", "-i", card_target(card), str(blocker), "::PIPBOY/SAVE")
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        assert to_tapes(vm) == ("0", "0", "1", "")
        before = count(vm, TAPES_LINE)
        controls.select(vm)
        assert wait_count(vm, TAPES_LINE, before + 1)[-1] == \
            ("0", "0", "1", "Save failed. Push again runs it.")
        assert "deitrix: save DEITRIX.SAV failed" in vm.serial, vm.serial
        assert HOLO_START.findall(vm.serial) == [], vm.serial
        before = count(vm, TAPES_LINE)
        controls.select(vm)
        assert wait_count(vm, TAPES_LINE, before + 1)[-1] == \
            ("0", "0", "1", "Tape was stopped by the system.")
        assert HOLO_START.findall(vm.serial) == ["FAULT.HTP"], vm.serial
        rom_running(vm)
        no_exception(vm)


LIST_LINE = serial_line(r"deitrix: tapes list n=(-?\d+)((?: \S+)*)")
LAUNCH = serial_line(r"deitrix: data launch (\S+)")
NEWER = "This item needs a newer system."


def with_kind(item, kind):
    """The item with another kind in its header, sealed again."""
    out = bytearray(item)
    struct.pack_into("<I", out, 0x48, kind)
    return reseal(out)


def add_items(card, tmp_path, items):
    """Copies items ({"NAME.HTP": bytes}) to /PIPBOY/HOLO, in that order."""
    target = card_target(card)
    try:
        mtools("mmd", "-i", target, "::PIPBOY/HOLO")
    except subprocess.CalledProcessError:
        pass  # make sdimage made the folder already
    for name, data in items.items():
        path = tmp_path / name
        path.write_bytes(data)
        mtools("mcopy", "-o", "-i", target, str(path), f"::PIPBOY/HOLO/{name}")


def test_data_tape_kinds(board, kernel_image, card, tmp_path, need_mtools, tapes):
    """An item of each kind on the boot card: TAPES names four, hides two,
    plays the audio item and runs the program."""
    add_tapes(card, tapes, ["linetest"])
    add_items(card, tmp_path, {
        "VOICE.HTP": rimg.data_item(b"\x80" * 8000, 3, "VOICE", title="Field recording"),
        "NOTE.HTP": rimg.data_item(b"One line.\n", 4, "NOTE", title="A note"),
        "ASSETS.HTP": rimg.data_item(b"\x5a" * 64, 2, "ASSETS", title="Level data"),
        "TAPE.HTP": rimg.data_item(b"version = 1\n", 5, "TAPE", title="Field journal"),
        "LATER.HTP": with_kind(rimg.data_item(b"\x5a" * 64, 2, "LATER", title="From later"), 9),
    })
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        assert to_tapes(vm) == ("0", "0", "4", "")
        n, files = LIST_LINE.findall(vm.serial)[-1]
        assert (n, files.split()) == \
            ("4", ["LINETEST.HTP", "VOICE.HTP", "NOTE.HTP", "LATER.HTP"]), vm.serial
        golden(settled(vm, tmp_path), "data_tapes_kinds")
        # The audio item plays, and a long push stops it. See
        # tests/test_tape_audio.py.
        assert key(vm, controls.down, TAPES_LINE) == ("1", "0", "4", "")
        assert key(vm, controls.select, TAPES_LINE)[3].startswith("Playing "), vm.serial
        assert key(vm, controls.back, TAPES_LINE) == ("1", "0", "4", "")
        for row in ("2", "3"):
            assert key(vm, controls.down, TAPES_LINE) == (row, "0", "4", "")
            assert key(vm, controls.select, TAPES_LINE) == (row, "0", "4", NEWER)
        quiet(vm, TAPE_RC)
        assert LAUNCH.findall(vm.serial) == [], vm.serial
        assert HOLO_START.findall(vm.serial) == [], vm.serial
        # The program still runs.
        for row in ("2", "1", "0"):
            assert key(vm, controls.up, TAPES_LINE) == (row, "0", "4", "")
        controls.select(vm)
        wait_line(vm, 'linetest: ready args ""')
        before = count(vm, TAPES_LINE)
        controls.select(vm)
        assert wait_count(vm, TAPES_LINE, before + 1)[-1] == \
            ("0", "0", "4", "Tape ended, status 42.")
        rom_running(vm)
        no_exception(vm)

def save_constant(name):
    """A DX_SAVE_* constant from src/services/services.h, in ms or a count."""
    text = (ROOT / "src" / "services" / "services.h").read_text()
    return int(re.search(r"#define " + name + r"\s+(\d+)u?\b", text).group(1))


GAVE_UP = serial_line(r"deitrix: save gave up")
# The first write comes at most DX_SAVE_MAX_MS after the change, then
# DX_SAVE_RETRIES retries DX_SAVE_RETRY_MS apart. The allowance covers
# the writes themselves (20 to 120 ms each in QEMU) and a busy host.
GAVE_UP_ALLOWANCE_S = 10.0
GAVE_UP_S = (save_constant("DX_SAVE_MAX_MS")
             + save_constant("DX_SAVE_RETRIES") * save_constant("DX_SAVE_RETRY_MS")) / 1000 \
    + GAVE_UP_ALLOWANCE_S


def test_data_tapes_save_gave_up(board, kernel_image, card, tmp_path, need_mtools, tapes):
    """After the autosave gave up on the tab change, the change is still
    not on the card: the first SELECT refuses and the second runs it."""
    add_tapes(card, tapes, ["fault"])
    blocker = tmp_path / "SAVE"
    blocker.write_bytes(b"not a folder\n")
    mtools("mcopy", "-i", card_target(card), str(blocker), "::PIPBOY/SAVE")
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        assert to_tapes(vm) == ("0", "0", "1", "")
        deadline = time.monotonic() + GAVE_UP_S
        while count(vm, GAVE_UP) < 1:
            assert time.monotonic() < deadline, vm.serial
            time.sleep(0.1)
        quiet(vm, TAPES_LINE)
        assert count(vm, GAVE_UP) == 1, vm.serial
        before = count(vm, TAPES_LINE)
        controls.select(vm)
        assert wait_count(vm, TAPES_LINE, before + 1)[-1] == \
            ("0", "0", "1", "Save failed. Push again runs it.")
        quiet(vm, TAPES_LINE)
        assert HOLO_START.findall(vm.serial) == [], vm.serial
        before = count(vm, TAPES_LINE)
        controls.select(vm)
        assert wait_count(vm, TAPES_LINE, before + 1)[-1] == \
            ("0", "0", "1", "Tape was stopped by the system.")
        assert HOLO_START.findall(vm.serial) == ["FAULT.HTP"], vm.serial
        rom_running(vm)
        no_exception(vm)


MARK_ON = serial_line(r"deitrix: unsaved mark on")
MARK_OFF = serial_line(r"deitrix: unsaved mark off")
MARK_S = (save_constant("DX_SAVE_MAX_MS") + save_constant("DX_SAVE_QUIET_MS")) / 1000
# The "!" cell left of the clock, x 268 to 275 and the header text row,
# in the screenshot's 2x pixels.
MARK_BOX = (268 * 2, 3 * 2, 276 * 2, 19 * 2)


def mark_pixels(vm, tmp_path):
    """The lit pixels in the mark's cell."""
    cell = screenshot(vm, tmp_path).crop(MARK_BOX)
    return sum(1 for p in cell.getdata() if max(p) > 32)


def test_unsaved_mark_on_a_card_that_cannot_save(board, kernel_image, card, tmp_path,
                                                  need_mtools):
    """A file named SAVE makes every write fail: after a tab change the
    header shows the unsaved mark once DX_SAVE_MAX_MS + DX_SAVE_QUIET_MS
    passed, and not before."""
    blocker = tmp_path / "SAVE"
    blocker.write_bytes(b"not a folder\n")
    mtools("mcopy", "-i", card_target(card), str(blocker), "::PIPBOY/SAVE")
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        to_data(vm)
        changed = time.monotonic()
        assert mark_pixels(vm, tmp_path) == 0
        deadline = changed + MARK_S + GAVE_UP_ALLOWANCE_S
        while count(vm, MARK_ON) < 1:
            assert time.monotonic() < deadline, vm.serial
            time.sleep(0.1)
        assert time.monotonic() - changed >= MARK_S - 0.5, vm.serial
        assert "deitrix: save DEITRIX.SAV failed" in vm.serial, vm.serial
        # The line comes before the frame: wait for the frame to settle.
        time.sleep(0.5)
        assert mark_pixels(vm, tmp_path) > 0
        assert count(vm, MARK_OFF) == 0, vm.serial
        rom_running(vm)
        no_exception(vm)


def test_no_unsaved_mark_on_a_healthy_card(board, kernel_image, card, tmp_path, need_mtools):
    """Changes that reach the card never show the mark: tab changes a
    few seconds apart for longer than the mark's delay."""
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        start = time.monotonic()
        n = 0
        while time.monotonic() - start < MARK_S + 4:
            controls.to_tab(vm, controls.TABS[(n + 1) % len(controls.TABS)])
            n += 1
            wait_tabs(vm, n)
            assert mark_pixels(vm, tmp_path) == 0
            time.sleep(1.5)
        wait_line(vm, "deitrix: save DEITRIX.SAV ok", timeout=20)
        time.sleep(MARK_S - save_constant("DX_SAVE_MAX_MS") / 1000 + 1)
        assert count(vm, MARK_ON) == 0, vm.serial
        assert mark_pixels(vm, tmp_path) == 0
        no_exception(vm)


MODE_LINE = serial_line(r"@RC stage=pipos ev=control what=mode value=(\d+)")
KILL_LINE = serial_line(r"@RC stage=pipos ev=holo_kill reason=mode .*")


def test_tape_ended_by_the_selector_says_so(board, kernel_image, card, need_mtools, tapes):
    """LINETEST reads no mode event. The selector moves and comes back to
    DATA while it runs: Pip-OS ends it, and TAPES names the cause."""
    add_tapes(card, tapes, ["linetest"])
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        assert to_tapes(vm) == ("0", "0", "1", "")
        controls.select(vm)
        wait_line(vm, 'linetest: ready args ""')
        modes = count(vm, MODE_LINE)
        controls.raw_mode(vm, 0)
        controls.raw_mode(vm, 2)
        assert wait_count(vm, MODE_LINE, modes + 2)[-2:] == ["0", "2"], vm.serial
        # The tape waits for an event, so a turn wakes it after the
        # second. The kill can come between two turns, so every look
        # compares with the count from before the first turn.
        kills = count(vm, KILL_LINE)
        killed = False
        for _ in range(40):
            if count(vm, KILL_LINE) > kills:
                killed = True
                break
            controls.down(vm)
            deadline = time.monotonic() + 1.5
            while count(vm, KILL_LINE) == kills and time.monotonic() < deadline:
                time.sleep(0.02)
        killed = killed or count(vm, KILL_LINE) > kills
        assert killed, vm.serial
        assert count(vm, KILL_LINE) == kills + 1, vm.serial
        mark = vm.serial.index("ev=holo_kill reason=mode")
        wait_line(vm, "deitrix: data tape rc=-43")
        ended = vm.serial.index("deitrix: data tape rc=-43")
        lines_after = TAPES_LINE.findall(vm.serial[ended:])
        deadline = time.monotonic() + TIMEOUT
        while not lines_after:
            assert time.monotonic() < deadline, vm.serial[mark:]
            time.sleep(0.05)
            lines_after = TAPES_LINE.findall(vm.serial[ended:])
        assert lines_after[-1][3] == "Tape ended by the mode selector.", vm.serial[mark:]
        script(vm, "state")
        time.sleep(0.3)
        assert "deitrix: tab=" not in vm.serial[ended:], vm.serial[mark:]
        rom_running(vm)
        no_exception(vm)
