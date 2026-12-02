"""A tape that goes in starts its start item by itself, in QEMU, on the
slot test kernel, `holotest_kernel`.

A tape with one visible item starts it. A tape with several starts the
item its label TAPE.HTP names, or shows the list. A recording plays at
once on any tab. A program runs with the screen on and waits in the
light. A text item starts nothing in this ROM. Nothing starts for a tape
that was in at power-on, for a tape found at the wake, or in standby.

The slot service logs, besides the lines of tests/test_slot.py:

    deitrix: tape in items=<n> label=<none|ok|title> start=<FILE|->
    deitrix: autorun <none|boot|wake|off|text|audio|program> [FILE]
    deitrix: autorun <waits|unsaved|dropped> <FILE>

The power-on test puts a card in the slot before the kernel starts with
the boot record of the test kernel: three little-endian words behind the
last card, the magic, the card number and its blocks.

What this cannot check: a real slot, a real card and its timing, and a
tape in at power-on on a board. Nothing here ran on hardware.
"""

import re
import struct
import time
import zlib

from pipos_testing import no_exception
import rimg  # RobCo-Core's tools are on sys.path through pipos_testing
from conftest import serial_line
from test_data import LAUNCH, NEWER, TAPES_LINE, add_tapes, card, tapes, to_tapes  # noqa: F401
from test_deitrix import boot_rom, golden, rom_running, tabs, wait_ready, wait_tabs
from test_model import wait_line
from test_slot import (BITS, CARD_BASE, CARD_BLOCKS, CARD_STRIDE, holo, insert, loader,
                       slot_card, slot_on, wait_bits, wait_list, wait_notice)
from test_stat import count, quiet, settled, wait_count
from test_tape_audio import ITEM, PCM, sound, wait_for
import controls

AUTORUN = serial_line(r"deitrix: autorun (\w+)(?: (\S+))?")
READY = serial_line(re.escape('linetest: ready args ""'))
LABEL = (b"version = 1\n\n[tape]\nstart = SIDE_A.HTP\n\n[items]\n"
         b"1 = WELCOME.HTP\n2 = SIDE_A.HTP\n3 = SIDE_B.HTP\n")
# kernel/slot_test.c of Pip-OS: PIPOS_TEST_BOOT_ADDR and PIPOS_TEST_BOOT_MAGIC
BOOT_RECORD = CARD_BASE + 4 * CARD_STRIDE
BOOT_MAGIC = 0x544F4F42


def audio(name, title, step):
    """A looping audio item of six seconds at 8000 Hz."""
    return rimg.data_item(sound(48000, step), 3, name, title=title, loop=True)


def tape(tmp_path, n, items):
    """Slot card n with these items ({"NAME.HTP": bytes}), in that order."""
    folder = tmp_path / f"tape{n}"
    folder.mkdir()
    files = {}
    for name, data in items.items():
        files[name] = folder / name
        files[name].write_bytes(data)
    return slot_card(tmp_path, n, files)


def boot_record(tmp_path, n):
    """QEMU loader arguments that put card n in the slot at power-on."""
    path = tmp_path / "bootcard.bin"
    path.write_bytes(struct.pack("<III", BOOT_MAGIC, n, CARD_BLOCKS))
    return ["-device", f"loader,file={path},addr={BOOT_RECORD:#x},force-raw=on"]


def boot(kernel, board, card, cards, extra=None):
    return boot_rom(kernel, board, sd=card, extra_args=loader(cards) + (extra or []))


def wait_autorun(vm, at, why):
    """The first autorun line `why` after offset `at`: (why, file)."""
    def find():
        for m in AUTORUN.finditer(vm.serial, at):
            if m[1] == why:
                return m.groups()
        return None
    return wait_for(vm, find)


def notice_after(vm, at, text):
    """Waits for the notice line `text` after offset `at`."""
    line = serial_line(re.escape(f"deitrix: notice {text}"))
    return wait_for(vm, lambda: line.search(vm.serial, at))


def no_launch(vm, before):
    """No launch line came: one second, then a round trip to the kernel."""
    time.sleep(1)
    quiet(vm, LAUNCH)
    assert count(vm, LAUNCH) == before, vm.serial


