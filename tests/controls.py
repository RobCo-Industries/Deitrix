"""Every input a QEMU test sends to the ROM.

A test says what it does to the device: go to a tab, move down, select.
This module turns that into the script-channel commands of the kernel,
so it is the one file to change when the way to send an input changes.

Use it as `import controls`, never `from controls import select`.

The `raw_` verbs are for a test whose subject is the control itself: a
turn of several detents, a turn of the volume wheel, a position of the
mode selector sent as it is, a byte typed on the serial console.

SELECTOR_ARGS and raw_selector() drive the mode selector of QEMU's
control expander model. A test that boots with qtest=True and these
arguments can set a position before the ROM reads it.
"""

import time

from pipos_testing import (TIMEOUT, click, light as _light, long_push, mode, power as _power, script,
                           turn, volume, wait_markers)
from conftest import serial_line
from harness.pigpio import PiGpio
from harness.pigpiox import PiGpiox, device_args

TABS = ("STAT", "INV", "DATA", "MAP", "RADIO")

TAB_LINE = serial_line(r"deitrix: tab=(\w+)")
READY_LINE = serial_line(r"deitrix: ready")
START_LINE = serial_line(r"deitrix: start tab=(\w+) mode=(\w+)")

# The QEMU arguments of the control expander at 0x20. The boot needs
# qtest=True.
SELECTOR_ARGS = device_args()

# The expander lines of the mode selector, one per position.
SELECTOR_LINES = (0, 1, 2, 3, 4)

# The dials of a turn: the list knob, the submenu wheel, the tuner.
LIST, SUB, TUNE = 0, 1, 2

# The hold of a long push: the kernel's built-in 600 ms and a margin.
LONG_S = 0.85


def _turn(vm, dial, step, n):
    for _ in range(n):
        turn(vm, step, dial=dial)


def up(vm, n=1):
    """Moves up `n` steps, one detent each."""
    _turn(vm, LIST, -1, n)


def down(vm, n=1):
    """Moves down `n` steps, one detent each."""
    _turn(vm, LIST, 1, n)


def more(vm, n=1):
    """Adds to a value `n` times: a detent clockwise each, as `down`."""
    _turn(vm, LIST, 1, n)


def less(vm, n=1):
    """Takes from a value `n` times: a detent back each, as `up`."""
    _turn(vm, LIST, -1, n)


def select(vm):
    """Selects: a click of the list knob."""
    click(vm)


def back(vm):
    """Goes back: a long push of the list knob. It returns once the hold
    is over, so the next push is not sent while this one is down."""
    long_push(vm)
    time.sleep(LONG_S)


def page_prev(vm, n=1):
    """The previous page, `n` detents of the submenu wheel."""
    _turn(vm, SUB, -1, n)


def page_next(vm, n=1):
    """The next page, `n` detents of the submenu wheel."""
    _turn(vm, SUB, 1, n)


def tune_down(vm, n=1):
    """Tunes back `n` times: one detent of the tuner each."""
    _turn(vm, TUNE, -1, n)


def tune_up(vm, n=1):
    """Tunes clockwise `n` times: one detent of the tuner each."""
    _turn(vm, TUNE, 1, n)


def light(vm):
    """One press of the flashlight button. Pip-OS turns the light on from
    on and from off, and back on from the light."""
    _light(vm)


def power(vm):
    """One click of the power button. Pip-OS turns the screen off from on
    and from the light, and on from off."""
    _power(vm)


def raw_power_hold(vm):
    """Presses the power button and never releases it. Pip-OS halts once
    the button has been down for its hold time."""
    script(vm, "key power 1")


def raw_turn(vm, detents, dial=LIST):
    """One event of `detents` detents, signed, on `dial`."""
    turn(vm, detents, dial=dial)


def raw_volume(vm, detents):
    """One event of `detents` detents, signed, on the volume wheel.
    Clockwise is positive. Pip-OS moves the master itself."""
    volume(vm, detents)


def raw_mode(vm, position):
    """Sets the mode selector to `position`, as it is, and waits for
    nothing."""
    script(vm, f"switch 0 {position}")


def raw_selector(target, position):
    """Puts the expander's mode selector on `position`, 0 to 4. None
    rests it between two positions. `target` is a VM, or the QEMU object
    that a boot's pre_start gets."""
    PiGpiox(target).select(SELECTOR_LINES, position)


def raw_console(vm, text):
    """Types `text` on the serial console."""
    vm.send(text)


def current_tab(vm, tabs=TABS):
    """The tab the ROM shows, read from the serial log.

    The last whole `deitrix: tab=` line names it. With none, the ROM is
    on the tab it opened on, the name in the `deitrix: start` line.
    """
    serial = vm.serial
    assert READY_LINE.search(serial), "no 'deitrix: ready' line yet\n" + serial
    seen = TAB_LINE.findall(serial)
    if seen:
        return seen[-1]
    start = START_LINE.search(serial)
    assert start, "no 'deitrix: start' line\n" + serial
    assert start[1] in tabs, f"start tab {start[1]!r} is not one of {tabs}\n" + serial
    return start[1]


def to_tab(vm, name, tabs=TABS, timeout=TIMEOUT):
    """Goes to the tab `name` and waits for its first frame.

    It trusts the log: a test that changed the tab another way must wait
    for that tab line first. It sets the mode selector to the position of
    `name`, or sends nothing when the ROM is already on `name`. The
    selector has five positions, so more than five tabs raise ValueError.
    """
    if len(tabs) > 5:
        raise ValueError(f"the mode selector has five positions, not {len(tabs)}")
    if name not in tabs:
        raise ValueError(f"{name!r} is not one of {tabs}")
    here = current_tab(vm, tabs)
    if here == name:
        return
    before = TAB_LINE.findall(vm.serial)
    mode(vm, tabs.index(name))
    deadline = time.monotonic() + timeout
    while len(TAB_LINE.findall(vm.serial)) <= len(before):
        assert time.monotonic() < deadline, f"no tab line for {name}\n{vm.serial}"
        time.sleep(0.02)
    after = TAB_LINE.findall(vm.serial)
    assert after == before + [name], f"wanted {name}, log has {after}\n{vm.serial}"


# The rescue start of Pip-OS: the push of the list knob held on its
# native pin from power-on opens the kernel's rescue screen. A boot with
# RESCUE_ARGS drives every native dial line high before the guest
# starts, and leaves the push low, so QEMU reads it held. The kernel's
# stuck-line guard needs one dial line high to keep its GPIO input on.
RESCUE_PUSH_PIN = 16
RESCUE_DIAL_PINS = (23, 24, 17, 27, 5, 6, 22, 26)
RESCUE_ARGS = {"qtest": True, "gpio_high": list(RESCUE_DIAL_PINS)}

# The rows of the rescue screen, in order.
RESCUE_START, RESCUE_DEFAULTS, RESCUE_RESTART = 0, 1, 2


def raw_rescue_choose(vm, board, row):
    """On the rescue screen: lets go of the push held from power-on, waits
    for the kernel to read the release, moves the mark to `row` and
    pushes. The screen chooses nothing before that release."""
    PiGpio(vm, board, names={"dial_push": RESCUE_PUSH_PIN}).release("dial_push")
    wait_markers(vm, "key", code="dial_push", value="0", src="gpio")
    if row:
        turn(vm, row)
        # The screen has no line for a move: give the kernel's loop a
        # moment to draw the mark before the push.
        time.sleep(0.5)
    click(vm)
