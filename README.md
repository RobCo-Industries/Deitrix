# Deitrix

Deitrix is the user environment of a wrist computer, the ROM that [Pip-OS](https://github.com/RobCo-Industries/Pip-OS) loads from `/PIPBOY/ROM1.ROM` on the SD card. It runs in user mode and reaches the screen, the controls and the clock only through Pip-OS system calls. It is built with the Pip-OS SDK alone, as any third-party ROM would be.

## Status

Deitrix has a UI framework, a data model, five tabs and one holotape game. It boots on Pip-OS in QEMU. On 2026-11-24 it also booted on a Pi Zero W 1.1, with keys sent over serial and no screen, speaker, buttons or dial wired. A second power-on loaded the saved settings and ran Culvert until Quit. The picture, the sound, the controls of the new layout and every other board are still not tried, and nobody has listened to the radio yet: QEMU only prints an audio trace. See [TESTING.md](docs/TESTING.md#real-hardware).

Every frame shows a tab bar with STAT, INV, DATA, MAP and RADIO, the time as `HH:MM` in UTC or `--:--`, the active tab's body, and a key hint at the bottom. A `!` left of the clock says changes have not reached the card for 12 s.

- STAT: the owner and gauges, the attributes, and the device data with the uptime.
- INV: the items of ITEMS.INI by category, a detail per item, and counts and marks kept in INV.SAV.
- DATA: the notes, the TAPES list that runs programs and plays recordings, the clock with a time setter, and SETTINGS with the audio page: the volume, the four sound levels and UI sounds. With Pip-OS ABI 1.4 and a holotape slot, TAPES follows the slot card as it goes in and out, and the footer says what changed. A tape that goes in starts its item by itself, or shows its list. The slot is tested in QEMU with Pip-OS's RAM card backend only: no board has a slot yet.
- MAP: the local and world maps with their places, and a detail per place.
- RADIO: the stations of RADIO.INI and what plays now. The last station is kept in DEITRIX.SAV.
- Culvert: a pipe-turning puzzle holotape with generated levels, on the card as `PIPBOY/HOLO/CULVERT.HTP`.

Every tab follows one rule for a turn of several detents, one footer hint style and one layout grid. [docs/USER_MANUAL.md](docs/USER_MANUAL.md) shows each screen. [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) explains the code.

## Build

```sh
git clone --recursive https://github.com/RobCo-Industries/Deitrix.git
cd Deitrix
make
```

`make` writes `build/ROM1.ROM` and the Culvert holotape, `build/holo/CULVERT.HTP`. The tools are the same as for Pip-OS: see [docs/BUILD.md](docs/BUILD.md).

## Run in QEMU

```sh
make run
```

This builds the Pip-OS kernel and a card with Deitrix, then boots it in QEMU on `raspi2b`. `BOARD=raspi0` picks another board. `WINDOW=1` opens the display window. Type the keys in the terminal that runs `make run`:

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

These are the development keys of Pip-OS. No key repeats. Pip-OS 0.1.0 reports ABI 1.0, and STAT's ABOUT page shows both. On a board, the four encoders sit on GPIO, and the mode selector and the two buttons sit on the control expander. None of it is tried on hardware. QEMU has no control expander, so Deitrix opens the saved tab at start and logs `mode=absent`.

## Test

```sh
make test-host     # host unit tests, tool tests, pin, content and card checks
make test          # the above, then the QEMU tests on four boards
make test BOARD=raspi0
```

See [docs/TESTING.md](docs/TESTING.md).

## Documentation

- [docs/USER_MANUAL.md](docs/USER_MANUAL.md): how to use the device, tab by tab, with troubleshooting.
- [docs/BUILD.md](docs/BUILD.md): tools, make targets and variables, building and writing a card.
- [docs/CONTENT.md](docs/CONTENT.md): content files, tunes, PCM tracks and saves.
- [docs/ASSETS.md](docs/ASSETS.md): every asset, where it comes from and its licence.
- [docs/CULVERT.md](docs/CULVERT.md): the Culvert holotape, how to play it.
- [docs/TESTING.md](docs/TESTING.md): test layers, goldens.
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): source layout and main loop.
- [CONTRIBUTING.md](CONTRIBUTING.md): how to contribute.
- [CHANGELOG.md](CHANGELOG.md): what changed.

## Assets

All artwork, sounds, music, maps and text in this repo are original. Nothing is copied from the Fallout games. The text font comes from Pip-OS: see [docs/ASSETS.md](docs/ASSETS.md).

## Licence

MIT. See [LICENSE](LICENSE).
