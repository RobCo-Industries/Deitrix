"""The widget gallery ROM in QEMU: one golden per screen, and scripted
runs through the list, a turn past its end and the text block.

The gallery is a test-only ROM from `make gallery` on the same app
shell. It has five tabs, as the ROM has; the icons and the font are
pages of its TABS screen. It logs a "gallery: ..." line for each
list and text move. A move logs before its redraw, so a test that needs
the new frame on screen sends one more key that changes nothing and
waits for its line: the shell draws before it takes the next event. On
TABS that key is UP, which logs "gallery: sub idle=<n>".
"""

import time

from test_deitrix import boot_rom, golden, tabs, wait_ready, wait_tabs
from pipos_testing import TIMEOUT, no_exception, screenshot
from conftest import serial_line
import controls

SEL = serial_line(r"gallery: list sel=(\d+) top=(\d+)")
LIST_END = serial_line(r"gallery: list end=(\d+)")
TEXT_TOP = serial_line(r"gallery: text top=(\d+)")
TEXT_END = serial_line(r"gallery: text end=(\d+)")
SUB = serial_line(r"gallery: sub=(\d+)")
SUB_IDLE = serial_line(r"gallery: sub idle=(\d+)")
DETAIL = serial_line(r"gallery: detail=(\d+)")
BACK = serial_line(r"gallery: back=(\d+)")
DENY = serial_line(r"@RC stage=pipos ev=audio op=tone hz=180\b.*?")

GALLERY_TABS = ("LIST", "TEXT", "BAR", "KV", "TABS")
LIST_ROWS = 12
LIST_WINDOW = 8


def wait_count(vm, pattern, count):
    """Waits for `count` lines matching pattern, returns their groups."""
    deadline = time.monotonic() + TIMEOUT
    while len(pattern.findall(vm.serial)) < count:
        assert time.monotonic() < deadline, f"wanted {count} of {pattern.pattern}\n{vm.serial}"
        time.sleep(0.05)
    return pattern.findall(vm.serial)


def key(vm, verb, pattern):
    """Taps a key and waits for one more line of pattern. Returns the last."""
    before = len(pattern.findall(vm.serial))
    verb(vm)
    return wait_count(vm, pattern, before + 1)[-1]


def test_gallery_screens(board, kernel_image, gallery_card, tmp_path, need_mtools):
    with boot_rom(kernel_image, board, sd=gallery_card) as vm:
        wait_ready(vm)
        assert controls.START_LINE.findall(vm.serial) == [("LIST", "absent")], vm.serial
        golden(screenshot(vm, tmp_path), "gallery_list")
        order = ["TEXT", "BAR", "KV", "TABS"]
        for i, name in enumerate(order, start=1):
            controls.to_tab(vm, name, tabs=GALLERY_TABS)
            assert wait_tabs(vm, i)[-1] == name, vm.serial
            golden(screenshot(vm, tmp_path), f"gallery_{name.lower()}")
        # TABS keeps RIGHT for its sub-tabs. ICON and
        # FONT are its pages 2 and 3: UP changes nothing there and logs,
        # so once its line is in, the page is on screen.
        assert key(vm, controls.page_next, SUB) == "1"
        for sub, name in ((2, "icon"), (3, "font")):
            assert key(vm, controls.page_next, SUB) == str(sub)
            assert key(vm, controls.up, SUB_IDLE) == str(sub)
            golden(screenshot(vm, tmp_path), f"gallery_{name}")
        assert tabs(vm)[-1] == "TABS", vm.serial
        # RIGHT on the last page wraps to the first, LEFT back to the
        # last. To LIST and back: the sub-tabs stay on the last.
        assert key(vm, controls.page_next, SUB) == "0"
        assert key(vm, controls.page_prev, SUB) == "3"
        assert key(vm, controls.up, SUB_IDLE) == "3"
        assert tabs(vm) == ["TEXT", "BAR", "KV", "TABS"], vm.serial
        controls.to_tab(vm, "LIST", tabs=GALLERY_TABS)
        assert wait_tabs(vm, 5)[-1] == "LIST", vm.serial
        controls.to_tab(vm, "TABS", tabs=GALLERY_TABS)
        assert wait_tabs(vm, 6)[-1] == "TABS", vm.serial
        assert key(vm, controls.page_prev, SUB) == "2"
        assert tabs(vm) == ["TEXT", "BAR", "KV", "TABS", "LIST", "TABS"], vm.serial
        no_exception(vm)


