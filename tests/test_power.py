"""The power button and standby, end to end on QEMU.

A click of the power button turns the screen off, and Pip-OS does that
itself. The ROM then stops the radio and every sound, writes its saves,
logs "deitrix: power off" and takes no input until the screen comes on.
At the wake it draws the view it left, or the tab of the mode selector,
and logs "deitrix: power on" after that frame is on screen.

A tab change leaves a save pending for about two seconds. Standby writes
what waits, so the silence after "deitrix: power off" is clean: a test
that waits for a line that must not come marks the serial position after
that line.
"""

import re
import time

from pipos_testing import TIMEOUT, no_exception, screenshot
from test_deitrix import boot_rom, golden, wait_ready
from test_inv import key as inv_key
from test_light import BLACK, WHITE, check_colour
from test_radio_tab import key as radio_key
from test_radio_tab import walk
from test_stat import settled
from test_volume import HIDDEN, MASTER, SHOWN, open_volume, wait_after, wait_saves
import controls
import test_volume

DEITRIX = re.compile(r"^deitrix:", re.M)
TAB = re.compile(r"^deitrix: tab=", re.M)
TONE = re.compile(r"^@RC stage=pipos ev=audio op=tone\b", re.M)
PCM = re.compile(r"^@RC stage=pipos ev=audio op=pcm", re.M)
STOP = re.compile(r"^@RC stage=pipos ev=audio op=stop\b", re.M)
HALT = "ev=control what=halt"
INV_SAVED = "deitrix: save INV.SAV ok"
POWER_OFF = "deitrix: power off"
POWER_ON = "deitrix: power on"
# The quiet wait after the last dropped control.
QUIET_S = 1.5


def wait_text(vm, text, at, timeout=TIMEOUT):
    """Waits for `text` after serial offset `at`, returns its end."""
    deadline = time.monotonic() + timeout
    while True:
        i = vm.serial.find(text, at)
        if i >= 0:
            return i + len(text)
        assert time.monotonic() < deadline, f"no {text!r}\n{vm.serial[at:]}"
        time.sleep(0.05)


def screen_button(vm, verb, state, rom_line):
    """Presses a screen button, waits for the kernel's screen line, then
    for the ROM's line after it, if any. Returns the end of the last."""
    at = len(vm.serial)
    verb(vm)
    end = wait_text(vm, f"ev=control what=screen value={state}", at)
    if rom_line:
        end = wait_text(vm, rom_line, end)
    return end


def power_off(vm):
    return screen_button(vm, controls.power, "off", POWER_OFF)


def power_on(vm):
    return screen_button(vm, controls.power, "on", POWER_ON)


def change_count(vm):
    """On INV, opens the knife and counts it to 2."""
    controls.to_tab(vm, "INV")
    inv_key(vm, controls.select, "open=knife")
    inv_key(vm, controls.more, "count=2")


def test_power_off_writes_the_saves(board, kernel_image, card, tmp_path, need_mtools):
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        change_count(vm)
        at = len(vm.serial)
        end = power_off(vm)
        saved = vm.serial.find(INV_SAVED, at)
        assert 0 <= saved < end - len(POWER_OFF), vm.serial[at:]
        check_colour(screenshot(vm, tmp_path), BLACK)
        no_exception(vm)


def test_power_off_stops_the_radio(board, kernel_image, card, need_mtools):
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "RADIO")
        # Station 4 is a recorded track.
        walk(vm, 0, 3)
        radio_key(vm, controls.select, "station=4")
        start = vm.serial.rindex("deitrix: radio station=4")
        wait_text(vm, "op=pcm_next", start)
        at = len(vm.serial)
        power_off(vm)
        # The kernel traces the stop when the voice ends, which can come
        # after the ROM's line.
        deadline = time.monotonic() + TIMEOUT
        while not STOP.search(vm.serial, at):
            assert time.monotonic() < deadline, vm.serial[at:]
            time.sleep(0.05)
        stop = STOP.search(vm.serial, at).end()
        time.sleep(QUIET_S)
        assert not PCM.search(vm.serial, stop), vm.serial[stop:]
        power_on(vm)
        # A push on the station that played starts it again: it was off.
        radio_key(vm, controls.select, "station=4")
        no_exception(vm)


