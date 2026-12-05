# Building Deitrix

This page is for a person with a Mac or a Linux machine who wants to build a Deitrix card. It needs no knowledge of the code.

Deitrix has run on one real board so far: a Pi Zero W 1.1, on 2026-11-24, at commit `ba21d5a`, with serial only. The steps below for a real card produced a card that booted there. [TESTING.md](TESTING.md#real-hardware) records what that run shows and what it does not.

## Tools

Deitrix needs the same tools as Pip-OS. Pip-OS's [BUILD.md](https://github.com/RobCo-Industries/Pip-OS/blob/98926b10b3b4d8cb0a65ab49a08bf60917b125ef/docs/BUILD.md#tools) and RobCo-Core's [getting started guide](https://github.com/RobCo-Industries/RobCo-Core/blob/0d77e864c6ee4581fc6a31488b211a7f2f74db25/docs/guide/GETTING_STARTED.md#prerequisites) list them. The versions below come from those guides.

| Tool | Version | Used for |
|---|---|---|
| `arm-none-eabi-gcc` and binutils | Any recent release. CI uses Ubuntu 24.04's `gcc-arm-none-eabi`. | The ROM and the kernel |
| GNU make | 3.81 or later | The build |
| git | Any | The sources and the submodules |
| Python 3 with `venv` | 3.9 or later for the build tools. CI uses 3.12. | Sealing the ROM, the content tools, the tests |
| A host C compiler | Any | The host tests |
| `qemu-system-arm` and `qemu-system-aarch64` | 10.1.x. Ubuntu's packaged QEMU 8.x is too old. | `make run` and the QEMU tests |
| mtools | Any | The card image |

The ROM build itself needs only the ARM compiler, make and Python 3. QEMU and mtools are for the card image, `make run` and the tests.

On macOS with Homebrew:

```sh
brew install arm-none-eabi-gcc qemu mtools python
```

Check what you have:

```sh
arm-none-eabi-gcc --version
qemu-system-arm --version
python3 --version
```

CI runs in RobCo-Core's `robco-ci` container, which holds every tool at the version CI uses. `.github/workflows/ci.yml` pins its tag.

## Get the source

Pip-OS is the only submodule, in `external/pip-os`. RobCo-Core comes inside it, in `external/pip-os/external/robco-core`. Clone with both:

```sh
git clone --recursive https://github.com/RobCo-Industries/Deitrix.git
cd Deitrix
```

In a clone made without `--recursive`, fetch them:

```sh
git submodule update --init --recursive
```

## Build the ROM

```sh
make
```

This writes `build/ROM1.ROM`, the Deitrix ROM sealed by the Pip-OS SDK, and `build/holo/CULVERT.HTP`, the Culvert holotape. It takes a few seconds. Other files in `build/`:

| Path | What it is |
|---|---|
| `build/ROM1.ROM` | The ROM. It goes on the card as `PIPBOY/ROM1.ROM`. |
| `build/ROM1.elf`, `build/ROM1.map` | The linked program and its map, for debugging |
| `build/gen/icons.c` | The icons, made from `assets/*.pbm` |
| `build/card/` | The card tree, from `make card-tree` |
| `build/pcm/` | The two generated radio tracks |
| `build/holo/CULVERT.HTP` | The Culvert holotape. It goes on the card as `PIPBOY/HOLO/CULVERT.HTP`. |
| `build/pipos/` | The Pip-OS kernel and the card image |

The SDK's guide is Pip-OS's [ROM_DEVELOPMENT.md](https://github.com/RobCo-Industries/Pip-OS/blob/98926b10b3b4d8cb0a65ab49a08bf60917b125ef/docs/ROM_DEVELOPMENT.md).

## Run it in QEMU

```sh
make run
```

This builds the ROM, the Pip-OS kernel and a card, then boots the card in QEMU on `raspi2b`. The screen goes to a window only with `WINDOW=1`. The serial log goes to the terminal. Type the keys in that terminal:

| Key | Control | Does |
|---|---|---|
| `1` to `5` | Mode selector | Shows the tab at that position: STAT, INV, DATA, MAP, RADIO. It is the only way to another tab. |
| Up, Down | List knob, a turn | Moves up or down, one step per detent, at most eight steps from one turn |
| Enter | List knob, a push | Selects |
| Backspace, or Escape alone | List knob, a long push | Goes back one level. Pip-OS times it: 600 ms unless its `PIPOS.CFG` says else. |
| Left, Right | Submenu wheel | The previous or the next sub-page. After the last comes the first. On a tab with one page it does nothing. In an item's detail, an open note, the clock setter and a place's detail it closes the view and changes the sub-page. With one sub-page it does nothing and the view stays. |
| `[`, `]` | Radio tuner | Tunes the radio on RADIO |
| `-`, `=` | Volume wheel | Pip-OS moves the master volume by 5 per detent. Deitrix shows the level in the footer for 1.5 s and keeps it. |
| `l` | Flashlight button | Pip-OS turns the screen white, and back on. In the light Deitrix drops the list knob, its push, the submenu wheel and the tuner. |
| `p` | Power button, a short press | Pip-OS turns the screen off, and back on. Off, Deitrix stops every sound, writes its saves and sleeps. |
| `P` | Power button, held | Pip-OS halts with no warning to Deitrix. A change reaches the card 2 s after it is made, before the built-in 3 s hold ends, so only a change made during the hold is lost. A shorter `[input] power_hold_ms` can lose more. |
| Ctrl-A, then x | | Quits QEMU |

These are the development keys of Pip-OS, see its [development keys](https://github.com/RobCo-Industries/Pip-OS/blob/98926b10b3b4d8cb0a65ab49a08bf60917b125ef/docs/TESTING.md#development-keys). No key repeats. The submenu wheel never changes the tab.

```sh
make run BOARD=raspi0 WINDOW=1
```

`BOARD` picks the board: `raspi0`, `raspi1ap`, `raspi2b` or `raspi3b`. [USER_MANUAL.md](USER_MANUAL.md) explains what each tab does.

## Build a card image

```sh
make sdimage
```

This writes `build/pipos/sd.img`, a 64 MiB FAT32 image for QEMU:

| Path on the card | From |
|---|---|
| `PIPOS.IMG`, `config.txt` | The Pip-OS kernel and its boot config |
| `PIPBOY/PIPOS.CFG` | Pip-OS's sample settings, green scheme |
| `PIPBOY/ROM1.ROM` | `build/ROM1.ROM` |
| `PIPBOY/HOLO/CULVERT.HTP` | `build/holo/CULVERT.HTP`, through Pip-OS's `TAPE=` list |
| `PIPBOY/VERSIONS.TXT` | The file `CARD_NOTE` names, only when it is set |
| everything else | `build/card/`, copied to the card root |

`build/card/` is `content/` plus `PIPBOY/DATA/RADIO/HEARTH.PCM` and `DRIFT.PCM`. `tools/mkpcm.py` generates the two tracks into `build/pcm/`, 250 KiB each, so git does not hold them. `tools/mkpcm.py --list` names them, and each one is its own make target. A track is made again when it is missing or when `tools/mkpcm.py` changes. The copy of `content/` runs every time. `tools/check_content.py` then checks `build/card/`, so a station whose file is missing stops `sdimage`, `run` and `bootdir`.

`make sdimage CARD_NOTE=<file>` copies that file into `build/card/` as `PIPBOY/VERSIONS.TXT`, so it reaches the card. `run` and `bootdir` take it too. Without `CARD_NOTE` a new card holds no such file. A `bootdir` run without `CARD_NOTE` into a folder that got the note from an earlier run stops and names the file, like any file of an earlier run. `CLEAN=1` removes it. A `CARD_NOTE` that names no file stops the build. The ROM and the kernel never list `PIPBOY/` itself, only folders under it such as `PIPBOY/DATA`, `PIPBOY/HOLO` and `PIPBOY/SAVE`, so the file changes nothing on screen.

To put a file on the card, add it under `content/` at the path it should have. [CONTENT.md](CONTENT.md) lists the files Deitrix reads and their formats.

## Holotapes

A holotape is a program Deitrix runs from DATA, TAPES. Each one lives in its own folder under `holotapes/`, with a Makefile that includes the SDK's `pipos-app.mk` with `KIND := holotape`. The only one today is Culvert, in `holotapes/culvert/`.

```sh
make holotapes
```

This builds `build/holo/CULVERT.HTP`. `make` builds it too, with the ROM.

Culvert's folder also holds `CULVERT.robco`, the same project for RobCo Studio, as RobCo-Core's [STUDIO_PROJECT.md](https://github.com/RobCo-Industries/RobCo-Core/blob/0d77e864c6ee4581fc6a31488b211a7f2f74db25/docs/spec/STUDIO_PROJECT.md#a-project-that-also-builds-with-a-makefile) asks. Its keys equal the Makefile's `NAME`, `TITLE`, `VERSION`, `ICON`, `SUBTYPE`, `ABI` and `SRCS`, with the sources in the Makefile's order. Change both files in one commit. Studio's manifest reader accepts the file. No Studio build of Culvert has run yet, so nobody has compared its tape with the Makefile's.

Deitrix's Makefile lists the tapes in `TAPES` and passes them to Pip-OS as `TAPE=build/holo/CULVERT.HTP`. Pip-OS copies every file of that list to `PIPBOY/HOLO/` under its own name. So `make sdimage`, `make run` and `make bootdir` all put Culvert on the card, and Pip-OS's example tape is not there. To add a tape, give it a folder under `holotapes/`, then add its build and its `.HTP` file to the `holotapes` goal and to `TAPES`. Pip-OS's [BUILD.md](https://github.com/RobCo-Industries/Pip-OS/blob/98926b10b3b4d8cb0a65ab49a08bf60917b125ef/docs/BUILD.md) gives the rules for `TAPE`: names end in `.HTP`, and two names may not differ only in case.

To put a tape on a card by hand, copy its `.HTP` file to the card's `/PIPBOY/HOLO/` folder.

To make an audio item by hand, wrap a raw sound with RobCo-Core's tool:

```sh
python3 external/pip-os/external/robco-core/tools/rimg.py data SOUND.U8 -o VOICE.HTP --kind audio --name VOICE --title "Field recording"
```

Add `--rate 37500` for the higher rate, and `--loop` for an item that starts again at its end. The input is raw unsigned 8-bit mono at that rate, 8000 Hz without `--rate`. The tool converts nothing. One minute is 480000 bytes at 8000 Hz and 2250000 bytes at 37500 Hz. Copy the item to `/PIPBOY/HOLO/` on the card, or to the root of a tape.

To make a tape with several items, copy the items to the root of the slot card. A label then names the item that starts by itself, the title of the tape and the order of its list. Write the label as INI text in `LABEL.INI` and build it with the same tool:

```sh
python3 external/pip-os/external/robco-core/tools/rimg.py data LABEL.INI -o TAPE.HTP --kind label --name TAPE --title "Field journal"
```

The label holds three keys: `version = 1` before any section, `start` in `[tape]` for the item that starts by itself, and `1` to `31` in `[items]` for the order of the list. RobCo-Core's [IMAGE_FORMAT.md](https://github.com/RobCo-Industries/RobCo-Core/blob/0d77e864c6ee4581fc6a31488b211a7f2f74db25/docs/spec/IMAGE_FORMAT.md#the-label-of-a-tape) gives the rules. The file name `TAPE.HTP` is fixed. Copy it to the root of the tape beside the items.

## Put it on a real card

This follows Pip-OS's [A real card](https://github.com/RobCo-Industries/Pip-OS/blob/98926b10b3b4d8cb0a65ab49a08bf60917b125ef/docs/BUILD.md#a-real-card). These steps, with the Mac commands below, produced a card that booted Deitrix on a Pi Zero W 1.1 on 2026-11-24. No other board and no other host has been tried. See [TESTING.md](TESTING.md#real-hardware).

```sh
make bootdir DIR=card
```

This writes the files of the card into the folder `card/`: the Raspberry Pi firmware, `PIPOS.IMG`, `config.txt`, `PIPBOY/PIPOS.CFG`, `PIPBOY/ROM1.ROM`, the holotapes in `PIPBOY/HOLO/` and the card tree. It never writes a device.

1. Format the SD card as FAT32.
2. Copy everything in `card/` to the card.
3. Put the card in the board and power it on.

On a Mac, these commands made the card that booted. Replace `diskN` with the card's disk and `card` with your folder.

```sh
diskutil list
# ERASES THE WHOLE DISK diskN. Check the disk number above first.
diskutil eraseDisk FAT32 ROBCO MBRFormat /dev/diskN
cp -RX card/. /Volumes/ROBCO/
diskutil eject /dev/diskN
```

`cp -RX` copies without the macOS extended attributes. macOS can still write side files named `._*` on a FAT32 card. Pip-OS skips them, and hidden and system files, when it counts and lists the holotapes and the notes. The card that booted was also cleaned with `dot_clean -m`, since the Pip-OS of that run did not skip them yet.

The firmware comes from the network. `FIRMWARE=0` leaves it out, so the command needs no network. You then copy the firmware yourself.

`bootdir` keeps a `PIPBOY/PIPOS.CFG` that is already in the folder. It writes `BOOTDIR.LST`, the list of files it wrote. Running it again into the same folder can stop and list old files. Use a new folder, or `CLEAN=1` to remove the files an earlier run wrote. Pip-OS's [Running bootdir again](https://github.com/RobCo-Industries/Pip-OS/blob/98926b10b3b4d8cb0a65ab49a08bf60917b125ef/docs/BUILD.md#running-bootdir-again) gives every rule.

## Make targets

| Target | What it does |
|---|---|
| `make`, `make all` | Builds `build/ROM1.ROM` and the holotapes with the SDK |
| `make holotapes` | Builds the holotapes only: `build/holo/CULVERT.HTP` |
| `make run` | Builds the card and boots it in QEMU on this terminal |
| `make sdimage` | Builds the card image, `build/pipos/sd.img` |
| `make bootdir DIR=<path>` | Writes the files of a real card into a folder |
| `make kernel` | Builds the Pip-OS kernel into `build/pipos/pipos.img` |
| `make card-tree` | `build/card/`: a fresh copy of `content/` plus the PCM tracks from `tools/mkpcm.py`, kept in `build/pcm/`. Then `tools/check_content.py` checks it, and any problem stops the build. `sdimage`, `run`, `bootdir` and `check-content` run it first. |
| `make check-content` | `tools/check_content.py` on `content/`, where the generated tracks may be missing, and on `build/card/`, where they must be there |
| `make check-pins` | The CI pins and the commit links in the docs match the submodules, after `check-workflows` |
| `make check-workflows` | RobCo-Core's `tools/check_workflow_exprs.py` on every workflow file: no `${{ }}` in a script, every action and reusable workflow pinned by a full commit |
| `make weep-table` | Writes `src/services/weep_table.c` and `.h` again from `tools/weep_params.json`. Commit them |
| `make sfx-table` | Writes `src/services/sfx_table.c` and `.h` again from `assets/sfx/sfx_models.json` with RobCo-Core's `tools/sfx_table.py`. Commit them. A stamp in `build/gen/` runs the tool's `--check` before the table builds, so `make`, `make sdimage`, `make run` and `make test-host` stop on a stale table |
| `make weep-table-check` | Fails when the committed weep table is stale. `make` and `make test-host` run it first |
| `make boot-sound` | Boots the card in QEMU with the system sound on and writes `build/boot_sound.wav`, the whole boot and the weep. See [TESTING.md](TESTING.md#the-boot-sound-preview) |
| `make sfx-preview` | Boots the card in QEMU with "UI sounds" on Full, drives a session and writes `build/sfx_preview.wav`. See [TESTING.md](TESTING.md#the-session-sound-preview) |
| `make levels-preview` | Drives seven sessions in QEMU at set sound levels and writes `build/levels_preview/levels-*.wav`. `make levels-preview-<name>` writes one: `before`, `default`, `radio-20`, `radio-40`, `games-40`, `games-70` or `sweep`. See [TESTING.md](TESTING.md#the-sound-level-previews) |
| `make check-format` | No unchecked C library string writer in `src/` or `tests/host/` |
| `make tools-test` | The tests in `tests/tools/`, with Python's `unittest` |
| `make test-host` | The C host unit tests, `weep-table-check`, `check-format`, `check-pins`, the `check-pins` wiring test, the `pbm2c.py` test, `check-content`, `tools-test` and the card check |
| `make test-target` | The QEMU tests |
| `make test` | `test-host`, then `test-target` |
| `make gallery` | `build/gallery/`: the widget gallery, a test-only ROM, and its card |
| `make venv` | `.venv/` with the Python packages the QEMU tests need |
| `make clean` | Removes `build/` |

[TESTING.md](TESTING.md) describes every test target and what each test checks.

## Variables

| Variable | Default | Meaning |
|---|---|---|
| `BUILD` | `build` | Output folder |
| `BOARD` | `all` | QEMU board for `test` and `run`: `raspi0`, `raspi1ap`, `raspi2b`, `raspi3b` or `all`. `run` takes `raspi2b` for `all`. |
| `WINDOW` | unset | `WINDOW=1` makes `run` open the display window |
| `DIR` | unset | The folder for `bootdir` |
| `FIRMWARE` | unset | `FIRMWARE=0` makes `bootdir` leave out the Raspberry Pi firmware |
| `CLEAN` | unset | `CLEAN=1` makes `bootdir` remove the files an earlier `bootdir` run wrote |
| `CI` | unset | `CI=1` turns compiler warnings into errors |
| `PYTHON` | `python3` | Python 3.9 or later, for the SDK and the content tools. They use the standard library only. |
| `CONTENT` | `content` | The content tree `card-tree` copies and `check-content` checks |
| `CARD_NOTE` | unset | A file `card-tree` copies to `PIPBOY/VERSIONS.TXT`, so `sdimage`, `run` and `bootdir` put it on the card |

## How the targets reuse Pip-OS

- `all` includes the SDK's `pipos-app.mk` with `KIND=rom`, `NAME=DEITRIX` and `TITLE=Deitrix`.
- `test-host` includes RobCo-Core's `mk/host.mk` for the C tests.
- `kernel`, `sdimage`, `run` and `bootdir` call the same targets in Pip-OS's Makefile, with `BUILD=build/pipos`. This is the interface of Pip-OS's [Using Pip-OS from another repository](https://github.com/RobCo-Industries/Pip-OS/blob/98926b10b3b4d8cb0a65ab49a08bf60917b125ef/docs/ROM_DEVELOPMENT.md#using-pip-os-from-another-repository).
- `sdimage`, `run` and `bootdir` pass `ROM=build/ROM1.ROM`, `TAPE=build/holo/CULVERT.HTP` and `CARD_DIR=build/card`. `bootdir` also passes `DIR`, `FIRMWARE` and `CLEAN`. Pip-OS writes the same files to the card and to the folder.
- Pip-OS checks the staged card. Two paths that differ only in case stop the build, and a name longer than 8.3 gets a warning. `tools/check_content.py` already refuses any name under `PIPBOY/DATA/` that is not upper-case 8.3, so the Deitrix content passes with no warning.
- `check-pins` runs RobCo-Core's `tools/check_pins.sh` on the CI workflow, then its `tools/check_doc_links.sh` twice: once with `--repo RobCo-Industries/Pip-OS` for `external/pip-os`, once for the RobCo-Core inside it.

## Common build errors

| Message | Cause | What to do |
|---|---|---|
| `external/pip-os is empty: run git submodule update --init --recursive.  Stop.` | The clone has no submodules | Run `git submodule update --init --recursive` |
| `arm-none-eabi-gcc: No such file or directory` | The ARM compiler is not installed or not on `PATH` | Install it, see [Tools](#tools) |
| `nopython: Command not found`, then `tools/mkpcm.py --list printed no tracks.  Stop.` | `PYTHON` names a program that does not exist. `nopython` stands for the name you gave. | Install Python 3, or pass `PYTHON=` with a working one |
| `DIR is not set: make bootdir DIR=<path>.  Stop.` | `make bootdir` without a folder | Pass `DIR=<path>` |
| `run make gallery.  Stop.` | `make gallery-card` called by hand | Run `make gallery` |
| A `check_content.py` line such as `build/card/PIPBOY/DATA/ITEMS.INI:12: ...`, then a make error | A content file breaks a rule | Fix the line it names. [CONTENT.md](CONTENT.md) gives the rules. |
| `bootdir` stops and lists files | The folder holds files from an earlier run | Use a new folder, or add `CLEAN=1` |