def test_gallery_list_and_text(board, kernel_image, gallery_card, tmp_path, need_mtools):
    with boot_rom(kernel_image, board, sd=gallery_card) as vm:
        wait_ready(vm)
        # Down to the last row: the window follows one row at a time.
        for row in range(1, LIST_ROWS):
            sel, top = key(vm, controls.down, SEL)
            assert int(sel) == row
            assert int(top) == max(0, row - LIST_WINDOW + 1)
        # DOWN at the end: no move, no wrap.
        assert key(vm, controls.down, LIST_END) == str(LIST_ROWS - 1)
        golden(screenshot(vm, tmp_path), "gallery_list_end")
        # And back to the top, where the window starts again at 0.
        for row in range(LIST_ROWS - 2, -1, -1):
            sel, top = key(vm, controls.up, SEL)
            assert int(sel) == row
            assert int(top) == min(row, LIST_ROWS - LIST_WINDOW)
        assert key(vm, controls.up, LIST_END) == "0"
        golden(screenshot(vm, tmp_path), "gallery_list")

        # The text block: down to its end, a golden, then back up.
        controls.to_tab(vm, "TEXT", tabs=GALLERY_TABS)
        assert wait_tabs(vm, 1) == ["TEXT"], vm.serial
        steps = 0
        while not TEXT_END.findall(vm.serial):
            controls.down(vm)
            steps += 1
            assert steps < 60, vm.serial
            time.sleep(0.05)
        last = int(wait_count(vm, TEXT_TOP, 1)[-1])
        assert last > 0
        # Every step moved one line, until the end.
        assert [int(t) for t in TEXT_TOP.findall(vm.serial)] == list(range(1, last + 1))
        ends = len(TEXT_END.findall(vm.serial))
        assert key(vm, controls.down, TEXT_END) == str(last)
        assert len(TEXT_END.findall(vm.serial)) == ends + 1
        golden(screenshot(vm, tmp_path), "gallery_text_end")
        for line in range(last - 1, -1, -1):
            assert key(vm, controls.up, TEXT_TOP) == str(line)
        assert key(vm, controls.up, TEXT_END) == "0"
        golden(screenshot(vm, tmp_path), "gallery_text")

        # Back to LIST: it kept its state.
        controls.to_tab(vm, "LIST", tabs=GALLERY_TABS)
        assert wait_tabs(vm, 2)[-1] == "LIST", vm.serial
        assert key(vm, controls.up, LIST_END) == "0"
        golden(screenshot(vm, tmp_path), "gallery_list")
        no_exception(vm)


def test_gallery_detail(board, kernel_image, gallery_card, tmp_path, need_mtools):
    """SELECT on a list row opens one level down. The wheel stays in it
    and denies, and the long push comes back."""
    with boot_rom(kernel_image, board, sd=gallery_card) as vm:
        wait_ready(vm)
        for row in (1, 2):
            assert key(vm, controls.down, SEL) == (str(row), "0")
        assert key(vm, controls.select, DETAIL) == "2"
        # UP changes nothing in the detail: once it logs, the frame is shown.
        assert key(vm, controls.up, DETAIL) == "2"
        golden(screenshot(vm, tmp_path), "gallery_detail")
        # The wheel either way stays inside the level: LIST has no pages,
        # so the shell plays the deny tone.
        for verb in (controls.page_next, controls.page_prev):
            denies = len(DENY.findall(vm.serial))
            assert key(vm, verb, DETAIL) == "2"
            wait_count(vm, DENY, denies + 1)
        assert BACK.findall(vm.serial) == [], vm.serial
        assert tabs(vm) == [], vm.serial
        # The long push is back: one level up, still on LIST, the
        # selection kept.
        assert key(vm, controls.back, BACK) == "2"
        assert tabs(vm) == [], vm.serial
        assert key(vm, controls.up, SEL) == ("1", "0")
        # At the top level LIST has one page: LEFT plays the deny tone.
        key(vm, controls.page_prev, DENY)
        assert key(vm, controls.up, SEL) == ("0", "0")
        assert tabs(vm) == [], vm.serial
        no_exception(vm)