def test_standby_drops_the_controls(board, kernel_image, card, need_mtools):
    """No deitrix line and no tone come for the controls in standby. This
    cannot tell a dropped event from one a screen ignored in silence: the
    host test asleep_drops_every_control guards that."""
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        end = power_off(vm)
        for verb in (controls.down, controls.select, controls.page_next, controls.tune_up):
            verb(vm)
        controls.raw_mode(vm, 3)
        time.sleep(QUIET_S)
        assert not DEITRIX.search(vm.serial, end), vm.serial[end:]
        assert not TONE.search(vm.serial, end), vm.serial[end:]
        no_exception(vm)


def test_wake_shows_the_same_view(board, kernel_image, card, tmp_path, need_mtools):
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "INV")
        inv_key(vm, controls.select, "open=knife")
        golden(settled(vm, tmp_path), "inv_detail")
        at = len(vm.serial)
        power_off(vm)
        power_on(vm)
        golden(settled(vm, tmp_path), "inv_detail")
        assert not TAB.search(vm.serial, at), vm.serial[at:]
        no_exception(vm)


def test_wake_shows_the_selectors_tab(board, kernel_image, card, tmp_path, need_mtools):
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        end = power_off(vm)
        controls.raw_mode(vm, 3)
        power_on(vm)
        tab = vm.serial.find("deitrix: tab=MAP", end)
        assert 0 <= tab < vm.serial.find(POWER_ON, end), vm.serial[end:]
        golden(settled(vm, tmp_path), "map_local")
        no_exception(vm)


def test_wheel_in_standby_is_stored(board, kernel_image, card, need_mtools):
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        end = power_off(vm)
        controls.raw_volume(vm, -2)
        deadline = time.monotonic() + TIMEOUT
        while not MASTER.search(vm.serial, end):
            assert time.monotonic() < deadline, vm.serial[end:]
            time.sleep(0.05)
        level = int(MASTER.search(vm.serial, end)[1])
        wait_saves(vm, end)
        assert not SHOWN.search(vm.serial, end), vm.serial[end:]
        assert "value=on" not in vm.serial[end:], vm.serial[end:]
        power_on(vm)
        assert open_volume(vm) == level, vm.serial
        no_exception(vm)


def test_wake_drops_a_volume_bar_that_ran_out(board, kernel_image, card, need_mtools):
    """The bar shows, standby outlasts its 1.5 s: the first frame after
    the wake has no bar. Its "volume hidden" line comes with that frame,
    before "deitrix: power on", and no volume line comes after."""
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        _, at = test_volume.turn(vm, -1)
        wait_after(vm, SHOWN, at, "no shown line")
        end = power_off(vm)
        # The bar still showed when the screen went off.
        assert not HIDDEN.search(vm.serial, at, end), vm.serial[at:end]
        time.sleep(2)
        on = power_on(vm)
        hidden = HIDDEN.search(vm.serial, end)
        assert hidden and hidden.end() < on, vm.serial[end:]
        time.sleep(QUIET_S)
        assert not SHOWN.search(vm.serial, on), vm.serial[on:]
        assert not HIDDEN.search(vm.serial, on), vm.serial[on:]
        no_exception(vm)


def test_light_in_standby_keeps_it_asleep(board, kernel_image, card, tmp_path, need_mtools):
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        end = power_off(vm)
        screen_button(vm, controls.light, "light", None)
        check_colour(screenshot(vm, tmp_path), WHITE)
        time.sleep(QUIET_S)
        assert not DEITRIX.search(vm.serial, end), vm.serial[end:]
        screen_button(vm, controls.light, "on", POWER_ON)
        no_exception(vm)


def test_a_change_before_a_power_hold_is_saved(board, kernel_image, card, need_mtools):
    """The autosave's quiet time is shorter than the hold, so a change
    made just before the press is on the card before the halt."""
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        change_count(vm)
        at = len(vm.serial)
        controls.raw_power_hold(vm)
        pressed = time.monotonic()
        seen = {}
        deadline = pressed + TIMEOUT + 10
        while HALT not in seen:
            for text in (INV_SAVED, HALT):
                if text not in seen and vm.serial.find(text, at) >= 0:
                    seen[text] = round(time.monotonic() - pressed, 2)
            assert time.monotonic() < deadline, vm.serial[at:]
            time.sleep(0.02)
        halt = vm.serial.find(HALT, at)
        saved = vm.serial.find(INV_SAVED, at)
        assert 0 <= saved < halt, vm.serial[at:]
        print(f"seconds after the press: {seen}")
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "INV")
        inv_key(vm, controls.select, "open=knife")
        inv_key(vm, controls.more, "count=3")
        no_exception(vm)
