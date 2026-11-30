"""Deitrix on Pip-OS in QEMU: the first screen, tab navigation and the clock.

Each test boots the card from make sdimage. The screen goldens in
tests/golden/ are QEMU screenshots, 640x480, the same on every board.
DEITRIX_UPDATE_GOLDEN=1 writes them again, through check_golden of
Pip-OS's pipos_testing.

Without an RTC device Pip-OS has no clock, so the header shows --:--
and the goldens of the first two tests do not depend on the time. The
clock tests add QEMU's ds1338 RTC with a fixed start time.
"""

import pathlib
import time

from pipos_testing import TIMEOUT, booted, check_golden, no_exception, one, screenshot, script
from conftest import serial_line
import controls

GOLDEN_DIR = pathlib.Path(__file__).resolve().parent / "golden"
TAB_LINE = serial_line(r"deitrix: tab=(\w+)")
READY_LINE = serial_line(r"deitrix: ready")
RTC_DEVICE = ["-device", "ds1338,bus=i2c-bus.1,address=0x68"]


def boot_rom(image, board, sd, extra_args=None, qtest=False, pre_start=None):
    """Boots Pip-OS with the script channel. The ROM never exits, so the
    kernel prints ev=jump but never ev=ready: wait for jump, then for
    deitrix: ready with wait_ready. qtest and pre_start go to booted()."""
    return booted(image, board, sd=sd, wait="jump", extra_args=extra_args, qtest=qtest,
                  pre_start=pre_start)


def golden(img, name):
    check_golden(img, GOLDEN_DIR / f"{name}.png", update_var="DEITRIX_UPDATE_GOLDEN")


def tabs(vm):
    return TAB_LINE.findall(vm.serial)


def wait_tabs(vm, count):
    """Waits until the ROM has logged `count` tab changes, returns them all."""
    deadline = time.monotonic() + TIMEOUT
    while len(tabs(vm)) < count:
        assert time.monotonic() < deadline, f"wanted {count} tab lines\n{vm.serial}"
        time.sleep(0.05)
    return tabs(vm)


def wait_ready(vm):
    vm.wait_for(READY_LINE, timeout=TIMEOUT)
    assert len(READY_LINE.findall(vm.serial)) == 1, vm.serial


def rom_running(vm):
    reply = script(vm, "state")
    assert "rom=1" in reply.lines[0].split(), reply


def test_first_screen(board, kernel_image, card, tmp_path, need_mtools):
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        assert tabs(vm) == [], vm.serial
        assert controls.START_LINE.findall(vm.serial) == [("STAT", "absent")], vm.serial
        assert vm.serial.index("deitrix: start ") < vm.serial.index("deitrix: ready"), vm.serial
        golden(screenshot(vm, tmp_path), "stat")
        rom_running(vm)
        no_exception(vm)


def boot_on_selector(image, board, sd, position):
    """Boots with the control expander, its selector on `position` before
    the guest starts."""
    return boot_rom(image, board, sd, extra_args=controls.SELECTOR_ARGS, qtest=True,
                    pre_start=lambda q: controls.raw_selector(q, position))


def test_start_on_the_selector_tab(board, kernel_image, card, need_mtools):
    """On a device with the expander, Deitrix opens on the selector's tab."""
    with boot_on_selector(kernel_image, board, card, 3) as vm:
        wait_ready(vm)
        marker = one(vm, "input")
        assert (marker["expander"], marker["mode"]) == ("ok", "3"), vm.serial
        assert controls.START_LINE.findall(vm.serial) == [("MAP", "3")], vm.serial
        assert vm.serial.index("deitrix: start ") < vm.serial.index("deitrix: ready"), vm.serial
        assert tabs(vm) == [], vm.serial
        controls.raw_selector(vm, 1)
        assert wait_tabs(vm, 1) == ["INV"], vm.serial
        rom_running(vm)
        no_exception(vm)


