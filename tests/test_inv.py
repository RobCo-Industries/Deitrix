"""The INV tab in QEMU: its views, keys, the empty states and INV.SAV.

The tab logs one "deitrix: inv ..." line for each key it takes, before
the redraw. A key that changes nothing logs "deitrix: inv idle". So a
test that needs a frame on screen sends one such key and waits for its
line: the shell draws before it takes the next event. At the list that
key is Back. In the detail every key changes something, so a test waits
there until two screenshots in a row match.
"""

import time

from test_deitrix import boot_rom, golden, tabs, wait_ready, wait_tabs
from test_model import card_target, mtools, wait_line
from test_stat import settled, wait_count
from pipos_testing import TIMEOUT, no_exception, screenshot
from conftest import serial_line
import controls

INV = serial_line(r"deitrix: inv (.*?)")
COUNT = serial_line(r"deitrix: inv count=(\d+)")


def inv_lines(vm):
    return INV.findall(vm.serial)


def key(vm, verb, want):
    """Taps a key and waits for the tab's next line, which must be `want`."""
    name = verb.__name__
    before = len(inv_lines(vm))
    verb(vm)
    deadline = time.monotonic() + TIMEOUT
    while len(inv_lines(vm)) <= before:
        assert time.monotonic() < deadline, f"no inv line after {name}\n{vm.serial}"
        time.sleep(0.05)
    got = inv_lines(vm)[before]
    assert got == want, f"{name}: {got!r} != {want!r}\n{vm.serial}"


def shot(vm, tmp_path, name, detail=False):
    """Makes sure the last frame is on screen, then compares it."""
    if detail:
        golden(settled(vm, tmp_path), name)
        return
    key(vm, controls.back, "idle")
    golden(screenshot(vm, tmp_path), name)


def change_knife(vm, tmp_path=None):
    """Opens the knife, counts 1 to 3, marks it, goes back with Back."""
    key(vm, controls.select, "open=knife")
    if tmp_path:
        shot(vm, tmp_path, "inv_detail", detail=True)
    key(vm, controls.more, "count=2")
    key(vm, controls.more, "count=3")
    key(vm, controls.select, "marked=1")
    if tmp_path:
        shot(vm, tmp_path, "inv_detail_changed", detail=True)
    key(vm, controls.back, "back row=0")


def test_inv_views(board, kernel_image, card, tmp_path, need_mtools):
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "INV")
        shot(vm, tmp_path, "inv")
        # The sub-tabs: RIGHT to FOOD, LEFT back to TOOLS.
        key(vm, controls.page_next, "cat=1 row=0")
        shot(vm, tmp_path, "inv_food")
        key(vm, controls.down, "cat=1 row=1")
        key(vm, controls.page_prev, "cat=0 row=0")
        key(vm, controls.up, "end row=0")
        change_knife(vm, tmp_path)
        shot(vm, tmp_path, "inv_changed")
        # In the detail the wheel closes it and pages: FOOD kept its row.
        key(vm, controls.select, "open=knife")
        key(vm, controls.page_next, "cat=1 row=1")
        key(vm, controls.page_prev, "cat=0 row=0")
        # LEFT from the detail at the first category wraps to the last.
        key(vm, controls.select, "open=knife")
        key(vm, controls.page_prev, "cat=3 row=0")
        key(vm, controls.page_next, "cat=0 row=0")
        assert tabs(vm) == ["INV"], vm.serial
        # The mode selector leaves from the detail; back on INV the list shows.
        key(vm, controls.select, "open=knife")
        controls.to_tab(vm, "DATA")
        assert wait_tabs(vm, 2)[-1] == "DATA", vm.serial
        controls.to_tab(vm, "INV")
        assert wait_tabs(vm, 3)[-1] == "INV", vm.serial
        shot(vm, tmp_path, "inv_changed")
        # LEFT at the first category wraps to the last, RIGHT comes back.
        key(vm, controls.page_prev, "cat=3 row=0")
        key(vm, controls.page_next, "cat=0 row=0")
        assert tabs(vm) == ["INV", "DATA", "INV"], vm.serial
        no_exception(vm)


def test_inv_count_refused_at_zero(board, kernel_image, card, need_mtools):
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "INV")
        key(vm, controls.select, "open=knife")
        key(vm, controls.less, "count=0")
        key(vm, controls.less, "refused count=0")
        key(vm, controls.more, "count=1")
        no_exception(vm)


def test_inv_survives_a_reboot(board, kernel_image, card, tmp_path, need_mtools):
    """A count and a mark reach INV.SAV through the autosave, and the
    next boot of the same card shows them in the list."""
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "INV")
        change_knife(vm)
        wait_line(vm, "deitrix: save INV.SAV ok", timeout=20)
        no_exception(vm)
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        wait_line(vm, "deitrix: load INV.SAV ok records=14")
        # The settings save kept INV as the tab: no tab line.
        assert tabs(vm) == [], vm.serial
        shot(vm, tmp_path, "inv_changed")
        no_exception(vm)


def test_inv_no_items_file(board, kernel_image, card, tmp_path, need_mtools):
    mtools("mdel", "-i", card_target(card), "::PIPBOY/DATA/ITEMS.INI")
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "INV")
        shot(vm, tmp_path, "inv_empty")
        key(vm, controls.select, "idle")
        key(vm, controls.down, "idle")
        no_exception(vm)


EMPTY_CAT = b"""version = 1
[categories]
tools = TOOLS
spare = SPARE
[item.knife]
name = Folding knife
cat = tools
"""


def test_inv_empty_category(board, kernel_image, card, tmp_path, need_mtools):
    items = tmp_path / "ITEMS.INI"
    items.write_bytes(EMPTY_CAT)
    mtools("mcopy", "-o", "-i", card_target(card), str(items), "::PIPBOY/DATA/ITEMS.INI")
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "INV")
        key(vm, controls.page_next, "cat=1 row=0")
        shot(vm, tmp_path, "inv_empty_cat")
        key(vm, controls.select, "idle")
        # RIGHT at the last category wraps to the first.
        key(vm, controls.page_next, "cat=0 row=0")
        assert tabs(vm) == ["INV"], vm.serial
        no_exception(vm)


STEPS = 5


def test_inv_count_steps_up(board, kernel_image, card, need_mtools):
    """Five detents clockwise in the detail count one per detent."""
    with boot_rom(kernel_image, board, sd=card) as vm:
        wait_ready(vm)
        controls.to_tab(vm, "INV")
        key(vm, controls.down, "cat=0 row=1")
        key(vm, controls.select, "open=rope")
        controls.more(vm, STEPS)
        wait_count(vm, COUNT, STEPS)
        counts = [int(c) for c in COUNT.findall(vm.serial)]
        # One step per event, from the file's 20.
        assert counts == list(range(21, 21 + STEPS)), counts
        no_exception(vm)
