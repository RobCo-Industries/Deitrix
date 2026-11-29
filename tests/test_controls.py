"""controls: the verbs send the commands they name, without QEMU.

A fake VM records each command and plays the ROM: a dial event appends
the tab line of the tab the turn lands on.
"""

import os
import re

import pytest

import controls

READY = ("deitrix: load DEITRIX.SAV ok tab={n} volume=5 sound=1 station=0\r\n"
         "deitrix: start tab={name} mode=absent\r\n"
         "deitrix: ready\r\n")


class Reply:
    status = "ok"
    lines = []


class FakeVM:
    def __init__(self, serial="", tabs=controls.TABS, lands=None):
        self.serial = serial
        self.sent = []
        self.typed = []
        self.tabs = tabs
        self.lands = lands

    def script(self, command, timeout=None):
        self.sent.append(command)
        if command.startswith("dial ") and self.lands is not False:
            here = controls.current_tab(self, self.tabs)
            name = self.lands or self.tabs[
                (self.tabs.index(here) + int(command.split()[1])) % len(self.tabs)]
            self.serial += f"deitrix: tab={name}\r\n"
        return Reply()

    def send(self, text):
        self.typed.append(text)


def booted(n=0, more="", **kw):
    tabs = kw.get("tabs", controls.TABS)
    return FakeVM(READY.format(n=n, name=tabs[n]) + more, **kw)


def test_to_tab_takes_the_short_way():
    for name, command in (("INV", "dial 1"), ("DATA", "dial 2"),
                          ("MAP", "dial -2"), ("RADIO", "dial -1")):
        vm = booted()
        controls.to_tab(vm, name, timeout=0.5)
        assert vm.sent == [command], name


def test_to_tab_on_the_current_tab_sends_nothing():
    vm = booted()
    controls.to_tab(vm, "STAT", timeout=0.5)
    assert vm.sent == []


def test_to_tab_reads_the_start_line():
    vm = booted(n=4)
    controls.to_tab(vm, "STAT", timeout=0.5)
    assert vm.sent == ["dial 1"]


def test_last_tab_line_wins():
    vm = booted(more="deitrix: tab=INV\r\ndeitrix: tab=MAP\r\n")
    assert controls.current_tab(vm) == "MAP"
    controls.to_tab(vm, "RADIO", timeout=0.5)
    assert vm.sent == ["dial 1"]


def test_cut_tab_line_does_not_count():
    vm = booted(more="deitrix: tab=INV\r\ndeitrix: tab=DA")
    assert controls.current_tab(vm) == "INV"


def test_to_tab_fails_on_another_tab():
    vm = booted(lands="MAP")
    with pytest.raises(AssertionError):
        controls.to_tab(vm, "INV", timeout=0.5)


def test_to_tab_needs_the_ready_line():
    vm = FakeVM("deitrix: load DEITRIX.SAV ok tab=0 volume=5 sound=1 station=0\r\n"
                "deitrix: start tab=STAT mode=absent\r\n")
    with pytest.raises(AssertionError):
        controls.to_tab(vm, "INV", timeout=0.5)
    assert vm.sent == []


def test_current_tab_needs_the_start_line():
    vm = FakeVM("deitrix: load DEITRIX.SAV ok tab=0 volume=5 sound=1 station=0\r\n"
                "deitrix: ready\r\n")
    with pytest.raises(AssertionError):
        controls.current_tab(vm)


def test_start_tab_outside_the_table_fails():
    vm = FakeVM("deitrix: start tab=NOPE mode=absent\r\ndeitrix: ready\r\n")
    with pytest.raises(AssertionError):
        controls.current_tab(vm)


def test_to_tab_rejects_an_unknown_name():
    # Before it reads the log: an empty log raises ValueError too.
    for vm in (booted(), FakeVM()):
        with pytest.raises(ValueError):
            controls.to_tab(vm, "NOPE", timeout=0.5)
        assert vm.sent == []


def test_to_tab_uses_the_given_tabs():
    gallery = ("LIST", "TEXT", "BAR", "KV", "TABS", "ICON", "FONT")
    vm = booted(tabs=gallery)
    controls.to_tab(vm, "TABS", tabs=gallery, timeout=0.5)
    assert vm.sent == ["dial -3"]


