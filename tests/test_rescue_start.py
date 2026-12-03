"""The start with defaults of Pip-OS's rescue screen, on Deitrix's card.

A first boot writes both saves with values far from the defaults: RADIO
as the tab, station 1, and the knife counted to 3 and marked. A boot
with the push of the list knob held from power-on opens the kernel's
rescue screen, and the test chooses "Start with defaults". Deitrix then
reads neither save, logs both as skipped, opens on STAT and shows its
notice. QEMU writes the card back, so a later boot reads what the run
before wrote.
"""

import re
import time

from pipos_testing import TIMEOUT, booted, no_exception, screenshot
import controls
from test_deitrix import boot_rom, golden, wait_ready
from test_inv import change_knife
from test_model import load_lines, select, wait_line

DEFAULTS_LINES = [
    re.compile(r"deitrix: load DEITRIX\.SAV skipped: defaults tab=0 volume=\d+ sound=1 station=0"),
    re.compile(r"deitrix: load INV\.SAV skipped: defaults"),
]
SAVED_LINES = [
    re.compile(r"deitrix: load DEITRIX\.SAV ok tab=4 volume=\d+ sound=1 station=1"),
    re.compile(r"deitrix: load INV\.SAV ok records=14"),
]


def loaded(vm, want):
    lines = load_lines(vm)
    for pattern in want:
        assert any(pattern.fullmatch(line) for line in lines), vm.serial


def write_saves(kernel_image, board, card):
    """Both saves on the card, far from the defaults."""
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "INV")
        change_knife(vm)
        wait_line(vm, "deitrix: save INV.SAV ok", timeout=20)
        controls.to_tab(vm, "RADIO")
        select(vm, "deitrix: radio station=1")
        at = vm.serial.rfind("deitrix: radio station=1")
        wait_saved(vm, at)
        no_exception(vm)


def wait_saved(vm, at):
    """Waits for a DEITRIX.SAV save logged after offset `at`."""
    deadline = time.monotonic() + TIMEOUT
    while "deitrix: save DEITRIX.SAV ok" not in vm.serial[at:]:
        assert time.monotonic() < deadline, vm.serial[at:]
        time.sleep(0.05)


def test_start_with_defaults(board, kernel_image, card, tmp_path, need_mtools):
    write_saves(kernel_image, board, card)
    with booted(kernel_image, board, sd=card, wait=None, **controls.RESCUE_ARGS) as vm:
        vm.wait_for("ev=rescue why=control", timeout=TIMEOUT, line=True)
        controls.raw_rescue_choose(vm, board, controls.RESCUE_DEFAULTS)
        vm.wait_for("ev=jump", timeout=TIMEOUT, line=True)
        wait_ready(vm)
        loaded(vm, DEFAULTS_LINES)
        assert controls.START_LINE.findall(vm.serial) == [("STAT", "absent")], vm.serial
        assert "deitrix: start defaults" in vm.serial, vm.serial
        # STAT with the notice in the footer.
        golden(screenshot(vm, tmp_path), "stat_start_defaults")
        # Nothing was written because of the flag.
        assert "deitrix: save " not in vm.serial, vm.serial

        # One change by the user: the save replaces the file as always.
        controls.to_tab(vm, "RADIO")
        wait_line(vm, "deitrix: tab=RADIO")
        controls.down(vm)
        select(vm, "deitrix: radio station=2")
        wait_saved(vm, vm.serial.rfind("deitrix: radio station=2"))
        no_exception(vm)

    # The next normal start reads the new DEITRIX.SAV and the old INV.SAV.
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        loaded(vm, [
            re.compile(r"deitrix: load DEITRIX\.SAV ok tab=4 volume=\d+ sound=1 station=2"),
            SAVED_LINES[1],
        ])
        assert "deitrix: start defaults" not in vm.serial, vm.serial
        no_exception(vm)


def test_normal_start_reads_the_saves(board, kernel_image, card, need_mtools):
    write_saves(kernel_image, board, card)
    with booted(kernel_image, board, sd=card, wait=None, **controls.RESCUE_ARGS) as vm:
        vm.wait_for("ev=rescue why=control", timeout=TIMEOUT, line=True)
        controls.raw_rescue_choose(vm, board, controls.RESCUE_START)
        vm.wait_for("ev=jump", timeout=TIMEOUT, line=True)
        wait_ready(vm)
        loaded(vm, SAVED_LINES)
        assert controls.START_LINE.findall(vm.serial) == [("RADIO", "absent")], vm.serial
        assert "deitrix: start defaults" not in vm.serial, vm.serial
        no_exception(vm)
