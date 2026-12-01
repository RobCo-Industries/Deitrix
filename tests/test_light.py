"""The flashlight button, end to end on QEMU.

Pip-OS paints the light itself and tells the ROM with a screen event.
The ROM drops the list knob, its push, the submenu wheel and the tuner
while the light is on. The mode selector, the volume wheel and the radio
work on, and the ROM keeps drawing to the back buffer, so the right
picture shows the moment the light ends.
"""

import re
import time

from pipos_testing import TIMEOUT, no_exception, screenshot
from test_deitrix import boot_rom, golden, wait_ready
from test_radio_tab import key as radio_key
from test_radio_tab import walk
from test_stat import settled
import controls

AUDIO_OP = re.compile(r"^@RC stage=pipos ev=audio op=(\w+)", re.M)
INV_LINE = re.compile(r"^deitrix: inv ", re.M)
TONE = re.compile(r"^@RC stage=pipos ev=audio op=tone\b", re.M)
# The quiet wait after the last dropped control.
QUIET_S = 1.5
# How long the radio must play on in the light.
RADIO_S = 3

WHITE = (255, 255, 255)
BLACK = (0, 0, 0)


def wait_text(vm, text, at):
    """Waits for `text` after serial offset `at`, returns its end."""
    deadline = time.monotonic() + TIMEOUT
    while True:
        i = vm.serial.find(text, at)
        if i >= 0:
            return i + len(text)
        assert time.monotonic() < deadline, f"no {text!r}\n{vm.serial[at:]}"
        time.sleep(0.05)


def screen_button(vm, verb, state, rom_line):
    """Presses a screen button and waits for the kernel's screen line,
    then for the ROM's line after it, if any."""
    at = len(vm.serial)
    verb(vm)
    end = wait_text(vm, f"ev=control what=screen value={state}", at)
    if rom_line:
        wait_text(vm, rom_line, end)


def light_on(vm):
    screen_button(vm, controls.light, "light", "deitrix: light on")


def light_off(vm):
    screen_button(vm, controls.light, "on", "deitrix: light off")


def all_one_colour(img, rgb):
    """True when every pixel of the screenshot is `rgb`."""
    return img.convert("RGB").getextrema() == tuple((c, c) for c in rgb)


def check_colour(img, rgb):
    assert img.size == (640, 480), img.size
    assert all_one_colour(img, rgb), img.convert("RGB").getextrema()


def test_light_is_white_everywhere(board, kernel_image, card, tmp_path, need_mtools):
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        light_on(vm)
        check_colour(screenshot(vm, tmp_path), WHITE)
        light_off(vm)
        golden(settled(vm, tmp_path), "stat")
        no_exception(vm)


def test_mode_applies_under_the_light(board, kernel_image, card, tmp_path, need_mtools):
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        light_on(vm)
        controls.to_tab(vm, "INV")
        check_colour(screenshot(vm, tmp_path), WHITE)
        light_off(vm)
        golden(settled(vm, tmp_path), "inv")
        no_exception(vm)


def test_light_drops_the_list_controls(board, kernel_image, card, tmp_path, need_mtools):
    """No inv line and no tone come for the list controls in the light.
    This cannot tell a dropped event from one a screen ignored in silence:
    the host test the_light_drops_the_list_controls guards that, since its
    probe sees every event that reaches a screen."""
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "INV")
        light_on(vm)
        at = len(vm.serial)
        for verb in (controls.down, controls.select, controls.page_next, controls.tune_up,
                     controls.back):
            verb(vm)
        time.sleep(QUIET_S)
        assert not INV_LINE.search(vm.serial, at), vm.serial[at:]
        assert not TONE.search(vm.serial, at), vm.serial[at:]
        light_off(vm)
        golden(settled(vm, tmp_path), "inv")
        no_exception(vm)


def test_power_click_ends_the_light(board, kernel_image, card, tmp_path, need_mtools):
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        light_on(vm)
        at = len(vm.serial)
        screen_button(vm, controls.power, "off", "deitrix: light off")
        wait_text(vm, "deitrix: power off", at)
        check_colour(screenshot(vm, tmp_path), BLACK)
        screen_button(vm, controls.power, "on", "deitrix: power on")
        golden(settled(vm, tmp_path), "stat")
        no_exception(vm)


def test_radio_plays_on_in_the_light(board, kernel_image, card, need_mtools):
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "RADIO")
        # Station 4 is a recorded track.
        walk(vm, 0, 3)
        radio_key(vm, controls.select, "station=4")
        start = vm.serial.rindex("deitrix: radio station=4")
        wait_text(vm, "op=pcm_next", start)
        light_on(vm)
        at = len(vm.serial)
        time.sleep(RADIO_S)
        ops = AUDIO_OP.findall(vm.serial, at)
        assert "stop" not in ops and "pcm_end" not in ops, ops
        assert ops.count("pcm_next") >= 2, ops
        no_exception(vm)