def end_linetest(vm, n):
    """Waits for the n-th LINETEST start, then ends it with a push."""
    wait_count(vm, READY, n)
    mark = len(vm.serial)
    controls.select(vm)
    wait_for(vm, lambda: TAPE_RC.search(vm.serial, mark))


TAPE_RC = serial_line(r"deitrix: data tape rc=(-?\d+)")


def test_one_program_starts_on_any_tab(board, holotest_kernel, card, tmp_path, need_mtools,
                                       tapes):
    slot_on(card)
    cards = {0: tape(tmp_path, 0, {"LINETEST.HTP": tapes["linetest"].read_bytes()})}
    with boot(holotest_kernel, board, card, cards) as vm:
        wait_ready(vm)
        n = len(tabs(vm))
        mark = len(vm.serial)
        insert(vm, 0)
        assert wait_bits(vm, 1) == 1
        assert wait_autorun(vm, mark, "program") == ("program", "LINETEST.HTP")
        wait_line(vm, "deitrix: data launch LINETEST.HTP")
        end_linetest(vm, 1)
        wait_notice(vm, "Tape ended, status 42.")
        assert len(tabs(vm)) == n, vm.serial
        holo(vm, "pull")
        wait_bits(vm, 2)
        insert(vm, 0)
        wait_bits(vm, 3)
        end_linetest(vm, 2)
        rom_running(vm)
        no_exception(vm)


def test_one_recording_plays_on_any_tab(board, holotest_kernel, card, tmp_path, need_mtools,
                                        tapes):
    slot_on(card)
    voice = audio("VOICE", "Field recording", 7)
    cards = {0: tape(tmp_path, 0, {"VOICE.HTP": voice})}
    first = sound(48000, 7)[:8000]
    with boot(holotest_kernel, board, card, cards) as vm:
        wait_ready(vm)
        n = len(tabs(vm))
        controls.to_tab(vm, "MAP")
        assert wait_tabs(vm, n + 1)[-1] == "MAP"
        mark = len(vm.serial)
        insert(vm, 0)
        wait_line(vm, "deitrix: item play VOICE.HTP rate=8000 at=0")
        wait_notice(vm, "Playing Field recording")
        pcm = wait_for(vm, lambda: next((m for m in PCM.finditer(vm.serial, mark)
                                         if m[1] == "pcm"), None))
        assert pcm[3] == "8000" and int(pcm[5], 16) == zlib.crc32(first), pcm[0]
        assert "deitrix: data launch" not in vm.serial[mark:], vm.serial[mark:]
        controls.to_tab(vm, "RADIO")
        wait_line(vm, "deitrix: radio shows Playing tape VOICE.HTP")
        at = len(vm.serial)
        wait_for(vm, lambda: len([m for m in PCM.finditer(vm.serial, at)
                                  if m[1] == "pcm_next"]) >= 2 or None)
        mark = len(vm.serial)
        holo(vm, "pull")
        wait_line(vm, "deitrix: item pulled VOICE.HTP")
        mark = len(vm.serial)
        insert(vm, 0)

        def resumed():
            for m in ITEM.finditer(vm.serial, mark):
                if m[1] == "play":
                    return m
            return None
        play = wait_for(vm, resumed)
        assert play[2] == "VOICE.HTP" and int(play[4]) > 0, play[0]
        # A long push on its row of TAPES stops it.
        controls.to_tab(vm, "DATA")
        controls.page_next(vm)
        wait_list(vm, ["VOICE.HTP*"])
        controls.back(vm)
        wait_line(vm, "deitrix: item stop VOICE.HTP")
        rom_running(vm)
        no_exception(vm)