def wait_back(vm, before):
    """Waits for the back line after `before` of them, returns its row."""
    return wait_count(vm, BACK, before + 1)[-1]


def test_gallery_long_push_and_console_back(board, kernel_image, gallery_card, tmp_path,
                                            need_mtools):
    """The long push of the list knob goes back, and so does Backspace on
    the console. At the top level the shell takes BACK, plays the deny
    tone and does not change the tab."""
    with boot_rom(kernel_image, board, sd=gallery_card) as vm:
        wait_ready(vm)
        assert key(vm, controls.down, SEL) == ("1", "0")
        assert key(vm, controls.select, DETAIL) == "1"
        controls.back(vm)
        assert wait_back(vm, 0) == "1"
        assert tabs(vm) == [], vm.serial
        # Back at the list: the selection is kept, UP moves it.
        assert key(vm, controls.up, SEL) == ("0", "0")
        # Backspace on the console is Back too.
        assert key(vm, controls.select, DETAIL) == "0"
        controls.raw_console(vm, "\x7f")
        assert wait_back(vm, 1) == "0"
        assert tabs(vm) == [], vm.serial
        # At the top level the shell ignores BACK: its deny tone shows it
        # took it. UP at row 0 then logs the list end.
        key(vm, controls.back, DENY)
        assert key(vm, controls.up, LIST_END) == "0"
        key(vm, lambda vm: controls.raw_console(vm, "\x7f"), DENY)
        assert key(vm, controls.up, LIST_END) == "0"
        assert tabs(vm) == [], vm.serial
        assert len(BACK.findall(vm.serial)) == 2, vm.serial
        golden(screenshot(vm, tmp_path), "gallery_list")
        no_exception(vm)


def test_gallery_turn_stops_at_the_end(board, kernel_image, gallery_card, tmp_path, need_mtools):
    """A turn two steps longer than the list stops on the last row and
    never wraps. The way back is one step per row."""
    with boot_rom(kernel_image, board, sd=gallery_card) as vm:
        wait_ready(vm)
        controls.down(vm, LIST_ROWS + 1)
        assert wait_count(vm, LIST_END, 2) == [str(LIST_ROWS - 1)] * 2, vm.serial
        rows = [int(s) for s, _ in SEL.findall(vm.serial)]
        assert rows == list(range(1, LIST_ROWS)), rows
        controls.up(vm, LIST_ROWS - 1)
        assert wait_count(vm, SEL, 2 * (LIST_ROWS - 1))[-1] == ("0", "0"), vm.serial
        rows = [int(s) for s, _ in SEL.findall(vm.serial)]
        assert rows[LIST_ROWS - 1:] == list(range(LIST_ROWS - 2, -1, -1)), rows
        assert LIST_END.findall(vm.serial) == [str(LIST_ROWS - 1)] * 2, vm.serial
        no_exception(vm)


def test_gallery_one_turn_of_many_detents(board, kernel_image, gallery_card, need_mtools):
    """One turn event of several detents moves one row per detent, at
    most eight rows per event."""
    with boot_rom(kernel_image, board, sd=gallery_card) as vm:
        wait_ready(vm)
        controls.raw_turn(vm, 3)
        rows = [int(s) for s, _ in wait_count(vm, SEL, 3)]
        assert rows == [1, 2, 3], vm.serial
        controls.raw_turn(vm, 12)
        rows = [int(s) for s, _ in wait_count(vm, SEL, 11)]
        assert rows == list(range(1, 12)), vm.serial
        controls.raw_turn(vm, -12)
        rows = [int(s) for s, _ in wait_count(vm, SEL, 19)]
        assert rows[11:] == list(range(10, 2, -1)), vm.serial
        # The turn of twelve stopped at row 11 by the cap, not at the end.
        controls.up(vm)
        assert wait_count(vm, SEL, 20)[-1][0] == "2", vm.serial
        assert LIST_END.findall(vm.serial) == [], vm.serial
        no_exception(vm)
