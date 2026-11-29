"""Compares two screenshots and says where they differ.

    .venv/bin/python tests/tools/golden_diff.py [--allow REGION]... OLD.png NEW.png

REGION is a band name or a box x0,y0,x1,y1 in picture pixels, right and
bottom edges left out. The bands are for a whole 640x480 screenshot, the
320x240 screen doubled, from src/ui/ui.h and src/ui/subtabs.h.

Exit 0 when no changed pixel lies outside the allowed regions, 1 when
one does, 2 on bad arguments, a file it cannot read, two sizes, or a
band name for a picture that is not 640x480. It needs Pillow.
"""

import argparse
import sys

from PIL import Image

SIZE = (640, 480)
BANDS = {"header": (0, 0, 640, 44), "subtabs": (0, 44, 640, 84),
         "body": (0, 44, 640, 430), "footer": (0, 430, 640, 480)}


def region(text, size):
    """The box of a band name or of "x0,y0,x1,y1". ValueError when it is neither,
    or a band name for a size that is not 640x480."""
    if text in BANDS:
        if tuple(size) != SIZE:
            raise ValueError(f"band {text} needs a 640x480 picture, not {size[0]}x{size[1]}")
        return BANDS[text]
    parts = text.split(",")
    if len(parts) != 4:
        raise ValueError(f"not a band or a box: {text!r}")
    try:
        return tuple(int(p) for p in parts)
    except ValueError:
        raise ValueError(f"not a band or a box: {text!r}") from None


def _inside(x, y, box):
    return box[0] <= x < box[2] and box[1] <= y < box[3]


def compare(old, new, allowed=()):
    """old and new are Pillow images of one size. Returns (changed, outside, box):
    the pixels that differ, those outside every allowed box, and the box around
    the outside ones, or None."""
    width = old.size[0]
    a = old.convert("RGB").tobytes()
    b = new.convert("RGB").tobytes()
    changed = []
    for i in range(0, len(a), 3):
        if a[i:i + 3] != b[i:i + 3]:
            changed.append(((i // 3) % width, (i // 3) // width))
    outside = [p for p in changed if not any(_inside(*p, box) for box in allowed)]
    box = None
    if outside:
        xs = [p[0] for p in outside]
        ys = [p[1] for p in outside]
        box = (min(xs), min(ys), max(xs) + 1, max(ys) + 1)
    return changed, outside, box


class _Parser(argparse.ArgumentParser):
    def error(self, message):
        raise ValueError(message)


def main(argv=None):
    """Returns the exit code."""
    parser = _Parser(description="Compare two screenshots by region.")
    parser.add_argument("--allow", action="append", default=[], metavar="REGION")
    parser.add_argument("old")
    parser.add_argument("new")
    try:
        args = parser.parse_args(argv)
        with Image.open(args.old) as o, Image.open(args.new) as n:
            old = o.copy()
            new = n.copy()
        if old.size != new.size:
            raise ValueError(f"sizes differ: {old.size} and {new.size}")
        allowed = [region(r, old.size) for r in args.allow]
    except (ValueError, OSError) as e:
        print(f"golden_diff: {e}", file=sys.stderr)
        return 2
    changed, outside, box = compare(old, new, allowed)
    print(f"size {old.size[0]}x{old.size[1]}")
    print(f"changed {len(changed)}")
    if old.size == SIZE:
        for name, b in BANDS.items():
            print(f"  {name} {sum(1 for p in changed if _inside(*p, b))}")
    print(f"outside allowed {len(outside)}")
    if box:
        print("box x0,y0,x1,y1 {},{},{},{}".format(*box))
    return 1 if outside else 0


if __name__ == "__main__":
    sys.exit(main())