def test_start_with_the_selector_between_positions(board, kernel_image, card, need_mtools):
    """With the selector between two positions, Deitrix opens the saved tab."""
    with boot_on_selector(kernel_image, board, card, None) as vm:
        wait_ready(vm)
        marker = one(vm, "input")
        assert (marker["expander"], marker["mode"]) == ("ok", "none"), vm.serial
        assert controls.START_LINE.findall(vm.serial) == [("STAT", "none")], vm.serial
        controls.raw_selector(vm, 2)
        assert wait_tabs(vm, 1) == ["DATA"], vm.serial
        rom_running(vm)
        no_exception(vm)


# (position of the mode selector, the tab it shows). From STAT: each
# way, a jump from one end to the other and back, and every tab.
STEPS = [
    (1, "INV"),
    (2, "DATA"),
    (1, "INV"),
    (4, "RADIO"),
    (0, "STAT"),
    (3, "MAP"),
    (0, "STAT"),
    (4, "RADIO"),
]

MODE_LINE = serial_line(r"@RC stage=pipos ev=control what=mode value=\d+")


def test_navigation(board, kernel_image, card, tmp_path, need_mtools):
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.raw_mode(vm, STEPS[0][0])
        assert wait_tabs(vm, 1) == ["INV"], vm.serial
        golden(screenshot(vm, tmp_path), "inv")
        for i, (position, _) in enumerate(STEPS[1:], start=2):
            controls.raw_mode(vm, position)
            wait_tabs(vm, i)
        assert tabs(vm) == [tab for _, tab in STEPS], vm.serial
        # Inputs that do not move the tab, on RADIO: the page, the list
        # knob, the position shown again, a position past the last and a
        # long turn. No new line, and the ROM still runs.
        for action in (controls.page_prev, controls.up, controls.down,
                       lambda vm: controls.raw_mode(vm, 4), lambda vm: controls.raw_mode(vm, 7),
                       lambda vm: controls.raw_turn(vm, 5)):
            action(vm)
        rom_running(vm)
        assert tabs(vm) == [tab for _, tab in STEPS], vm.serial
        # The kernel sent one mode event per step: the position sent
        # again made none.
        assert len(MODE_LINE.findall(vm.serial)) == len(STEPS), vm.serial
        controls.raw_mode(vm, 2)
        assert wait_tabs(vm, len(STEPS) + 1) == [tab for _, tab in STEPS] + ["DATA"], vm.serial
        no_exception(vm)


def header_clock(img):
    """The clock area of the header, x 272 to 315 and y 0 to 20 on the 320x240 screen."""
    return img.crop((544, 0, 632, 42))


def test_clock_shown(board, kernel_image, card, tmp_path, need_mtools):
    # 09:47:00 at QEMU start: the ROM is up long before 09:48.
    with boot_rom(kernel_image, board, sd=card,
                extra_args=RTC_DEVICE + ["-rtc", "base=2077-10-23T09:47:00"]) as vm:
        wait_ready(vm)
        golden(header_clock(screenshot(vm, tmp_path)), "clock_0947")
        no_exception(vm)


def test_clock_minute_change(board, kernel_image, card, tmp_path, need_mtools):
    """The time redraws when the minute changes.

    The ROM sleeps until the next whole minute by the clock's seconds, so
    it redraws at most about 1 s after the change. The test allows
    10 s, for a loaded host, then the wait for the screenshot.
    """
    start = time.monotonic()
    with boot_rom(kernel_image, board, sd=card,
                extra_args=RTC_DEVICE + ["-rtc", "base=2077-10-23T09:47:30"]) as vm:
        wait_ready(vm)
        ready_at = time.monotonic() - start
        first = header_clock(screenshot(vm, tmp_path))
        assert ready_at < 30, f"ready after {ready_at:.1f} s, past 09:48: rerun alone"
        golden(first, "clock_0947")
        # QEMU's RTC started before the timer above, so 09:48 comes
        # at most 30 s after `start`.
        deadline = start + 30 + 10
        while True:
            img = header_clock(screenshot(vm, tmp_path))
            if img.tobytes() != first.tobytes():
                break
            assert time.monotonic() < deadline, "the clock did not move to 09:48"
            time.sleep(0.2)
        golden(img, "clock_0948")
        no_exception(vm)