def test_several_items_open_the_list(board, holotest_kernel, card, tmp_path, need_mtools,
                                     tapes):
    add_tapes(card, tapes, ["linetest"])
    slot_on(card)
    cards = {0: tape(tmp_path, 0, {"A.HTP": audio("A", "A", 3),
                                   "B.HTP": audio("B", "B", 5)})}
    with boot(holotest_kernel, board, card, cards) as vm:
        wait_ready(vm)
        to_tapes(vm)
        launches = count(vm, LAUNCH)
        mark = len(vm.serial)
        insert(vm, 0)
        assert wait_autorun(vm, mark, "none") == ("none", None)
        wait_notice(vm, "Tape loaded. 2 items.")
        wait_list(vm, ["A.HTP*", "B.HTP*", "LINETEST.HTP"])
        assert TAPES_LINE.findall(vm.serial)[-1][0] == "0", vm.serial[mark:]
        no_launch(vm, launches)
        assert "deitrix: item play" not in vm.serial[mark:], vm.serial[mark:]
        no_exception(vm)


def test_label_heading_order_and_start(board, holotest_kernel, card, tmp_path, need_mtools,
                                       tapes):
    add_tapes(card, tapes, ["linetest"])
    slot_on(card)
    items = {"SIDE_B.HTP": audio("SIDE_B", "Side B", 3),
             "SIDE_A.HTP": audio("SIDE_A", "Side A", 5),
             "WELCOME.HTP": audio("WELCOME", "Intro", 7)}
    labelled = dict(items)
    labelled["TAPE.HTP"] = rimg.data_item(LABEL, 5, "TAPE", title="Field journal")
    cards = {0: tape(tmp_path, 0, items), 1: tape(tmp_path, 1, labelled)}
    with boot(holotest_kernel, board, card, cards) as vm:
        wait_ready(vm)
        to_tapes(vm)
        mark = len(vm.serial)
        # Without the label: the folder order, and nothing plays. The card
        # tool writes the files in name order, which is not the label's.
        insert(vm, 0)
        wait_list(vm, ["SIDE_A.HTP*", "SIDE_B.HTP*", "WELCOME.HTP*", "LINETEST.HTP"])
        wait_notice(vm, "Tape loaded. 3 items.")
        assert wait_autorun(vm, mark, "none") == ("none", None)
        holo(vm, "pull")
        wait_bits(vm, 2)
        wait_list(vm, ["LINETEST.HTP"])
        assert "deitrix: item play" not in vm.serial[mark:], vm.serial[mark:]
        # With the label: its order, its start item, its title.
        mark = len(vm.serial)
        holo(vm, "insert", "1", str(CARD_BLOCKS))
        wait_line(vm, "deitrix: tape in items=3 label=ok start=SIDE_A.HTP")
        assert wait_autorun(vm, mark, "audio") == ("audio", "SIDE_A.HTP")
        wait_line(vm, "deitrix: item play SIDE_A.HTP rate=8000 at=0")
        wait_list(vm, ["WELCOME.HTP*", "SIDE_A.HTP*", "SIDE_B.HTP*", "LINETEST.HTP"],
                  frame=False)
        wait_for(vm, lambda: next((m for m in TAPES_LINE.finditer(vm.serial, mark)
                                   if m[1] == "1"), None))
        wait_notice(vm, "Playing Side A")
        mark = len(vm.serial)
        controls.back(vm)
        wait_line(vm, "deitrix: item stop SIDE_A.HTP")
        notice_after(vm, mark, "-")
        wait_for(vm, lambda: next((m for m in TAPES_LINE.finditer(vm.serial, mark)
                                   if m[1] == "1" and m[4] == ""), None))
        golden(settled(vm, tmp_path), "data_tapes_label")
        rom_running(vm)
        no_exception(vm)


def test_text_item_needs_a_newer_system(board, holotest_kernel, card, tmp_path, need_mtools,
                                        tapes):
    slot_on(card)
    note = rimg.data_item(b"One line.\n", 4, "NOTE", title="A note")
    cards = {0: tape(tmp_path, 0, {"NOTE.HTP": note})}
    with boot(holotest_kernel, board, card, cards) as vm:
        wait_ready(vm)
        launches = count(vm, LAUNCH)
        mark = len(vm.serial)
        insert(vm, 0)
        assert wait_autorun(vm, mark, "text") == ("text", "NOTE.HTP")
        wait_notice(vm, NEWER)
        no_launch(vm, launches)
        assert "deitrix: item play" not in vm.serial[mark:], vm.serial[mark:]
        no_exception(vm)


