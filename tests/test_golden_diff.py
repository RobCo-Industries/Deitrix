"""golden_diff: a change of screenshot is checked band by band.

The tool lives in tests/tools but needs Pillow, so its tests run here
under pytest and .venv, not under make tools-test.
"""

import os
import re
import subprocess
import sys

from PIL import Image

from pipos_testing import minimal_env

TESTS = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(TESTS)
TOOL = os.path.join(TESTS, "tools", "golden_diff.py")
sys.path.insert(0, os.path.join(TESTS, "tools"))

import golden_diff  # noqa: E402


def picture(tmp_path, name, changes=(), size=(640, 480), mode="RGB"):
    img = Image.new("RGB", size, (0, 40, 0))
    for x, y in changes:
        img.putpixel((x, y), (0, 255, 0))
    if mode != "RGB":
        img = img.convert(mode, palette=Image.Palette.ADAPTIVE, colors=4)
    path = tmp_path / name
    img.save(path)
    return str(path)


def run(*argv):
    return golden_diff.main([str(a) for a in argv])


def test_equal_pictures(tmp_path, capsys):
    a = picture(tmp_path, "a.png")
    assert run(a, a) == 0
    assert "changed 0" in capsys.readouterr().out


def test_allow_header(tmp_path):
    a = picture(tmp_path, "a.png")
    b = picture(tmp_path, "b.png", [(5, 10)])
    assert run(a, b) == 1
    assert run("--allow", "header", a, b) == 0


def test_change_outside_is_named(tmp_path, capsys):
    a = picture(tmp_path, "a.png")
    b = picture(tmp_path, "b.png", [(7, 200)])
    assert run("--allow", "header", a, b) == 1
    out = capsys.readouterr().out
    assert "outside allowed 1" in out
    assert "box x0,y0,x1,y1 7,200,8,201" in out


def test_header_edge(tmp_path):
    a = picture(tmp_path, "a.png")
    assert run("--allow", "header", a, picture(tmp_path, "b.png", [(0, 43)])) == 0
    assert run("--allow", "header", a, picture(tmp_path, "c.png", [(0, 44)])) == 1


def test_allows_add_up(tmp_path):
    a = picture(tmp_path, "a.png")
    b = picture(tmp_path, "b.png", [(1, 10), (1, 440)])
    assert run("--allow", "header", "--allow", "footer", a, b) == 0
    assert run("--allow", "header", a, b) == 1
    assert run("--allow", "footer", a, b) == 1


def test_box_leaves_out_the_right_edge(tmp_path):
    a = picture(tmp_path, "a.png")
    assert run("--allow", "10,10,20,20", a, picture(tmp_path, "b.png", [(19, 15)])) == 0
    assert run("--allow", "10,10,20,20", a, picture(tmp_path, "c.png", [(20, 15)])) == 1


def test_bands_follow_the_headers():
    src = ""
    for name in ("ui.h", "subtabs.h"):
        with open(os.path.join(ROOT, "src", "ui", name)) as f:
            src += f.read()
    v = {m[1]: int(m[2]) for m in re.finditer(r"#define (DX_\w+)\s+(\d+)\b", src)}
    top = v["DX_BODY_TOP"] * 2
    assert golden_diff.BANDS == {
        "header": (0, 0, 640, (v["DX_HEADER_RULE"] + 1) * 2),
        "subtabs": (0, top, 640, top + v["DX_SUBTABS_H"] * 2),
        "body": (0, top, 640, (v["DX_BODY_BOTTOM"] + 1) * 2),
        "footer": (0, v["DX_FOOTER_RULE"] * 2, 640, 480),
    }


def test_bad_input_exits_2(tmp_path):
    a = picture(tmp_path, "a.png")
    assert run(a, picture(tmp_path, "b.png", size=(320, 240))) == 2
    small = picture(tmp_path, "s.png", size=(88, 42))
    assert run("--allow", "header", small, small) == 2
    assert run("--allow", "nonsense", a, a) == 2
    assert run(a, tmp_path / "missing.png") == 2


def test_palette_equals_rgb(tmp_path):
    a = picture(tmp_path, "a.png", [(3, 3)])
    b = picture(tmp_path, "b.png", [(3, 3)], mode="P")
    with Image.open(b) as img:
        assert img.mode == "P"
    assert run(a, b) == 0


def test_a_golden_against_itself(capsys):
    stat = os.path.join(TESTS, "golden", "stat.png")
    assert run(stat, stat) == 0
    assert "size 640x480" in capsys.readouterr().out


def test_command_line_exit_code(tmp_path):
    a = picture(tmp_path, "a.png")
    b = picture(tmp_path, "b.png", [(1, 1)])
    r = subprocess.run([sys.executable, TOOL, a, b], env=minimal_env(),
                       capture_output=True, text=True)
    assert r.returncode == golden_diff.main([a, b]) == 1, r.stderr
