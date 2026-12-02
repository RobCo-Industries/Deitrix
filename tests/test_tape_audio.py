"""Audio items of a tape in QEMU: TAPES plays, pauses, resumes and stops
them, and RADIO says when one plays.

An audio item is a NAME.HTP file of the audio kind. The test items come
from rimg.data_item() with a made-up byte pattern as their sound. The
voice service logs six lines for an item:

    deitrix: item play <FILE> rate=<rate> at=<place>
    deitrix: item pause <FILE> at=<place>
    deitrix: item stop <FILE>
    deitrix: item end <FILE>
    deitrix: item pulled <FILE>
    deitrix: item unreadable <FILE>

The place is a payload offset in bytes. QEMU has no sound device: the
tests read the kernel's audio trace, which is flushed late. So a test
looks for the lines it wants after a mark and waits for them, and it
compares the trace's own t_ms, never wall time. Nothing here ran on a
board, and nobody heard it.
"""

import re
import time
import zlib

from pipos_testing import TIMEOUT, no_exception
import rimg  # RobCo-Core's tools are on sys.path through pipos_testing
from conftest import serial_line
from test_data import NEWER, TAPES_LINE, add_items, add_tapes, card, tapes, to_tapes  # noqa: F401
from test_data import with_kind
from test_deitrix import boot_rom, golden, rom_running, wait_ready
from test_model import wait_line
from test_slot import OUT, autorun_off, holo, insert, slot_card, slot_on, wait_list, wait_notice
from test_slot import boot as slot_boot
from test_sound_kinds import STOCK, fields
from test_stat import settled
import controls
import test_radio_tab

ITEM = serial_line(r"deitrix: item (play|pause|stop|end|pulled|unreadable) (\S+)"
                   r"(?: rate=(\d+))?(?: at=(\d+))?")
PCM = serial_line(r"@RC stage=pipos ev=audio op=(pcm|pcm_next) (?:rate=(\d+) )?len=(\d+)"
                  r"(?: vol=(\d+))?(?: gain=\d+)? crc=([0-9a-f]{8})(?: t_ms=(\d+))?.*?")
STOP = serial_line(r"@RC stage=pipos ev=audio op=stop.*?t_ms=(\d+).*?")
TONE = serial_line(r"@RC stage=pipos ev=audio op=tone.*?")