def test_tape_in_at_power_on_starts_nothing(board, holotest_kernel, card, tmp_path,
                                            need_mtools, tapes):
    """The card is in at power-on: bits 9, nothing starts, and the label
    is read as for a tape that goes in later."""
    slot_on(card)
    label = b"version = 1\n"
    cards = {0: tape(tmp_path, 0, {
        "LINETEST.HTP": tapes["linetest"].read_bytes(),
        "TAPE.HTP": rimg.data_item(label, 5, "TAPE", title="Line test card")})}
    with boot(holotest_kernel, board, card, cards, boot_record(tmp_path, 0)) as vm:
        wait_ready(vm)
        assert wait_bits(vm, 1) == 9
        wait_line(vm, "deitrix: tape in items=1 label=ok start=LINETEST.HTP")
        assert wait_autorun(vm, 0, "boot") == ("boot", "LINETEST.HTP")
        wait_notice(vm, "Tape loaded. 1 item.")
        no_launch(vm, 0)
        to_tapes(vm)
        wait_list(vm, ["LINETEST.HTP*"])
        holo(vm, "pull")
        wait_bits(vm, 2)
        insert(vm, 0)
        assert wait_bits(vm, 3) == 1
        end_linetest(vm, 1)
        rom_running(vm)
        no_exception(vm)


def test_nothing_starts_in_standby_or_at_the_wake(board, holotest_kernel, card, tmp_path,
                                                  need_mtools, tapes):
    slot_on(card)
    cards = {0: tape(tmp_path, 0, {"LINETEST.HTP": tapes["linetest"].read_bytes()})}
    with boot(holotest_kernel, board, card, cards) as vm:
        wait_ready(vm)
        controls.power(vm)
        wait_line(vm, "deitrix: power off")
        bits = count(vm, BITS)
        insert(vm, 0)
        time.sleep(1)
        assert count(vm, BITS) == bits, vm.serial
        mark = len(vm.serial)
        controls.power(vm)
        wait_line(vm, "deitrix: power on")
        assert wait_bits(vm, bits + 1) == 1
        assert wait_autorun(vm, mark, "wake") == ("wake", "LINETEST.HTP")
        assert vm.serial.index("deitrix: power on", mark) < \
            vm.serial.index("deitrix: autorun wake", mark), vm.serial[mark:]
        wait_notice(vm, "Tape loaded. 1 item.")
        no_launch(vm, 0)
        rom_running(vm)
        no_exception(vm)


def test_program_waits_for_the_screen(board, holotest_kernel, card, tmp_path, need_mtools,
                                      tapes):
    slot_on(card)
    cards = {0: tape(tmp_path, 0, {"LINETEST.HTP": tapes["linetest"].read_bytes()})}
    with boot(holotest_kernel, board, card, cards) as vm:
        wait_ready(vm)
        controls.light(vm)
        wait_line(vm, "deitrix: light on")
        mark = len(vm.serial)
        insert(vm, 0)
        assert wait_autorun(vm, mark, "waits") == ("waits", "LINETEST.HTP")
        no_launch(vm, 0)
        controls.light(vm)
        wait_line(vm, "deitrix: light off")
        end_linetest(vm, 1)
        holo(vm, "pull")
        wait_bits(vm, 2)
        # The light again: the waiting start goes at standby.
        mark = len(vm.serial)
        controls.light(vm)
        wait_count(vm, serial_line(re.escape("deitrix: light on")), 2)
        insert(vm, 0)
        wait_autorun(vm, mark, "waits")
        launches = count(vm, LAUNCH)
        controls.power(vm)
        wait_line(vm, "deitrix: power off")
        assert wait_autorun(vm, mark, "dropped") == ("dropped", "LINETEST.HTP")
        assert vm.serial.index("deitrix: autorun dropped", mark) < \
            vm.serial.index("deitrix: power off", mark), vm.serial[mark:]
        mark = len(vm.serial)
        controls.power(vm)
        wait_line(vm, "deitrix: power on")
        no_launch(vm, launches)
        rom_running(vm)
        no_exception(vm)
