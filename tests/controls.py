"""Every input a QEMU test sends to the ROM.

A test says what it does to the device: go to a tab, move down, select.
This module turns that into the script-channel commands of the kernel,
so it is the one file to change when the way to send an input changes.

Use it as `import controls`, never `from controls import select`.

The `raw_` verbs send today's controls as they are. They are for a test
whose subject is the control itself: a held key, a dial turn of several
detents, a push of the dial, a byte typed on the serial console.
"""

import time

from pipos_testing import TIMEOUT, script
from conftest import serial_line

TABS = ("STAT", "INV", "DATA", "MAP", "RADIO")

TAB_LINE = serial_line(r"deitrix: tab=(\w+)")
READY_LINE = serial_line(r"deitrix: ready")
START_LINE = serial_line(r"deitrix: start tab=(\w+) mode=(\w+)")


def _tap(vm, name, n=1):
    for _ in range(n):
        script(vm, f"key {name} 1")
        script(vm, f"key {name} 0")


def up(vm, n=1):
    """Moves up `n` steps, each a new press."""
    _tap(vm, "up", n)


def down(vm, n=1):
    """Moves down `n` steps, each a new press."""
    _tap(vm, "down", n)


def select(vm):
    """Selects."""
    _tap(vm, "select")


def back(vm):
    """Goes back."""
    _tap(vm, "back")


def page_prev(vm, n=1):
    """The previous page, `n` times."""
    _tap(vm, "left", n)


def page_next(vm, n=1):
    """The next page, `n` times."""
    _tap(vm, "right", n)


_KEYS = {up: "up", down: "down", select: "select", back: "back",
         page_prev: "left", page_next: "right"}


def _key_of(verb):
    try:
        return _KEYS[verb]
    except (KeyError, TypeError):
        raise ValueError(f"not a verb of controls: {verb!r}") from None


def raw_hold(vm, verb):
    """Holds down the control of `verb`, one of up, down, select, back,
    page_prev or page_next."""
    script(vm, f"key {_key_of(verb)} 1")


def raw_release(vm, verb):
    """Lets go of the control of `verb`."""
    script(vm, f"key {_key_of(verb)} 0")


def raw_dial(vm, steps):
    """One dial event of `steps` detents, signed."""
    script(vm, f"dial {steps}")


def raw_dial_push(vm):
    """A push of the dial."""
    _tap(vm, "dial_push")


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

    It trusts the log: a test that changed the tab another way, such as
    page_next on the last page, must wait for that tab line first. It
    sends one dial event, the shortest signed way round, or nothing when
    the ROM is already on `name`.
    """
    if name not in tabs:
        raise ValueError(f"{name!r} is not one of {tabs}")
    here = current_tab(vm, tabs)
    if here == name:
        return
    before = TAB_LINE.findall(vm.serial)
    f = (tabs.index(name) - tabs.index(here)) % len(tabs)
    d = f if f <= len(tabs) // 2 else f - len(tabs)
    script(vm, f"dial {d}")
    deadline = time.monotonic() + timeout
    while len(TAB_LINE.findall(vm.serial)) <= len(before):
        assert time.monotonic() < deadline, f"no tab line for {name}\n{vm.serial}"
        time.sleep(0.02)
    after = TAB_LINE.findall(vm.serial)
    assert after == before + [name], f"wanted {name}, log has {after}\n{vm.serial}"