def sound(n, step):
    """n bytes of a made-up sound. No two seconds hold the same bytes."""
    return bytes((i * step + i // 300) & 0xFF for i in range(n))


VOICE = sound(8000 * 6, 7)        # six seconds at 8000 Hz
MUSIC = sound(37500 * 4, 11)      # four seconds at 37500 Hz


def voice_item(loop=False):
    return rimg.data_item(VOICE, 3, "VOICE", title="Field recording", loop=loop)


def music_item():
    return rimg.data_item(MUSIC, 3, "MUSIC", title="Dance band", rate=37500, loop=True)


def crc(data):
    return f"{zlib.crc32(data) & 0xFFFFFFFF:08x}"


def wait_for(vm, find):
    """Calls find() until it returns something else than None."""
    deadline = time.monotonic() + TIMEOUT
    while True:
        got = find()
        if got is not None:
            return got
        assert time.monotonic() < deadline, vm.serial
        time.sleep(0.05)


def wait_item(vm, at, what):
    """The first item line `what` after offset `at`."""
    def find():
        for m in ITEM.finditer(vm.serial, at):
            if m[1] == what:
                return m
        return None
    return wait_for(vm, find)


def wait_pcm(vm, at, op, n=1):
    """The first n trace lines of `op` after offset `at`."""
    def find():
        got = [m for m in PCM.finditer(vm.serial, at) if m[1] == op]
        return got[:n] if len(got) >= n else None
    return wait_for(vm, find)


def wait_stop(vm, at):
    """The first op=stop line after offset `at`."""
    return wait_for(vm, lambda: STOP.search(vm.serial, at))


def wait_frame(vm, at, want):
    """The first TAPES frame line after offset `at` whose line passes want."""
    def find():
        for m in TAPES_LINE.finditer(vm.serial, at):
            if want(m[4]):
                return m
        return None
    return wait_for(vm, find)


def tapes_key(vm, verb, sel, line=None):
    """Taps a key on TAPES and returns the first frame after it that shows
    selection `sel`, and `line` when given. While an item plays, TAPES
    logs a frame once a second: the frame after the key can be one of
    those, with the old selection or line, so the test waits for the
    key's effect, not for one more frame."""
    mark = len(vm.serial)
    verb(vm)

    def find():
        for m in TAPES_LINE.finditer(vm.serial, mark):
            if m[1] == str(sel) and (line is None or m[4] == line):
                return m.groups()
        return None
    return wait_for(vm, find)


def pcm_after(vm, t_ms):
    """The pcm and pcm_next lines whose t_ms is above t_ms."""
    return [m.group(0) for m in PCM.finditer(vm.serial)
            if m[6] is not None and int(m[6]) > t_ms]


def test_item_plays_pauses_resumes_and_stops(board, kernel_image, card, tmp_path, need_mtools):
    add_items(card, tmp_path, {"VOICE.HTP": voice_item()})
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        assert to_tapes(vm) == ("0", "0", "1", "")
        mark = len(vm.serial)
        controls.select(vm)
        play = wait_item(vm, mark, "play")
        assert play.group(2, 3, 4) == ("VOICE.HTP", "8000", "0"), vm.serial
        first = wait_pcm(vm, play.end(), "pcm")[0]
        assert (first[2], first[3], first[5]) == ("8000", "8000", crc(VOICE[:8000])), first[0]
        assert first[4] == fields("recordings", STOCK)[0], first[0]
        wait_frame(vm, mark, lambda line: re.fullmatch(r"Playing 00:0[1-6] of 00:06", line))
        # A push pauses: the sound stops and the place is kept.
        mark = len(vm.serial)
        controls.select(vm)
        pause = wait_item(vm, mark, "pause")
        p = int(pause[4])
        assert p >= 8000, pause[0]
        stop = wait_stop(vm, mark)
        wait_frame(vm, mark, lambda line: line == f"Paused 00:0{p // 8000}")
        time.sleep(1.5)
        assert pcm_after(vm, int(stop[1])) == [], vm.serial[mark:]
        # A push resumes at the place.
        mark = len(vm.serial)
        controls.select(vm)
        play = wait_item(vm, mark, "play")
        assert play[4] == str(p), play[0]
        first = wait_pcm(vm, play.end(), "pcm")[0]
        assert first[5] == crc(VOICE[p:p + 8000]), (p, first[0])
        # A long push stops: the line goes, and the next push starts over.
        mark = len(vm.serial)
        controls.back(vm)
        assert wait_item(vm, mark, "stop")[2] == "VOICE.HTP"
        wait_frame(vm, mark, lambda line: line == "")
        mark = len(vm.serial)
        controls.select(vm)
        assert wait_item(vm, mark, "play")[4] == "0"
        # It plays out: the end, and an empty line.
        end = wait_item(vm, mark, "end")
        assert end[2] == "VOICE.HTP", end[0]
        wait_frame(vm, end.start(), lambda line: line == "")
        rom_running(vm)
        no_exception(vm)


def test_item_at_37500_loops(board, kernel_image, card, tmp_path, need_mtools):
    add_items(card, tmp_path, {"MUSIC.HTP": music_item()})
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        assert to_tapes(vm) == ("0", "0", "1", "")
        mark = len(vm.serial)
        controls.select(vm)
        play = wait_item(vm, mark, "play")
        assert play.group(2, 3, 4) == ("MUSIC.HTP", "37500", "0"), vm.serial
        first = wait_pcm(vm, play.end(), "pcm")[0]
        assert (first[2], first[3], first[5]) == ("37500", "37500", crc(MUSIC[:37500])), \
            first[0]
        nexts = wait_pcm(vm, first.end(), "pcm_next", 6)
        for k, m in enumerate(nexts):
            s = (k + 1) % 4
            assert (m[3], m[5]) == ("37500", crc(MUSIC[s * 37500:(s + 1) * 37500])), \
                (k, m[0])
        assert "op=pcm_end" not in vm.serial[play.end():], vm.serial[play.end():]
        assert "deitrix: radio underrun" not in vm.serial, vm.serial
        # A long push stops it, and a turn then plays a UI tone.
        mark = len(vm.serial)
        controls.back(vm)
        wait_item(vm, mark, "stop")
        mark = len(vm.serial)
        controls.down(vm)
        wait_for(vm, lambda: TONE.search(vm.serial, mark))
        rom_running(vm)
        no_exception(vm)


def test_item_meets_the_radio(board, kernel_image, card, tmp_path, need_mtools):
    add_items(card, tmp_path, {"MUSIC.HTP": music_item()})
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        assert to_tapes(vm) == ("0", "0", "1", "")
        mark = len(vm.serial)
        controls.select(vm)
        wait_item(vm, mark, "play")
        controls.to_tab(vm, "RADIO")
        wait_line(vm, "deitrix: radio shows Playing tape MUSIC.HTP")
        test_radio_tab.shot(vm, tmp_path, "radio_tape")
        # A push on station 1 pauses the item and starts the station.
        mark = len(vm.serial)
        test_radio_tab.key(vm, controls.select, "station=1")
        pause = wait_item(vm, mark, "pause")
        assert pause[2] == "MUSIC.HTP", pause[0]
        wait_line(vm, "deitrix: radio shows Playing Morning")
        # Back on TAPES the line is empty: the item is not current.
        mark = len(vm.serial)
        controls.to_tab(vm, "DATA")
        assert wait_frame(vm, mark, lambda line: True).groups() == ("0", "0", "1", "")
        mark = len(vm.serial)
        controls.select(vm)
        play = wait_item(vm, mark, "play")
        assert play.group(2, 3, 4) == ("MUSIC.HTP", "37500", pause[4]), (pause[0], play[0])
        shown = "deitrix: radio shows Playing tape MUSIC.HTP"
        before = vm.serial.count(shown)
        controls.to_tab(vm, "RADIO")
        wait_for(vm, lambda: True if vm.serial.count(shown) > before else None)
        rom_running(vm)
        no_exception(vm)


def test_item_standby_and_launch(board, kernel_image, card, tmp_path, need_mtools, tapes):
    add_items(card, tmp_path, {"VOICE.HTP": voice_item()})
    add_tapes(card, tapes, ["linetest"])
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        assert to_tapes(vm) == ("0", "0", "2", "")
        mark = len(vm.serial)
        controls.select(vm)
        wait_item(vm, mark, "play")
        wait_frame(vm, mark, lambda line: line.startswith("Playing 00:01"))
        # Standby pauses the item before the power off line.
        mark = len(vm.serial)
        controls.power(vm)
        wait_line(vm, "deitrix: power off")
        pause = wait_item(vm, mark, "pause")
        assert pause.start() < vm.serial.index("deitrix: power off", mark), vm.serial[mark:]
        p = int(pause[4])
        # The wake starts no sound and shows the pause.
        mark = len(vm.serial)
        controls.power(vm)
        wait_line(vm, "deitrix: power on")
        wait_frame(vm, mark, lambda line: line.startswith("Paused "))
        time.sleep(1.0)
        assert list(PCM.finditer(vm.serial, mark)) == [], vm.serial[mark:]
        mark = len(vm.serial)
        controls.select(vm)
        assert wait_item(vm, mark, "play")[4] == str(p)
        wait_pcm(vm, mark, "pcm")
        # A program launch pauses it, and it stays paused after.
        assert tapes_key(vm, controls.down, 1)[:3] == ("1", "0", "2")
        mark = len(vm.serial)
        controls.select(vm)
        pause = wait_item(vm, mark, "pause")
        wait_line(vm, 'linetest: ready args ""')
        assert pause.start() < vm.serial.index("linetest: ready", mark), vm.serial[mark:]
        p = int(pause[4])
        assert tapes_key(vm, controls.select, 1, "Tape ended, status 42.") == \
            ("1", "0", "2", "Tape ended, status 42.")
        mark = len(vm.serial)
        controls.up(vm)
        wait_frame(vm, mark, lambda line: line == f"Paused 00:0{p // 8000}")
        mark = len(vm.serial)
        controls.select(vm)
        assert wait_item(vm, mark, "play")[4] == str(p)
        rom_running(vm)
        no_exception(vm)




def test_item_pulled_while_it_plays(board, holotest_kernel, card, tmp_path, need_mtools, tapes):
    add_tapes(card, tapes, ["linetest"])
    slot_on(card)
    autorun_off(card, tmp_path)
    item = tmp_path / "VOICE.HTP"
    item.write_bytes(voice_item(loop=True))
    cards = {0: slot_card(tmp_path, 0, {"VOICE.HTP": item})}
    with slot_boot(holotest_kernel, board, card, cards) as vm:
        wait_ready(vm)
        assert to_tapes(vm) == ("0", "0", "1", "")
        insert(vm, 0)
        wait_list(vm, ["VOICE.HTP*", "LINETEST.HTP"])
        # The tape went in: the selection is on its item already.
        mark = len(vm.serial)
        controls.select(vm)
        play = wait_item(vm, mark, "play")
        assert play[2] == "VOICE.HTP", play[0]
        wait_pcm(vm, play.end(), "pcm_next", 2)
        mark = len(vm.serial)
        reply = holo(vm, "pull")
        pulled_ms = int(re.search(r"t_ms=(\d+)", " ".join(reply.lines))[1])
        assert wait_item(vm, mark, "pulled")[2] == "VOICE.HTP"
        stop_ms = int(wait_stop(vm, mark)[1])
        print(f"pull t_ms={pulled_ms} stop t_ms={stop_ms} distance={stop_ms - pulled_ms}")
        assert 0 <= stop_ms - pulled_ms <= 1000, (pulled_ms, stop_ms)
        wait_frame(vm, mark, lambda line: line == "Tape pulled while playing.")
        assert TAPES_LINE.findall(vm.serial)[-1][2] == "1", vm.serial[mark:]
        wait_list(vm, ["LINETEST.HTP"])
        wait_notice(vm, OUT)
        time.sleep(1.0)
        assert pcm_after(vm, stop_ms) == [], vm.serial[mark:]
        # The same card again: the item resumes inside its payload.
        mark = len(vm.serial)
        insert(vm, 0)
        listing = serial_line(re.escape("deitrix: tapes list n=2 VOICE.HTP* LINETEST.HTP"))
        found = wait_for(vm, lambda: listing.search(vm.serial, mark))
        assert wait_for(vm, lambda: TAPES_LINE.search(vm.serial, found.end()))[1] == "0"
        mark = len(vm.serial)
        controls.select(vm)
        play = wait_item(vm, mark, "play")
        assert play[3] == "8000" and int(play[4]) > 0, play[0]
        rom_running(vm)
        no_exception(vm)


def test_playing_shows_on_another_row(board, kernel_image, card, tmp_path, need_mtools, tapes):
    add_tapes(card, tapes, ["linetest"])
    add_items(card, tmp_path, {
        "MUSIC.HTP": music_item(),
        "NOTE.HTP": rimg.data_item(b"One line.\n", 4, "NOTE", title="A note"),
        "ASSETS.HTP": rimg.data_item(b"\x5a" * 64, 2, "ASSETS", title="Level data"),
        "TAPE.HTP": rimg.data_item(b"version = 1\n", 5, "TAPE", title="Field journal"),
        "LATER.HTP": with_kind(rimg.data_item(b"\x5a" * 64, 2, "LATER", title="From later"), 9),
    })
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        assert to_tapes(vm) == ("0", "0", "4", "")
        assert tapes_key(vm, controls.down, 1)[0] == "1"
        mark = len(vm.serial)
        controls.select(vm)
        wait_item(vm, mark, "play")
        assert tapes_key(vm, controls.down, 2)[0] == "2"
        assert tapes_key(vm, controls.down, 3)[0] == "3"
        assert tapes_key(vm, controls.select, 3, NEWER) == ("3", "0", "4", NEWER)
        golden(settled(vm, tmp_path), "data_tapes_playing")
        assert tapes_key(vm, controls.up, 2)[0] == "2"
        assert tapes_key(vm, controls.up, 1)[0] == "1"
        mark = len(vm.serial)
        controls.back(vm)
        wait_item(vm, mark, "stop")
        rom_running(vm)
        no_exception(vm)