def test_verbs_send_a_press_and_a_release():
    for verb, key in ((controls.up, "up"), (controls.down, "down"),
                      (controls.select, "select"), (controls.back, "back"),
                      (controls.page_prev, "left"), (controls.page_next, "right")):
        vm = booted()
        verb(vm)
        assert vm.sent == [f"key {key} 1", f"key {key} 0"], verb.__name__
    vm = booted()
    controls.down(vm, 3)
    assert vm.sent == ["key down 1", "key down 0"] * 3


def test_raw_hold_and_release():
    vm = booted()
    controls.raw_hold(vm, controls.up)
    assert vm.sent == ["key up 1"]
    controls.raw_release(vm, controls.up)
    assert vm.sent == ["key up 1", "key up 0"]
    with pytest.raises(ValueError):
        controls.raw_hold(vm, "up")
    with pytest.raises(ValueError):
        controls.raw_release(vm, controls.to_tab)


def test_raw_dial_push_and_console():
    vm = booted(lands=False)
    controls.raw_dial(vm, -7)
    assert vm.sent == ["dial -7"]
    controls.raw_dial_push(vm)
    assert vm.sent[1:] == ["key dial_push 1", "key dial_push 0"]
    controls.raw_console(vm, "\x7f")
    assert vm.typed == ["\x7f"]


# Raw input outside controls.py: a press() call or import, a string that
# starts with "dial " or "key ", the word dial_push in a string, and a
# .send( call. tests/tools is left out: test_check_content.py holds
# messages that start with "key ".
RAW_INPUT = re.compile(
    r"\bpress\("
    r"|\bimport\b.*\bpress\b"
    r"|[\"'](dial|key) "
    r"|[\"'][^\"'\n]*\bdial_push\b"
    r"|\.send\(")

TESTS = os.path.dirname(os.path.abspath(__file__))
ALLOWED = {"controls.py", "test_controls.py"}


def test_no_raw_input_outside_controls():
    bad = []
    for name in sorted(os.listdir(TESTS)):
        if not name.endswith(".py") or name in ALLOWED:
            continue
        with open(os.path.join(TESTS, name), encoding="utf-8", errors="replace") as f:
            for n, line in enumerate(f, 1):
                if RAW_INPUT.search(line):
                    bad.append(f"tests/{name}:{n}: {line.strip()}")
    assert not bad, "raw input, use tests/controls.py:\n" + "\n".join(bad)


def test_raw_input_pattern_catches_the_old_forms():
    for line in ('press(vm, "up")', 'script(vm, "dial 1")', 'script(vm, f"key {name} 1")',
                 '("key left", "INV")', 'key(vm, "dial_push", want)', 'vm.send("\\x7f")',
                 "from pipos_testing import TIMEOUT, press, script"):
        assert RAW_INPUT.search(line), line
    for line in ('script(vm, "state")', 'vm.script("holo pull")'):
        assert not RAW_INPUT.search(line), line


HOLD_ALLOWED = {"controls.py", "test_controls.py", "test_inv.py"}


def test_one_test_holds_a_key():
    """A held key in QEMU depends on timing, and the host tests check
    the held-key rules without a clock. One QEMU test still holds a key:
    the held LEFT in an INV detail, whose repeats must not change the
    tab."""
    bad = []
    in_inv = {"raw_hold": 0, "raw_release": 0}
    for name in sorted(os.listdir(TESTS)):
        if not name.endswith(".py"):
            continue
        with open(os.path.join(TESTS, name), encoding="utf-8", errors="replace") as f:
            text = f.read()
        for verb in in_inv:
            if name == "test_inv.py":
                in_inv[verb] = text.count(verb)
            elif name not in HOLD_ALLOWED and verb in text:
                bad.append(f"tests/{name}: {verb}")
    assert not bad, "a held key outside test_inv.py:\n" + "\n".join(bad)
    assert in_inv == {"raw_hold": 1, "raw_release": 1}, in_inv
