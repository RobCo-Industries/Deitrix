"""controls: the verbs send the commands they name, without QEMU.

A fake VM records each command and plays the ROM: `switch 0 <n>` appends
the tab line of position n when it is not the tab shown.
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
        if command.startswith("switch 0 ") and self.lands is not False:
            here = controls.current_tab(self, self.tabs)
            name = self.lands or self.tabs[int(command.split()[2])]
            if name != here:
                self.serial += f"deitrix: tab={name}\r\n"
        return Reply()

    def send(self, text):
        self.typed.append(text)


def booted(n=0, more="", **kw):
    tabs = kw.get("tabs", controls.TABS)
    return FakeVM(READY.format(n=n, name=tabs[n]) + more, **kw)


def test_to_tab_sets_the_position():
    for name, command in (("INV", "switch 0 1"), ("DATA", "switch 0 2"),
                          ("MAP", "switch 0 3"), ("RADIO", "switch 0 4")):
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
    assert vm.sent == ["switch 0 0"]


def test_last_tab_line_wins():
    vm = booted(more="deitrix: tab=INV\r\ndeitrix: tab=MAP\r\n")
    assert controls.current_tab(vm) == "MAP"
    controls.to_tab(vm, "RADIO", timeout=0.5)
    assert vm.sent == ["switch 0 4"]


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
    gallery = ("LIST", "TEXT", "BAR", "KV", "TABS")
    vm = booted(tabs=gallery)
    controls.to_tab(vm, "TABS", tabs=gallery, timeout=0.5)
    assert vm.sent == ["switch 0 4"]


def test_to_tab_refuses_a_sixth_tab():
    six = ("LIST", "TEXT", "BAR", "KV", "TABS", "ICON")
    vm = booted(tabs=six)
    with pytest.raises(ValueError):
        controls.to_tab(vm, "TEXT", tabs=six, timeout=0.5)
    assert vm.sent == []


def test_verbs_send_the_control_events(monkeypatch):
    monkeypatch.setattr(controls, "LONG_S", 0)
    for verb, command in ((controls.up, "dial -1"), (controls.down, "dial 1"),
                          (controls.less, "dial -1"), (controls.more, "dial 1"),
                          (controls.page_prev, "dial 1 -1"), (controls.page_next, "dial 1 1"),
                          (controls.tune_down, "dial 2 -1"), (controls.tune_up, "dial 2 1"),
                          (controls.select, "key dial_push"), (controls.back, "key back")):
        vm = booted()
        verb(vm)
        assert vm.sent == [command], verb.__name__
    vm = booted()
    controls.down(vm, 3)
    assert vm.sent == ["dial 1"] * 3
    vm = booted()
    controls.page_prev(vm, 2)
    assert vm.sent == ["dial 1 -1"] * 2
    vm = booted()
    controls.more(vm, 2)
    controls.less(vm, 3)
    assert vm.sent == ["dial 1"] * 2 + ["dial -1"] * 3
    vm = booted()
    controls.tune_up(vm, 2)
    assert vm.sent == ["dial 2 1"] * 2


def test_back_waits_for_the_hold(monkeypatch):
    slept = []
    monkeypatch.setattr(controls, "LONG_S", 0.01)
    monkeypatch.setattr(controls.time, "sleep", slept.append)
    vm = booted()
    controls.back(vm)
    assert vm.sent == ["key back"]
    assert slept == [0.01]


def test_raw_turn_mode_and_console():
    vm = booted(lands=False)
    controls.raw_turn(vm, -7)
    assert vm.sent == ["dial -7"]
    controls.raw_turn(vm, 3, dial=controls.SUB)
    controls.raw_turn(vm, -2, dial=controls.TUNE)
    assert vm.sent[1:] == ["dial 1 3", "dial 2 -2"]
    controls.raw_mode(vm, 7)
    assert vm.sent[3:] == ["switch 0 7"]
    controls.raw_volume(vm, -2)
    assert vm.sent[4:] == ["dial 3 -2"]
    assert vm.serial.count("deitrix: tab=") == 0
    controls.raw_console(vm, "\x7f")
    assert vm.typed == ["\x7f"]


def test_light_and_power_press_once():
    vm = booted(lands=False)
    controls.light(vm)
    controls.power(vm)
    assert vm.sent == ["key light", "key power"]


def test_power_hold_presses_and_never_releases():
    vm = booted(lands=False)
    controls.raw_power_hold(vm)
    assert vm.sent == ["key power 1"]


# Raw input outside controls.py: a press() call or import, an import of
# click, turn, long_push, mode, volume, light or power, a string that starts with "dial ",
# "key " or "switch ", the word dial_push in a string, and a .send( call. tests/tools is left out: test_check_content.py holds
# messages that start with "key ".
RAW_INPUT = re.compile(
    r"\bpress\("
    r"|\bimport\b.*\b(press|click|turn|long_push|mode|volume|light|power)\b"
    r"|[\"'](dial|key|switch) "
    r"|[\"'][^\"'\n]*\bdial_push\b"
    r"|\.send\("
    r"|\b(PiGpiox|pigpiox)\b")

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
                 "from pipos_testing import TIMEOUT, press, script",
                 'script(vm, "switch 0 2")', "from pipos_testing import click",
                 "from pipos_testing import turn", "from pipos_testing import long_push",
                 "from pipos_testing import TIMEOUT, mode",
                 "from pipos_testing import volume",
                 "from pipos_testing import light", "from pipos_testing import power",
                 "from harness.pigpiox import PiGpiox"):
        assert RAW_INPUT.search(line), line
    for line in ('script(vm, "state")', 'vm.script("holo pull")'):
        assert not RAW_INPUT.search(line), line


class _Qtest:
    def __init__(self):
        self.calls = []

    def set_irq_in(self, path, pin, level):
        self.calls.append((pin, level))


def test_raw_selector_sets_one_line_low():
    q = _Qtest()
    controls.raw_selector(q, 3)
    assert q.calls == [(0, 1), (1, 1), (2, 1), (4, 1), (3, 0)]
    q = _Qtest()
    controls.raw_selector(q, None)
    assert q.calls == [(0, 1), (1, 1), (2, 1), (3, 1), (4, 1)]
