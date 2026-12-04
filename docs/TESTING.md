# Testing

## Layers

| Layer | Command | What it covers |
|---|---|---|
| Host unit tests | `make test-host` | Pure code in `src/model/`, `src/ui/`, `src/screens/`, `src/services/`, the content loader and the app shell, against a fake platform; `tools/pbm2c.py` |
| Pin checks | `make check-pins`, part of `test-host` | The workflow guard of `make check-workflows`, the CI workflow pins and the commit links in the docs |
| Environment guard | `tests/test_env_hygiene.py`, part of `test-target` | No test or tool copies `os.environ` |
| Input verbs and screenshot diff | `tests/test_controls.py` and `tests/test_golden_diff.py`, part of `test-target` | The verbs of `tests/controls.py` send the commands they name, `raw_volume` sends `dial 3 <n>`, `light` and `power` send `key light` and `key power`, no test file sends raw input or imports `volume`, `light` or `power` from `pipos_testing`, `back` waits for the hold time, and `tests/tools/golden_diff.py` compares two screenshots by region. Neither boots QEMU |
| Content check | `make check-content`, part of `test-host` | `build/card/` follows [CONTENT.md](CONTENT.md) |
| Tool tests | `make tools-test`, part of `test-host` | `tools/check_content.py`, `tools/tun2notes.py`, `tools/mkpcm.py`, `tools/mkweep.py`, the workflow guard and the sound effect tables: `--check --full`, `sfx_check.py` on the dumped tables, and the stale check on the paths of `make`, `make sdimage` and `make run` |
| Weep table check | `make weep-table-check`, part of `all` and `test-host` | `src/services/weep_table.c` and `.h` match what `tools/mkweep.py` writes |
| Sound table check | `build/gen/sfx_table.ok`, before the table's object and the host tests | `src/services/sfx_table.c` and `.h` match `assets/sfx/sfx_models.json` and the tool's revision |
| Card check | `make sdimage-test`, part of `test-host` | The card holds the ROM, the kernel, `PIPOS.CFG` and every file of `build/card/` with the same bytes; `build/card/` holds every file of `content/` and both PCM tracks |
| QEMU tests | `make test-target` | The ROM and the widget gallery on Pip-OS on `raspi0`, `raspi1ap`, `raspi2b` and `raspi3b`; the holotape slot on Pip-OS's test kernel |

`make test` runs `test-host`, then `test-target`. `BOARD=raspi0` limits the QEMU tests to one board.

## Host tests

Each `tests/host/test_<name>.c` builds into one program with RobCo-Core's `mk/host.mk`: `-Werror`, AddressSanitizer and UndefinedBehaviorSanitizer when the compiler has them. Every program links all of `src/` except `src/platform/`, the generated `build/gen/icons.c`, `tests/host/fake_platform.c` and RobCo-Core's `src/lib/`, which holds the `ini.c` and `crc32.c` that libpip wraps. The fake records draw calls, log lines, tones and audio calls, and plays back scripted events, clock readings and ticks. Tests queue input through the fake's verbs, which say what a test does to the device. `fake_tap()` taps a control and queues the events Pip-OS sends for it: UP and DOWN one list knob event of -1 or 1, PAGE_PREV and PAGE_NEXT one submenu wheel event, SELECT a press, a release and a click, BACK a press, a long push and a release. `fake_tab()` moves the mode selector to a tab's position: it sets the fake's `mode` at once and queues one mode event, so two moves queued before a step land once, on the last. `fake_mode()` does the same for any position. `fake_turn()` sends one turn of a given dial with its signed detents, and `fake_burst()` fills the queue. `fake_wheel()` turns the volume wheel as Pip-OS does: it moves the fake's master by 5 per detent, keeps it in 0 to 100, and queues one system event with the new level, at a limit too. `fake_light()` presses the flashlight button as Pip-OS handles it: the fake's `screen` goes to on from the light and to the light from on and from off, and one screen event with the new state is queued. `fake_power()` clicks the power button: `screen` goes to on from off and to off from on and from the light, and one screen event with the new state is queued. `fake_reset()` sets `screen` to on. The fake's `mode` field is what `dx_plat_mode()` answers. `fake_reset()` sets it to `DX_MODE_ABSENT`, as on a kernel with no selector. A test of a turn of several detents builds the UI events, a fresh one and its further detents, and routes them with `dx_app_route()`, or sends one turn with `fake_turn()`. It can also move its clock and tick counter forward at each `present`, to play a slow draw. It holds an in-memory card, a save store that can fail on purpose, and one audio voice that plays against its tick counter: a queued sample takes over when the one before ends. `fake_add_item()` puts a data item on the card, at `tape:/` or under `/PIPBOY/HOLO/`, and its row in the listing. Its payload is a byte pattern, and its CRC field holds the CRC-32 of the file. `dx_plat_holo_open()` looks on the tape first, then on the boot card, and `dx_plat_file_seek()` moves a handle. `fake_tape_pull()` makes every handle of a tape file dead, drops the slot rows and adds the removed bit to the slot events. `fake_tape_insert()` adds the inserted bit. `fake_item_seal()` writes the CRC field of an item again after a test changed it, and `fake_add_label()` puts the label `TAPE.HTP` of a tape on the card with its INI text, sealed. A dead handle answers `DX_ENODEV` to a read and a seek until it is closed. The fake counts the opens and the seeks.

`tests/host/gen_expect.py` writes `build/gen/expect.h` before the host tests build. It holds the notes `tools/tun2notes.py` makes of each sample tune and of about 50 edge cases, or the line of the error. It also holds every broken tree of `tests/tools/test_check_content.py`, as the files each one changes.

### Leaks

CI runs LeakSanitizer with GCC's AddressSanitizer; Apple clang on macOS does not. So the tests allocate only through `fake_alloc()` and `fake_free()`, which count live blocks, and the fake owns every card file it loads or is handed with `fake_add_owned()`. Each test program ends with `fake_reset()` and fails, with the count, when a block is still live; `make check-format` fails on a direct `malloc`, `calloc`, `realloc`, `strdup` or `free` in `tests/host/` outside `fake_platform.c`.

### Formatted writes

CI builds the host tests with GCC and `-Werror`. GCC's `-Wformat-truncation` fails a `snprintf` whose output may not fit and whose result is unused. Apple clang does not run that analysis, so such a call passes locally and fails in CI.

The rule: in `tests/host/`, format with `tfmt()` or `tvfmt()` from `tests/host/tfmt.h`. They work like `snprintf` but stop the test run with a message when the output does not fit. `src/` calls no libc formatter. `make check-format`, part of `make test-host`, fails on a direct `sprintf`, `snprintf`, `vsnprintf`, `vsprintf`, `strcpy`, `strcat`, `strncpy` or `strncat` anywhere else.

For other GCC-only warnings, CI is the check. If a GCC is installed, run `make CI=1 test-host HOST_CC=gcc-15` (use your GCC's name).

| File | Covers |
|---|---|
| `test_mode.c` | `dx_mode_from()`: a read of 0 or more is the position, a failed read is none with `DX_HW_CONTROLS` and absent without it |
| `test_fake.c` | The input verbs: each control's tap gives one UI event, in order, and queues the control events of Pip-OS; a tab move from every tab to every other, two moves queued that land once, a move to the tab shown that changes nothing; a turn keeps its dial and its signed detents; a burst fills the queue and no more; the mode is absent after a reset and its reads count; `fake_mode()` sets the mode at once and queues one mode event; `fake_wheel()` moves the master, stops at both limits, and queues one master event per turn; `fake_light()` goes from on to the light, from the light to on and from off to the light, with one screen event each; `fake_add_item()` builds a data item with its header, data block, payload and CRC field; `fake_add_label()` builds a label whose CRC holds until a payload byte changes and `fake_item_seal()` runs; `dx_plat_holo_open()` looks on the tape first; a seek sets the next read and refuses an offset past the size; a pull kills the handles of the tape alone, and a close frees a dead handle |
| `test_clock.c` | `00:00`, `23:59`, `--:--`, the minute of the day, the wait to the next minute |
| `test_ui.c` | The theme shades, the translation of the list knob, the submenu wheel, the tuner, the push and the mode, and the events it drops, `dx_ui_is_back()`, true for BACK alone, `dx_ui_turn()` for each event with and without `repeat`, the sound for each outcome, a fresh ignored page event or tuner step that denies, the table `Full` picks for every event, result and pair of flags, the INV category change as `tab`, the tones, number text, cut text; a mode event keeps its value as it is, and its sound is MOVE for a tab change and none else |
| `test_frame.c` | The header and footer draw lists, the active-tab block, the tab pad with many tabs, every label left of the clock for 1 to 8 tabs of 1 to 5 letters, the cut labels, the refused tables, the ROM's screen table; the volume indicator at 0, 55 and 100: the rule, the label at x 12, the bar from x 108, the number at the right, all inside the footer band |
| `test_hints.c` | Every footer hint of every state on three cards: the length, the key names `TURN`, `WHEEL`, `TUNER`, `PUSH`, `HOLD` and `MODE`, the two-space separator and the order; the walk reaches every hint of the table in `docs/ARCHITECTURE.md`; the walk on the empty card sees the shell's hint `MODE: change tab`, and a check sees `TURN: move  PUSH: open` on SETTINGS, the hints of a level row and of adjusting it, and the UI sounds row's hint; a check pushes to the clock setter's minute and sees its hint; a check steps down to `Tape autorun` on SETTINGS and sees `TURN: move  PUSH: change`; the rules refuse a bad hint. A real audio item on TAPES for the three hints of its states |
| `test_app.c` | The refused tab tables, one `present` per redraw, the clip around the body, no redraw without a change, the log lines, the wait timeout, the scheme colour, routing of the page events, handled or ignored, an ignored one that denies once, BACK and other events, which do nothing when ignored; `dx_app_input()` routes each detent, plays one deny tone for a wheel turn of three detents on one page, caps a long turn at 8, takes the click and the long push, sets the tab by a mode event, routes each detent of the tuner and denies once for an ignored one, and drops a screen event and an unknown system event; `enter` and `leave`, the hint, `tick` and the wake time, the wait after a slow or a quick draw for the wake time and the minute; services: their ticks, the earliest wake, a tick after each event, the tick wrap, a bad table and a table of seven, the start tab; the mode selector: a mode event sets the tab by position and no screen sees it, the tab shown, a sweep of two positions, no position, no selector, positions past the last tab, page events that never change the tab; the start tab for each read, its line and the notice until the first event; the start with defaults: its line, its notice in the footer, which fits and wins over the notice of the mode selector, and nothing without the flag; the unsaved mark on a failing card, off when it heals, never on a healthy one; the light: its state from each screen event's value, its two log lines, the list controls and a hand-built event dropped with the notice kept, the mode applied with a full frame underneath, the end by the off state, the services ticking, a bad value dropped |
| `test_list.c` | Selection, the ends, the scroll window for every size up to 30 rows, draw lists, the scroll bar, cut labels, the empty message, coordinates inside the area |
| `test_text.c` | Wrap cases with exact breaks, no line past the width, scrolling, a draw list, coordinates inside the area |
| `test_widgets.c` | Gauge clamps and draw lists, one bar rectangle for a group of value texts, a text wider than its column, key and value rows, sub-tabs that wrap at both ends, one sub-tab or none that ignores the wheel, two that swap, the sub-tab draw list, the generated icons |
| `test_vfont.c` | Every glyph inside its cell, no two glyphs alike, the crossed box for unknown characters, filled dots at every size, widths, a draw list |
| `test_profile.c` | One case per PROFILE.INI rule: cuts, clamps, dropped gauges and attributes, the last key wins, ignored files; the sample |
| `test_items.c` | Categories and items, every drop and default, the 64-item limit, the overlay's ranges and change count, the totals and whether a category has a weight; the sample |
| `test_notes.c` | Name order, the first 32, the filter, titles, the body's line ends and control bytes |
| `test_map.c` | Maps, boxes, lines and places with every drop; the fit for wide, tall, one-unit and one-pixel boxes, a sweep, the degenerate cases; the sample |
| `test_radio.c` | Stations and their drops, availability, and the tune parser against `tun2notes.py` note for note and error line for error line |
| `test_tape.c` | The rules of a tape: the visible kinds and their count, the start item of one visible item, of several with and without the label's `start`, an unknown kind that never starts, the label row on the tape alone, the order of the label with gaps, misses, a name twice and boot card rows that stay behind, the parse of the label with `version` before any section and the last value of a repeated key, bad text, the keys of `[items]` and long names, the checks of the data block with no wrap, the CRC of an item, and the result line of each launch code, `DX_ETIMEDOUT` included, no longer than the longest |
| `test_saves.c` | Both layouts pinned as hex, the settings with the tape autorun off too, an old save that reads with the tape autorun on, round trips of random states with a fixed seed, every bit flipped, every wrong size, fields out of range, record rules, the round trips of `Full` and `Full + hum`, the reason words |
| `test_hum.c` | The hum: each head's length and CRC-32 against the header, each rest's length and CRC-32, the mix rule and its clamp, the head buffer's size; the rest behind the longest head lasts 500 ms or more and longer than a top-up plus a full panel frame; the loudest table plus the hum's peak at most 127; the top-up as a state machine; on the fake audio the first top-up after one period, the parts in turn, a restart when dry, a head and its rest for each table, the plain table on `Full` and before the hum starts, tones and no hum on a saved 3 without the flag, a tone that plays out, the radio that stops the hum and its end that brings it back, the setting turned off, a tape, and the rate of every play in both orders with a radio track |
| `test_sfx.c` | `dx_sfx_weep_allowed()` in every case: UI sounds, the radio, each of the two audio flags; the weep's calls in order, rate 37500, the 5250 bytes with their CRC, the rate before set back, 8000 or 37500; silence with UI sounds off, a missing flag, a failed `sys_info`, a refused rate, a playing radio; one weep after the first frame and none on the next; none on the fake's default kernel; each table's CRC against the header; the loudest one-shot plus the loop's peak at most 127; `dx_sfx_play()` sets 37500, plays and sets the rate back, and stays silent on a missing flag or a refused rate; with `Full` a tab change, a sub-tab move, a row move, a select and a back play `mode`, `tab`, `scroll`, `select` and `highlight`, deny keeps its tone, and the radio blocks all; every event under `Off`, `On` and a saved `Full` without the flag plays today's tones; the row's values with and without the flag; the wait before a tape ends when the status turns 0, at 500 ms, and never starts with no sound; it keeps a mode and a wheel event in order and drops a key and a dial, ends at once on a power off and reads the queue to its end; twelve wheel events keep the newest and the wait goes on; a power off after twelve wheel events is seen; off then on keeps both in order and holds the tape; off then light, light then off and ten screen events ending on off or on after an off hold the tape, the light alone does not, every screen event comes back in order and a full buffer keeps the newest in its last slot; forty mixed events keep the first seven lights in place, then the newest master, the newest light and the newest mode, and the wait lasts the sound; the tuning rule with the status idle at 99 and 100 ms, busy until 110 ms, never idle until the 300 ms limit, and across the wrap |
| `test_sound_kinds.c` | The kind of each start on the fake audio: a tune is radio, also when it starts again; a PCM station's first chunk, its queued chunks and the chunk after an underrun are recordings; after a stop of each station kind a key tone and a table are sfx; the tuner is sfx and the station after it has its own kind; the weep, each of the eight tables, the hum's two parts, a head and its rest are sfx; `tape_start` and `tape_stop` around a launch are sfx; the fake refuses a kind above 3, and a queued sample keeps the kind of the play it joins. The start level: `dx_start_volume()` returns the master and logs no volume call; when the master read fails it logs one volume call of 100 and returns the level before |
| `test_services.c` | The radio: tune replay, PCM chunks with busy answers, the loop join, an underrun, a track played once, stop in every state, a missing file, a read error, volume, the tick wrap. The autosave: the quiet time, the 10 s bound, flush, failed writes and retries, the tick wrap. After a give-up: no more writes on ticks, one attempt per flush, the changes stay unsaved until a write works, a new change retries again, one failing save leaves the other alone, the retries across the tick wrap; the unsaved mark on a failing card, off when it heals, never on a healthy one; the uptime across one and two wraps of `ticks_ms`. The store of the sound levels: none before 2 s of quiet, one at 2 s, one for a burst, one 10 s after the first of steps that go on; `DX_EIO` and `DX_ENOSPC` each retry 5 s later three times with the code in the line, then give up, the mark on at 12 s and off after a store that works, a new step starts again, a flush tries once, the two saves go first and are left alone; nothing when `sys_info` fails. a tab change, a station and the UI sounds setting make none. The master at start: the kernel's master wins, and both saves hold it once when the save differed; nothing when they agree |
| `test_voice.c` | The audio item of the voice service: chunks of one second as a recording at both rates, the end and the way back to the start, pause, resume by a seek, stop, the loop join with its CRC, the place inside a loop, the data block read for the payload, unknown flag bits, every refused item, a station that takes the voice, a station that cannot play, `dx_radio_stop()` as a pause, a second item, the table of 16 places, a pull while it plays and while it is paused, an item of the boot card through a pull, a read error, UI sounds held while it plays, and an underrun |
| `test_stat_fmt.c` | STAT's text helpers: the uptime, the date, the versions, the SoC and the RAM |
| `test_stat.c` | The STAT tab: the name's font size, each sub-tab with a full, a minimal, a missing and a broken profile, the ATTRS scroll, the keys STATUS ignores, the sub-tab kept across tabs, the ABOUT tick, a day of uptime and the tick wrap, every view inside the body, no block live at the end; a turn back of many detents on the first sub-tab goes round the sub-tabs, and a wheel turn of four detents lands one sub-tab on; ABOUT logs on entry and once per uptime minute; the uptime goes on past the wrap |
| `test_inv_fmt.c` | INV's text helpers: weights in grams and kilograms, counts, the item of each row, the summary row, at the limits |
| `test_inv.c` | The INV tab: no ITEMS.INI, a broken file, no category, the first view's draw list, the categories, which wrap, and an empty one, one category that ignores the wheel and an empty one alone with the shell's hint, list moves and ends, the detail, the count at 0 and 999, the mark and the summary, routing through the shell and `leave`, the longest names and most items inside the body; the further detents of SELECT and of BACK open and close once through the shell; a wheel turn of two detents from the detail closes it and pages twice; a list knob detent clockwise adds one to the count and one back takes one, a turn of three through the shell adds three; with one category the wheel keeps the detail open and denies twice; a mode event leaves from the detail and the list shows on the way back |
| `test_data_time.c` | The DATA clock's date helpers: leap years, known dates and their weekdays, every day from 2000 to 2099 against a reference, each setter field's wrap, the day clamp, the texts |
| `test_data.c` | The DATA tab: no notes and a folder error, a note opened and closed, 32 notes with the scroll and the kept selection, a cut and an unreadable note, the note's draw list; no tapes and a list error, the kinds, titles and icon, the launch order and every result line, `DX_ECANCELED` among them, the list after a launch, the radio off with no failure on RADIO afterwards, a failed save that asks for a second press, the same after the autosave gave up, the kinds with a row and the two without one, a hidden item that leaves no gap in the list, a push on an audio, a text or an unknown item that starts nothing with its line and its hint while a program still runs, 32 tapes, the unsaved mark before and after a launch; the clock page and its tick, no clock, PAGE_PREV on NOTES and PAGE_NEXT on CLOCK that land on SETTINGS, the SETTINGS list with its fourth label, its log line, both hints by kernel and a push with a further detent, the `Tape autorun` row with its value, its hint, a push that steps it and counts a change and its log lines, the setter's start, every key in every field, its wraps and clamps, a store that works, fails or is refused, the push that walks the fields and stores on the minute, the long push that steps back and cancels on the year, clockwise that is larger, the wheel that closes the setter and pages, a failed store that stays on the minute; every hint fits the footer; the further detents of SELECT launch a tape once, a push with `repeat` set neither opens the setter, moves its field nor stores, the long push closes the setter once, the further detents of BACK close a note once; the wheel closes a note and pages, one sub-tab per detent; the launch sounds for each setting. With a slot: a card in and out while TAPES shows, the selection on the first row after an insert and kept on its file or its row after a pull, a label's heading and order with a heading row that takes one row of the list, names the label leaves out in folder order, a heading that goes with the tape, a bad label that keeps its title and the folder order, the notice in the footer that takes no key and goes after 3 s, a slot tape that shadows a boot card tape, the result line and second press dropped when the slot tape takes or gives back the row, a slot tape pulled while it runs with its result line, a bad card and a change while MAP shows, the slot words of audio, text and an unknown kind with the two hidden kinds left out, and no call, frame, notice or `SLOT` mark on a kernel without the tape flag. The mode after a tape: one read after a run and none on a card of a data item alone or after a failed save, the tab follows a new position for any result, the tab stays without one, and the slot notice shows over the shell's notice. An audio item on TAPES: play, pause, resume and stop with their lines, words and hints, the now playing line on every row and after a tab move, a result line that wins over it, a launch that pauses it, a bad item, the tick once a second while it plays, the end, a pull with and without the slot event, and a pull on another tab that leaves no line |
| `test_map_view.c` | MAP's pure helpers: the pane fit for the sample maps and at the extremes, a pane too small, a line in pixels, the place cycling, the marker squares, the position text |
| `test_map_screen.c` | The MAP tab through the app shell: the first view, the markers, the place cycle both ways, the detail and the long push back, the wheel that closes the detail and shows the other map on each detent, one map that keeps its detail, the sub-tabs that wrap at both ends, a tab move that leaves the detail, one map with one place, where PAGE_PREV and PAGE_NEXT deny, no places, places without lines, no file, a rejected file, a file without maps, every draw inside the body, the hints, no tick; the further detents of SELECT open once and those of BACK close once |
| `test_data_audio.c` | DATA's audio page: the SETTINGS hint, four reads and no set at open, the 74-character open line, no change on a further detent; six rows in order with their log lines; the draw list under the sub-tab row with Volume, four levels and UI sounds, every point inside the body, a bar at 0 as an outline; the `>` mark and the note line while adjusting; a turn on a row moves and never sets, and stops at both ends; while adjusting steps of 5 from 83 both ways, clockwise up, further detents too, one set per step with the row's kind; at 0 and 100 no set, one deny tone for a fresh step, none for a further detent, no change counted; a turn back of 30 detents never changes the tab; the step's 1400 Hz tone after the set with the row's kind and nothing from the shell, none with UI sounds off, none while a station plays, a tone and not a table on `Full`; the push starts and ends adjusting, the long push ends it and keeps the page, and on a row closes it; the wheel closes the page and pages, one sub-tab per detent; the mode selector closes the page and keeps the values; a failed read opens Volume and UI sounds only and a failed set keeps the row; Volume steps of 5 from 83 on the kernel and the copy, one change per step, refused at 0 and 100 with one deny tone; a step reaches both saves and a refused one neither; the row follows the kernel's master after a wheel turn and a step starts from it; a step onto the copy's value still counts; a push on UI sounds steps 1, 0, 1, or 1, 2, 3, 0 with the two audio flags, a further detent and a turn change nothing; the three hints of the page |
| `test_radio_tab.c` | The RADIO tab: the first view's draw list, start, stop and a switch with the audio calls, the station's kind under what plays, the block through a track's wrap and end, a station with nothing to play, the further detents of SELECT that start and stop once, PAGE_PREV and PAGE_NEXT that do nothing on a station, change no setting and deny, the cursor at the last station, no file with every event ignored and no setting changed, the shell's hint with no stations, the cursor on the stations only with one deny tone past the last and no setting drawn, a broken file, every draw inside the body; a turn back of many detents does nothing on a station; on `Full` the station waits for the tuner to end or the 300 ms limit, and a file gone before the delayed start logs `deitrix: radio cannot play` and ends as an immediate failed start; a tuner step moves and tunes, a spin starts only its last station, the tuner stops at both ends with one deny tone, a step onto a dead station stops the radio and says so, a step onto the station on air changes nothing, the tuner sound follows the setting, off RADIO a tuner step keeps the tab, plays the deny tone and leaves the radio as it is, and with no stations the tuner is ignored. An audio item: `Playing tape` and its title, a long title cut, a push and a tuner step on a station that pause it, and a second item that logs again |
| `test_culvert_logic.c` | Culvert's pure logic: every rotation; levels 1 to 200 are spanning trees with no opening into a wall, not solved when scrambled, the same twice and different from the level before; the solved test after any single quarter turn; leaks; the flood fill against a slow reference; the timer across the tick wrap; the save record pinned as hex, every single-byte change, every wrong length, an old version |
| `test_culvert_game.c` | Culvert's state machine: the title menu and quit, title to play, the cursor at the edges, a press of SELECT turns once and a release does nothing, the game's dial event, which the tuner sends, both ways, a two-step and a three-step tuner event that stop at the solve, a fast spin applied modulo 4, a multi-step turn that solves nothing, the turn sounds, a scripted solve and the next level, Continue from a save, a corrupt save, pause, resume, restart and quit, pause after a solve, the clock across the tick wrap, the mode event that leaves from every state with the save, and the save that keeps the last solve and no level in play |
| `test_culvert_input.c` | Culvert's input mapping: the list knob and the submenu wheel both ways, once per detent and at most 8 times; the tuner both ways with its value; the click as SELECT and the long push as BACK; a press, a release, other event types and unknown codes map to nothing and leave the input as it was; a mode event of each position 0 to 4 maps once to the game's mode event; through the game, a click starts level 1, a tape event leaves the title as it was, and a mode event ends the game with the save |
| `test_tape_in.c` | The slot service reads a tape that goes in: the count in the notice with no item, one and two, hidden items left out, a label with its heading, order and start item with one open and no handle left open, a label with no title, a label on the boot card and a kind 5 item of another name that are no label, a bad label of seven kinds that keeps its title, a payload at a later offset, a large file read through its data block with a seek, a pull and a bad card that forget the tape, a listing error with the plain notice, and the count of inserts |
| `test_autorun.c` | A tape that goes in starts its start item, on the ROM's screens with the six services and the slot: one program on any tab after the save and the audio stop, a program with its data as one, one recording on any tab with `Playing` and its title, a long title cut to 37 characters, a recording that takes the voice from a station and from an item of the boot card, several items that show the list, the label's start item selected on TAPES, a start that names nothing, an unknown kind, a text item with its line and its row selected, a recording that cannot play, nothing at power-on by the boot bit, nothing in standby or at the wake, a wake with no change, the setting off, a program that waits for the screen in the light, a recording in the light, a waiting start dropped by a pull and by standby, a failed save that holds the program, the start sound before the launch, a power off in the start sound, the selector moved while the program ran, the page tick after a start, a tape that went in while a program ran, the same tape again with a recording at its kept place, two recordings and two programs inside one notice's time that each keep their own text |
| `test_notice.c` | The footer notice queue: empty, the order and the 3 s of each, the tick wrap, a full queue, the same text twice, a copy that outlives the caller's buffer, a text that is too long. The tape slot service: no tape flag and a failed `sys_info` make no call; each bit's notice and its end; several bits with the removal first; the poll after a launch |
| `test_content.c` | The sample card's load log, line for line; a card without data; read errors; the saves at start, which set the master only when it cannot be read; with `DX_START_DEFAULTS` no read of either save, the defaults of a card with no save, the status and the log word `skipped: defaults`, and nothing written; without the flag, or with an unknown bit, the saves read as before; a change after a start with defaults is saved as always; every broken tree of the checker's table, with the log lines it changes, in `test_content_expect.inc` |
| `test_volume.c` | The volume wheel: the indicator shows and ends 1500 ms after the last event, and a second turn restarts the time; five turns reach `DEITRIX.SAV` and `PIPOS.SET` once after the quiet time, and a long turn stores at the 10 s bound; a turn at a limit stores nothing and plays the deny tone; two queued events that find the copy at the live master both play the move tone, a step of the audio page between events resets the known level, and a failed read stores the event's value; the move tone follows the UI sounds setting and the radio, and stays a tone on `Full`; `dx_volume_sync()` reads the master once; through the shell: the footer row, the body as without it, the two log lines, the footer order, a bad event dropped, the audio row in the same step, the read after a tape, and the wheel in the light |
| `test_power.c` | Standby on the ROM's screens with the sample card and the six services: off stops the radio and every sound and writes both saves before `deitrix: power off`, a station in the tuning state never starts; asleep no tick, frame or sound, every control and a hand-built event dropped, the wait of `DX_UPTIME_SAMPLE_MS` and of 2000 ms after a wheel event, a wheel turn stored once after the quiet time, a wheel changing every second written 10 s after the first change, events at the volume's limit moving no write; the wake keeps the view, follows the selector with its tab line before `deitrix: power on`, plays nothing, keeps the radio off and reads the master, writes a turn made 1.9 s before it before its frame, and its first frame shows the unsaved mark after a failed flush and none after one that worked; the light keeps standby, off from the light, a failed write retried after the wake, and 30 days of uptime; the first frame after 30 days on ABOUT draws the uptime of the wake and no later sample counts a wrap; a volume bar that ran out in standby is gone from the first frame with its line before `deitrix: power on` and none after; a bar with 0.5 s left ends at power-off; a tape notice ends at power-off with its line before `deitrix: power off`. After 13 days of standby a save that failed at power-off is written within the retry time of the wake, no bar shows and the hum comes back within a second; a save the retries gave up on is tried at the wake; after exactly 2^31 ms the unsaved mark shows within the retry time and no notice shows. In the wait for the tape start sound: a power click gives standby, `deitrix: power off` and the saves, and no tape; the light, the wheel and the mode each reach the shell, the wheel with no tone after `tape_stop`; a mode to MAP, which has no tick, leaves no wake time and ten steps run on MAP; a mode to STAT starts STAT's tick; a mode and a power off in both orders give standby, no tape and MAP at the wake; a mode in the light gives MAP with no wake time; twelve wheel events then a power off give standby, the saves, no tape and the last level; twelve mode events then a light give MAP and the light; off then on holds the tape with its log line and wakes on TAPES, where a second push starts it; off then light holds the tape and stays asleep, and the next light click wakes with no light; light then off holds the tape asleep; ten screen events ending on off hold the tape asleep, and ten ending on on after an off hold it awake on TAPES; light on then off leaves no light. An audio item: standby pauses it before `deitrix: power off` and the wake starts no sound, a tape pulled in standby drops it at the wake, and the light leaves it playing |

`tests/host/test_pbm2c.py` tests the PBM converter: parsing, bit packing, the generated table, bad input and the files in `assets/`. `make test-host` runs it.

`tests/tools/` tests the content tools with Python's `unittest`, so they need no pytest. `make tools-test` runs them.

| File | Covers |
|---|---|
| `test_check_content.py` | The sample tree passes; a table of broken trees, one per rule of [CONTENT.md](CONTENT.md), each with its message and line; the INI reader against `ini.c`'s rules; the line count against `dx_wrap`; `--help` exits 0 with the usage, bad arguments exit 2 |
| `test_tun2notes.py` | The sample tunes stay inside `play_seq`'s limits and last 8 to 30 seconds; note names, lengths, dots, tempo, the repeat, every error; the WAV output |
| `test_mkpcm.py` | Each track's SHA-256, its length, no clipping, the DC level, the loop joint, the command line; `--chunks` cuts each track into 32 files of 8000 bytes that join back to the track, its chunk size equals `DX_RADIO_CHUNK`, a track of 12000 bytes fails and writes nothing, a folder with Hearth only gives Hearth's chunks, and an empty folder fails with one line that names it |
| `test_levels_preview.py` | Two chunks of Hearth from `--chunks` render with `audio_preview.py` to the right length, with no warning and not silent; a buffer that no chunk matches gives the tool's warning |

To add one, write `tests/host/test_<name>.c` with `TEST(name) { CHECK(...); }` from RobCo-Core's `rc_test.h`. `make test-host` finds it.

The shell tests are `tests/host/check_pins_test.sh` and `tests/host/sdimage_test.sh`. `check_pins_test.sh` runs `make check-pins` in a temporary copy of the docs, with a fake `git` that always fails first on `PATH`. The copy passes. A stale Pip-OS link and a stale RobCo-Core link each fail, with the file, the line and the repository.

A test that starts a subprocess builds its environment with RobCo-Core's `minimal_env()`, from `harness/env.py`. It never passes a copy of `os.environ`: pytest prints the locals of a failing test, secrets included. `tests/test_env_hygiene.py` scans every `.py` and `.sh` file under `tests/` and `tools/` and fails on any copy of `os.environ`.

### Draw-list tests

A widget test draws into the fake and compares `fake.draws` with the exact list of calls, one per line:

```
rect 0 38 320 16 fg fill
text 12 38 "Spare fuse" bg fg s1
```

Colours print as theme names, so a change of scheme colour does not touch the tests. Keep each list short: a 3-row list, 2 lines of text. Sweeps check a property instead: `fake_points_inside()` says whether every recorded point lies in the widget's area.

When a draw list changes on purpose, run the test, read the "got" side of the failed `CHECK_STR`, check every changed line against the change you meant, and paste it in.

## QEMU tests

`tests/test_deitrix.py`, `tests/test_model.py`, `tests/test_stat.py`, `tests/test_inv.py`, `tests/test_data.py`, `tests/test_map.py`, `tests/test_radio_tab.py` `tests/test_culvert.py`, `tests/test_weep.py`, `tests/test_sfx.py`, `tests/test_sfx_tape_tuner.py`, `tests/test_sfx_hum.py`, `tests/test_sound_kinds.py`, `tests/test_data_audio.py` and `tests/test_chain.py` boot the card from `make sdimage` with the Pip-OS kernel. `tests/test_slot.py` boots the same card on Pip-OS's slot test kernel, see [The holotape slot](#the-holotape-slot). `tests/test_tape_audio.py` boots the card on both kernels, see [Audio items](#audio-items). `tests/test_gallery.py` boots the gallery's card from `make gallery`. They use Pip-OS's `pipos_testing` package, from `external/pip-os/sdk/testing/`, as its [Testing a ROM project](https://github.com/RobCo-Industries/Pip-OS/blob/c799276057eeb831de22efc1e950a1c6ecf6028f/docs/TESTING.md#testing-a-rom-project) shows. `tests/conftest.py` puts that folder on `sys.path` and loads `pipos_testing.plugin`, which brings RobCo-Core's harness. The tests use its helpers:

- A QEMU boot has no control expander unless a test adds one, so the mode selector reads absent at start and the start line says `mode=absent`.
- `booted(..., wait="jump")` boots the card. Deitrix never exits, so the kernel prints `ev=jump` but never `ev=ready`. Each test then waits for `deitrix: ready` on serial.
- Tests send input through `tests/controls.py`, as `import controls`. A test says what it does to the device, not which key does it:

  | Verb | What it sends |
  |---|---|
  | `to_tab(vm, name, tabs=TABS)` | Nothing when the ROM is on `name`, else `switch 0 <n>` for the position of `name`, then it waits for the tab line. More than five tabs raise `ValueError` |
  | `up(vm, n=1)`, `down(vm, n=1)` | `n` times `dial -1` or `dial 1`: a turn of the list knob, one detent each, to move in a list |
  | `less(vm, n=1)`, `more(vm, n=1)` | The same events as `up` and `down`, to change a value: a detent back takes, one clockwise adds |
  | `select(vm)` | `key dial_push`: a click of the push |
  | `back(vm)` | `key back`: a long push. It then waits 0.85 s, the kernel's 600 ms hold and a margin, so the next push is not sent while this one is down |
  | `page_prev(vm, n=1)`, `page_next(vm, n=1)` | `n` times `dial 1 -1` or `dial 1 1`: a turn of the submenu wheel, one detent each |
  | `tune_down(vm, n=1)`, `tune_up(vm, n=1)` | `n` times `dial 2 -1` or `dial 2 1`: a turn of the tuner, one detent each |
  | `light(vm)` | `key light` through `pipos_testing.light`: one press of the flashlight button |
  | `power(vm)` | `key power` through `pipos_testing.power`: one click of the power button |
  | `raw_power_hold(vm)` | `key power 1`: presses the power button and never releases it. Pip-OS halts after the hold time |
  | `raw_turn(vm, detents, dial=LIST)` | One turn of `detents` on the list knob, the wheel or the tuner, in one event |
  | `raw_volume(vm, detents)` | `dial 3 <detents>` through `pipos_testing.volume`: one turn of the volume wheel, in one event. Pip-OS moves the master itself |
  | `raw_mode(vm, position)` | `switch 0 <position>`, as it is, and waits for nothing |
  | `raw_console(vm, text)` | `text` on the serial console |
  | `SELECTOR_ARGS` | The QEMU arguments of the control expander at `0x20`, `device_args()` of `harness.pigpiox`. The boot needs `qtest=True` |
  | `raw_selector(target, position)` | Puts the expander's selector lines 0 to 4 on `position`, or all high for `None`, with `PiGpiox(target).select()`. `target` is a VM or the QEMU object that `pre_start` gets |

  `to_tab` reads the current tab from the log: the last whole `deitrix: tab=` line, or with none the tab named in the `deitrix: start` line. A test that changes the tab another way waits for that tab line first. The `raw_` verbs are for tests whose subject is the control itself. No QEMU test holds a key: the host tests check further detents without a clock. `tests/test_controls.py` checks the verbs without QEMU, fails without a start line or with a start tab outside the table, fails on a raw input command in any other test file, and checks that `raw_selector` sets the other lines high first, then the line of the position low.
- `script()` sends one script-channel command and checks it answered `ok`. Tests use it for `state`, `rtc` and `holo`, which send no input.
- `serial_line()`, from `tests/conftest.py`, builds the regex for a serial log line. It matches only whole lines: the serial buffer can end in the middle of one, and a cut line must not be parsed. `tests/test_serial_line.py` checks it without QEMU.
- `check_golden(..., update_var="DEITRIX_UPDATE_GOLDEN")` compares a screenshot with its golden.

| Test | Checks |
|---|---|
| `test_first_screen` | The STAT screen matches `golden/stat.png`, the one start line is `deitrix: start tab=STAT mode=absent` and comes before `deitrix: ready`, the ROM still runs |
| `test_start_on_the_selector_tab` | With the control expander and its selector on position 3 before the guest starts, `ev=input` says `expander=ok` and `mode=3`, the one start line is `deitrix: start tab=MAP mode=3` before `deitrix: ready`, with no tab line; position 1 then gives INV; the ROM still runs |
| `test_start_with_the_selector_between_positions` | With the control expander and every selector line high, `ev=input` says `expander=ok` and `mode=none`, the one start line is `deitrix: start tab=STAT mode=none`; position 2 then gives DATA; the ROM still runs |
| `test_navigation` | Eight positions of the mode selector give the expected `deitrix: tab=` lines, each way and from one end to the other; the INV screen matches `golden/inv.png`; on RADIO a page event, UP, DOWN, the position shown, a position past the last and a turn of five detents log no tab line; the kernel sent one mode event per new position; the ROM still runs |
| `test_clock_shown` | With a ds1338 RTC at 09:47:00, the header clock matches `golden/clock_0947.png` |
| `test_clock_minute_change` | With the RTC at 09:47:30, the clock first shows 09:47, then 09:48 within 10 s after the minute |
| `test_load_log` | One `deitrix: load` line per file of the sample card, with its counts, and both saves missing |
| `test_setting_survives_a_reboot` | SELECT on RADIO starts the first tune, whose first trace tone is 392 Hz; the autosave writes DEITRIX.SAV; a second boot of the same card loads it and opens on RADIO, with the start line `tab=RADIO mode=absent` |
| `test_one_broken_file` | A MAP.INI with version 2 is ignored and every other file loads |
| `test_no_data_folder` | Without `/PIPBOY/DATA` every file is missing, every tab draws, SELECT on RADIO does nothing |
| `test_radio_streams_pcm` | Station 4 streams: one `op=pcm`, then `op=pcm_next` of 8000 bytes with no `op=pcm_end`; a tab change does not stop it and plays no tone; no underrun; turning the radio off stops the sound |
| `test_radio_end_redraws` | A sixth station plays a 2 s track once; when the trace shows `op=pcm_end`, RADIO shows off again within 1.25 s with no key |
| `test_stat_walk` | Each STAT view matches its golden, `golden/stat*.png`; STATUS ignores UP, DOWN, SELECT and Back; ATTRS moves to its last row and back; ABOUT logs the device rows once on entry and stays quiet for 2.5 s, and a second visit shows the uptime 2 to 4 s later; PAGE_NEXT on ABOUT wraps to STATUS and PAGE_PREV comes back, and a trip to INV and back shows ABOUT again; the tick stops on another sub-tab; PAGE_PREV on STATUS wraps to ABOUT |
| `test_stat_no_profile` | Without PROFILE.INI, STATUS and ATTRS match `golden/stat_empty.png` and `golden/stat_empty_attrs.png`; ABOUT still shows the device |
| `test_inv_views` | Each INV view matches its golden, `golden/inv*.png`; PAGE_NEXT and PAGE_PREV change the category, which keeps its row; UP at the top logs an end; the detail counts and marks; in the detail PAGE_NEXT and PAGE_PREV close it and change the category, which keeps its row, and PAGE_PREV wraps to the last; the mode selector leaves from the detail and the return shows the list; PAGE_PREV at the first category wraps to the last and PAGE_NEXT comes back |
| `test_inv_count_refused_at_zero` | `less` at a count of 0 is refused; `more` counts again |
| `test_inv_survives_a_reboot` | A count and a mark reach INV.SAV through the autosave; the next boot of the same card opens on INV and shows them |
| `test_inv_no_items_file` | Without ITEMS.INI the tab matches `golden/inv_empty.png` and SELECT and DOWN do nothing |
| `test_inv_empty_category` | A category without items matches `golden/inv_empty_cat.png`; SELECT does nothing; PAGE_NEXT at the last category wraps to the first |
| `test_inv_count_steps_up` | Five detents clockwise in the detail count 21 to 25, one per detent |
| `test_weep_after_the_first_frame` | With `system_sound = yes`, one `op=pcm rate=37500 len=5250` line after `deitrix: ready`, with the table's CRC. Station 4 then plays at `rate=8000`, so the rate came back. Still one weep 2 s later |
| `test_no_weep_with_the_sound_off` | On the stock card no `len=5250` and no `rate=37500` line, and the STAT screen matches `golden/stat.png` |
| `test_no_weep_with_ui_sounds_off` | With the sound on and a DEITRIX.SAV with UI sounds off, no weep |
| `test_full_plays_scroll_and_select` | With `system_sound = yes` and a saved `Full`, a row move on INV plays `op=pcm rate=37500` with the `scroll` length and CRC of `sfx_table.h`, and a select the `select` ones. The tab change plays `mode` |
| `test_full_plays_mode_tab_and_highlight` | With a saved `Full`, BACK on an INV detail plays `highlight`, PAGE_NEXT and PAGE_PREV between categories play `tab`, UP at the top plays the 180 Hz tone and no table, and a tab change by the mode selector plays `mode` |
| `test_on_keeps_the_tones` | With the sound on and UI sounds `On`, the same keys play the tones of today and no table |
| `test_row_offers_full_with_the_sound_on` | With the sound on, SELECT on the UI sounds row of DATA's audio page steps from 1 to 2, 3, 0 and 1 |
| `test_no_full_with_the_sound_off` | On the stock card a saved `Full` plays the tones and no 37500 Hz sample, and the audio page's UI sounds row steps between 0 and 1 only |
| `test_tuner_step_plays_the_tuner_sound` | With the sound on and a saved `Full`, one `tune_up` on RADIO plays `tuner` once, and the station's first tone starts at least 100 ms after it, after its `op=pcm_end` |
| `test_levels_tell_the_kinds_apart` | A card with `volume = 80`, `radio = 40`, `sfx = 100`, `recordings = 50` and `games = 30`. Every `op=tone` line of a tune carries `vol=12 ... gain=1280`, also after the tune starts again. A PCM station's `op=pcm` line carries `vol=20` and no `gain`. After each stop a key tone carries `vol=80` and no `gain`. Each value comes from the gain formula of the ABI |
| `test_holotape_plays_as_games` | On the same card Culvert's tones carry `vol=7 ... gain=720`, and the first key tone after the tape carries `vol=80` again |
| `test_full_level_prints_no_gain` | On a card with `volume = 80` and the four levels at 100, after a tune, a PCM station and key tones, no audio line has a `gain` field and none is `op=gain` |
| `test_stock_card_plays_the_built_in_levels` | The stock card as shipped, `volume = 80` and no level set, so the kernel's built-in levels: a tune's tones carry `vol=7 ... gain=720`, a PCM station's `op=pcm` line `vol=51 ... gain=5120`, a key tone `vol=80` and Culvert's tones `vol=20`, both with no `gain` |
| `test_start_prints_no_gain_change` | With `system_sound = yes`, no `op=gain` line from power-on to 2 s after `deitrix: ready` |
| `test_hum_after_the_weep_and_its_parts_alternate` | With the sound on and a saved `Full + hum`, the hum's part one starts after the weep, then `op=pcm_next` gives part two, then part one |
| `test_a_row_move_plays_the_head_then_the_rest` | Over the hum a tab change plays the head of `mode`, and a row move on INV the head of `scroll`, then its rest as `op=pcm_next`, then part two |
| `test_a_station_stops_the_hum_and_its_end_brings_it_back` | A station's `tuner` plays plain, no hum line comes while the tune plays, and after the stop's `tuner` the hum's part one starts again |
| `test_a_tape_stops_the_hum_and_its_return_brings_it_back` | `tape_start` plays plain and ends before the tape starts, and after the tape returns `tape_stop` ends before the hum's part one starts |
| `test_data_notes` | NOTES and an open note match `golden/data_notes.png` and `golden/data_note.png`; UP at the top and Back do nothing; DOWN stops at the last note; UP and DOWN stay in the note; PAGE_PREV closes the note on SETTINGS and PAGE_NEXT closes it on TAPES, and the list keeps the same note selected; Back goes back with the same note selected; the mode selector leaves from a note and the return shows the list; PAGE_PREV on NOTES wraps to SETTINGS |
| `test_data_no_notes` | Without notes NOTES matches `golden/data_notes_empty.png` and SELECT opens nothing |
| `test_data_no_tapes` | Without holotapes TAPES matches `golden/data_tapes_empty.png` and SELECT launches nothing |
| `test_data_tapes` | With both test tapes TAPES matches `golden/data_tapes.png`; the kernel time of the radio's `op=stop` is no later than that of the first other sound after LINETEST ends; LINETEST ends with status 42, the tab stays DATA after the tape and the result matches `golden/data_tapes_status.png`; the radio stays off; FAULT is stopped by the kernel, the launch returns -14 and the result matches `golden/data_tapes_fault.png`; the result line goes when the selection moves; back on RADIO the page shows "Radio off." and no failure; SELECT on station 1 starts it again and a second SELECT stops it |
| `test_data_tape_kinds` | LINETEST and five items that RobCo-Core's `rimg.data_item` built: audio, text, program data, the label of a tape, and a kind 9; TAPES shows four rows in copy order, `n=4`, and matches `golden/data_tapes_kinds.png`; a push on each of the three rows that is no program shows "This item needs a newer system." and starts nothing, with no `deitrix: data launch` and no `ev=holo_start`; LINETEST still runs and ends with status 42 |
| `test_data_tape_hang` | HANG and LINETEST on the card, and `[watchdog] hang_ms = 5000` in its `PIPOS.CFG`; HANG spins, the kernel prints `ev=holo_kill reason=hang` and no `ev=hang`, the launch returns -42, TAPES shows "Tape stopped: it did not answer."; a turn of the list knob still moves the selection |
| `test_data_tapes_failed_save` | A file named `SAVE` in `/PIPBOY` makes every save write fail; the first SELECT on FAULT shows "Save failed. Push again runs it." and starts nothing; the second SELECT runs it |
| `test_data_tapes_save_gave_up` | The same blocked card; the test waits for `deitrix: save gave up`, at most `DX_SAVE_MAX_MS` plus the retries plus a 10 s allowance; the first SELECT still refuses and starts nothing; the second SELECT runs FAULT |
| `test_tape_ended_by_the_selector_says_so` | LINETEST runs; the selector moves to position 0, then back to 2, DATA; DOWN until Pip-OS ends the tape, at most 40 times; one `ev=holo_kill reason=mode`, then `deitrix: data tape rc=-43`, no tab line, and the TAPES line ends with `Tape ended by the mode selector.` |
| `test_unsaved_mark_on_a_card_that_cannot_save` | The same blocked card; after a tab change the header shows the `!` mark, not before 12 s |
| `test_no_unsaved_mark_on_a_healthy_card` | Tab changes 1.5 s apart for 16 s on a card that works never show the mark |
| `test_data_clock_without_rtc` | Without an RTC CLOCK matches `golden/data_clock_none.png`; the setter starts at 2026-01-01 00:00; the long push on the year cancels; the push goes to the next field and `more` sets it; the wheel closes the setter without storing and pages to SETTINGS; the setter matches `golden/data_setter.png`; pushes walk to the minute, where the push stores 2026-02-01 07:00, and the page then ticks each second |
| `test_data_settings` | SETTINGS matches `golden/data_settings.png`; a turn back and the long push do nothing on row 0; the push opens the audio page and the long push closes it; a step down and three pushes step `Tape autorun` off, on and off, and the next save reaches the card; PAGE_NEXT from SETTINGS is NOTES and PAGE_PREV from NOTES is SETTINGS on row 1; the first boot logs `deitrix: tape autorun on` and a second boot of the card logs `off` |
| `test_data_clock_with_rtc` | With a ds1338 RTC at 2026-11-23 09:30 the page shows that time; the setter starts from it; one year up, four pushes to the minute and a fifth push store the time, and the chip holds it |
| `test_map_walk` | Each MAP view matches its golden, `golden/map_local.png`, `golden/map_local_place.png`, `golden/map_detail.png` and `golden/map_world.png`; DOWN and UP cycle the places with a wrap; the detail ignores UP, DOWN and SELECT; Back returns with the place kept; in the detail PAGE_PREV closes it and wraps to WORLD, and PAGE_NEXT comes back to LOCAL with its place; PAGE_NEXT on the last sub-tab and PAGE_PREV on the first wrap to the other end and back; the sub-tab and places stay across a visit to RADIO; the mode selector leaves the detail |
| `test_map_no_file` | Without MAP.INI the tab matches `golden/map_empty.png`, the keys do nothing, and PAGE_NEXT and PAGE_PREV each play the deny tone and do not change the tab |
| `test_map_no_places` | A map without places matches `golden/map_no_places.png` |
| `test_map_clip` | A map whose lines and places reach its box's edges draws inside the pane |
| `test_map_redraw_cost` | The largest map the format allows: each redraw of the map view logs under 100 ms |
| `test_radio_views` | RADIO matches `golden/radio.png` and `golden/radio_playing.png`; PAGE_PREV on a station does nothing; a tune's first trace tone is 392 Hz; a switch from a tune to a PCM station gives one `op=pcm` and no tone after it; SELECT on the station on air stops it with `op=stop`; a switch from PCM to a tune gives `op=stop` before the first tone; a turn down past the fifth station gives `end row=4` and a 180 Hz tone |
| `test_radio_survives_a_reboot` | A station started and stopped reaches DEITRIX.SAV; the next boot loads it with `tab=4`, `sound=1` and `station=4`, opens on RADIO with the station picked and not playing, and matches `golden/radio_restored.png` |
| `test_radio_plays_across_the_tabs` | Station 5 streams through a walk over every tab: one `op=pcm`, no `op=stop`, no `op=pcm_end`, no tone, no underrun |
| `test_radio_no_file` | Without RADIO.INI the tab matches `golden/radio_empty.png`, with the shell's hint; UP, DOWN and SELECT each log `idle`; no `station`, `sound` or `volume` line comes |
| `test_audio_page_and_keys` | On the levels card DATA, PAGE_PREV to SETTINGS and SELECT open the audio page with the master and its four levels, `golden/data_audio.png`; one row down, SELECT adjusts Radio tunes and one detent clockwise gives `radio=45`, and its 1400 Hz tone carries `vol=16 ... gain=1620`, from 80 and 45; after the deny tone of a turn past UI sounds and the move back to Games, a step on Games carries `vol=9 ... gain=980`, from 80 and 35, `golden/data_audio_adjust.png`; no `op=gain` while nothing plays; SELECT ends adjusting and the long push closes the page; the mode selector closes the page and SETTINGS shows on the return; one wheel detent from the page shows NOTES with no tab line |
| `test_station_follows_its_level` | While station 4 plays, a step on Recordings prints one `op=gain gain=2420`, from 80 and 55, and a step on Radio tunes prints none; no tone, no `op=stop` and no `op=pcm_end` after the station's start |
| `test_levels_survive_a_reboot` | Two steps reach `PIPOS.SET` within 20 s; the file holds the six lines of the ABI and no other byte; the next boot of the same card prints no `ev=levels` and no `deitrix: save PIPOS.SET` line, opens the page at the stored levels though `PIPOS.CFG` says otherwise, and a tune carries `vol=16 ... gain=1620` |
| `test_volume_row_sets_and_stores` | On the levels card SELECT adjusts Volume and one detent back gives `volume=75`; its 1400 Hz tone carries `vol=75`; `PIPOS.SET` and `DEITRIX.SAV` are written within 20 s, and `PIPOS.SET` reads `volume = 75` with the other five lines as the card had them; the next boot loads `DEITRIX.SAV` with `volume=75` and opens the page with `volume=75` |
| `test_volume_row_follows_the_wheel` | The page is open at 80; `raw_volume(vm, -2)` gives `ev=control what=master value=70` and `deitrix: volume shown=70`; adjusting Volume and one detent clockwise gives `volume=75`. No line says the row was drawn again: the host test `the_audio_row_follows_in_the_same_step` guards that |
| `test_ui_sounds_row` | On the stock card the page's UI sounds row steps `sound=0`, then `sound=1`; a turn moves the row |
| `test_nothing_stores_by_itself` | On the stock card no `deitrix: save PIPOS.SET` line from power-on to 3 s after `deitrix: ready` |

`tests/test_volume.py` turns the volume wheel with `raw_volume()`:

| Test | Checks |
|---|---|
| `test_wheel_shows_and_ends` | On STAT two detents back give `what=master value=70` and `deitrix: volume shown=70`; the screen matches `golden/volume_wheel.png`; a 1400 Hz tone follows; after `deitrix: volume hidden` the screen matches `golden/stat.png` |
| `test_wheel_turn_survives_a_reboot` | Both save lines come after the turn; the next boot loads `volume=70`, stores nothing within 3 s of `deitrix: ready`, and the audio page opens at 70 |
| `test_kernel_master_wins_at_start` | `DEITRIX.SAV` holds 70 from a wheel turn, then `PIPOS.SET` gets 40; the next boot loads 70, writes each save once, prints no `what=master` and no `op=gain` line, and the page opens at 40; a third boot loads 40 |
| `test_wheel_at_the_limit` | At 100 one detent clockwise gives `what=master value=100`, `deitrix: volume shown=100`, a 180 Hz tone, and no `PIPOS.SET` save in the 3 s after |
| `test_wheel_while_a_tape_runs` | Two detents while `LINETEST.HTP` runs give no `deitrix: volume shown` line; both saves come after the tape's end, and the audio page opens at 70 |

`tests/test_light.py` presses the flashlight button with `light()` and the power button with `power()`. Each press waits for the kernel's `ev=control what=screen value=<state>` line, then for the ROM's `deitrix: light on` or `deitrix: light off`:

| Test | Checks |
|---|---|
| `test_light_is_white_everywhere` | On STAT every pixel of the 640 by 480 screenshot in the light is 255, 255, 255; a second press gives `value=on`, `deitrix: light off` and `golden/stat.png` |
| `test_mode_applies_under_the_light` | In the light `to_tab(vm, "INV")` gets its tab line and the screen stays white; with the light off the screen matches `golden/inv.png` |
| `test_light_drops_the_list_controls` | On INV in the light, `down`, `select`, `page_next`, `tune_up` and `back` give no `deitrix: inv` line and no `op=tone` within 1.5 s; with the light off the screen matches `golden/inv.png`. A dropped event and one a screen ignores in silence look the same here: the host test `the_light_drops_the_list_controls` guards the drop |
| `test_power_click_ends_the_light` | In the light `power()` gives `value=off`, `deitrix: light off` and `deitrix: power off`, and every pixel is 0, 0, 0; a second click gives `value=on`, `deitrix: power on` and `golden/stat.png` |
| `test_radio_plays_on_in_the_light` | Station 4 plays a recorded track; in the light no `op=stop` or `op=pcm_end` comes, and at least two `op=pcm_next` lines come within 3 s |

`tests/test_power.py` clicks the power button with `power()` and holds it with `raw_power_hold()`. A click waits for the kernel's screen line, then for `deitrix: power off` or `deitrix: power on`. Standby writes what waits, so a test that waits in silence marks the serial position after `deitrix: power off`:

| Test | Checks |
|---|---|
| `test_power_off_writes_the_saves` | A count changes on INV and the click follows at once: `deitrix: save INV.SAV ok` comes before `deitrix: power off`, and every pixel is 0, 0, 0 |
| `test_power_off_stops_the_radio` | Station 4 plays a recorded track; the click brings an `op=stop` line and no `op=pcm` line after it; after the wake a push on that station logs `station=4` |
| `test_standby_drops_the_controls` | Asleep, `down`, `select`, `page_next`, `tune_up` and `raw_mode(vm, 3)` give no `deitrix:` line and no `op=tone` within 1.5 s. A dropped event and one a screen ignores look the same here: the host test `asleep_drops_every_control` guards the drop |
| `test_wake_shows_the_same_view` | INV's detail matches `golden/inv_detail.png` before and after off and on, and no tab line comes |
| `test_wake_shows_the_selectors_tab` | Asleep, `raw_mode(vm, 3)`; the wake gives `deitrix: tab=MAP` before `deitrix: power on`, and `golden/map_local.png` |
| `test_wheel_in_standby_is_stored` | Asleep, `raw_volume(vm, -2)` gives the master line, no `deitrix: volume shown` line, and both save lines while the screen is off; after the wake the audio page opens at that level |
| `test_wake_drops_a_volume_bar_that_ran_out` | `raw_volume(vm, -1)` shows the bar, the click comes before it hides, and standby lasts 2 s: `deitrix: volume hidden` comes after `deitrix: power off` and before `deitrix: power on`, and no volume line follows within 1.5 s |
| `test_light_in_standby_keeps_it_asleep` | Asleep, `light()` gives `value=light`, a white screenshot and no `deitrix:` line; a second press gives `value=on` and `deitrix: power on` |
| `test_a_change_before_a_power_hold_is_saved` | A count changes on INV and `raw_power_hold()` follows at once: `deitrix: save INV.SAV ok` comes before the kernel's `ev=control what=halt`, and the next boot of the same card has the new count |

`tests/test_data_audio.py` takes its pictures with `settled()` of `tests/test_stat.py`, as the DATA tests do. QEMU runs one kernel and cannot pull the boot card or fill it from a test of this repository. So a store that fails is covered by host tests only.
| `test_radio_station_missing` | A station whose tune is gone: SELECT logs `cannot play`, the tab matches `golden/radio_nothing.png`, and only UI tones follow |
| `test_tuner_moves_and_tunes` | On RADIO `tune_up` gives `station=2` and `Playing Walking`; `tune_down` gives `station=1`, `Playing Morning` and a 392 Hz tone; another `tune_down` gives `end row=0`; a push gives `off` and an `op=stop` |
| `test_tuner_spin_starts_one_station` | One tuner event of three detents gives `station=2`, `station=3` and `station=4`, then one `op=pcm` at 8000 Hz and `Playing Hearth`; only UI tones play, and Walking and Lullaby never show |
| `test_tuner_stops_at_the_last_station` | One tuner event of twelve detents: four station lines up to `station=5`, four `end row=4` lines, and Drift plays |
| `test_tuner_dead_station` | Without `LULLABY.TUN`, a step from Walking gives `station=3`, `cannot play` and `Cannot play Lullaby`; an `op=stop` ends the tune and only UI tones follow |
| `test_tuner_off_radio_denies` | On STAT one `tune_up` plays a 180 Hz tone, logs no radio line and changes no tab |
| `test_radio_long_run` | On `raspi0` and `raspi2b`, station 4 plays for 60 s: at least 55 `op=pcm_next`, no `op=pcm_end`, no `op=stop`, no underrun |
| `test_culvert_play` | A station plays; TAPES on the default card matches `golden/culvert_tapes.png`; SELECT starts Culvert and the radio stops; the title, level 1, the pause menu, a mid-game frame and the solved screen match `golden/culvert_*.png`; the cursor stops at the edge; SELECT turns once; the tuner turns; Restart brings back the same level; the solution from `culvert_solve` solves level 1; the tune's three notes in a row after the solve; the save; level 2; Quit returns status 0, TAPES shows "Tape ended, status 0." and matches `golden/culvert_tapes_return.png`; the radio stays off and RADIO shows "Radio off." |
| `test_culvert_tuner_solve` | A click starts level 1; the first tile turns by one tuner event; the last tile gets a two-step tuner event whose first quarter solves the level, with the right move count; the tune plays; a click starts level 2 |
| `test_culvert_save` | A count on INV and UI sounds off on DATA's audio page, two wheel detents to TAPES, then Culvert: the launch writes DEITRIX.SAV and INV.SAV; solve level 1 and quit; after the return UI sounds stay off; the next start offers "Continue (level 2)", `golden/culvert_title_continue.png`; after a reboot both of Deitrix's saves load, UI sounds are off and the title still offers level 2 |
| `test_culvert_corrupt_save` | A CULVERT.SAV with a bad CRC on the card starts fresh: the title matches `golden/culvert_title.png` |
| `test_culvert_quit_from_title` | Quit on the title ends the tape with status 0 and TAPES shows the result |
| `test_culvert_tuner_quit_from_pause` | One tuner event of two steps moves the pause menu from Resume to Quit, and a click ends the tape with status 0 |
| `test_culvert_selector_leaves_the_title` | A mode selector move to position 0 on Culvert's title, with no other control: `culvert: exit rc=0` and `culvert: save rc=30`, then `ev=holo_exit status=0`, then `deitrix: data tape rc=0`, then `deitrix: tab=STAT`; no `ev=holo_kill`; the ROM still runs |
| `test_culvert_selector_leaves_a_level` | Level 1 started and one tile turned; a move to position 3 gives the same lines and MAP; back on TAPES the next start loads the save, and a push on the first item starts level 1: the level in play was not saved |
| `test_culvert_selector_keeps_a_solved_level` | Level 1 solved; a move to position 0 on the solved screen gives the same lines; the next start matches `golden/culvert_title_continue.png` |
| `test_whole_chain_pipboy` | One card through the whole road: one kernel `ev=load`, `ev=jump`, a fresh load and `golden/stat.png`; five positions of the mode selector give INV, DATA, MAP, RADIO and STAT, with `golden/inv.png` after the first; Culvert starts from TAPES with `ev=holo_start name=CULVERT.HTP` and leaves through the pause menu with no level solved, `ev=holo_exit status=0` and no `holo_kill`; station 1 on RADIO and one more autosave of DEITRIX.SAV; a second boot of the same card loads `tab=4` and `station=1`, logs no tab line before a key, and the mode selector leads to STAT. A nightly run elsewhere picks it with `-k whole_chain` |
| `test_gallery_screens` | The start line is `tab=LIST mode=absent`; each gallery screen matches its golden, `golden/gallery_<name>.png`; the mode selector reaches each tab; PAGE_NEXT moves through the sub-tabs of TABS; the ICON and FONT sub-tabs match `golden/gallery_icon.png` and `golden/gallery_font.png`; PAGE_NEXT on the last sub-tab wraps to the first and PAGE_PREV comes back; the mode selector goes to LIST and back to TABS, which kept its last sub-tab |
| `test_gallery_list_and_text` | The list moves down to its last row and back, with the window at each step; DOWN at the end and UP at the top do not move it; the text scrolls to its end and back; LIST keeps its state across a tab change; goldens at both ends |
| `test_gallery_detail` | SELECT on a list row opens its detail, which matches `golden/gallery_detail.png`; PAGE_NEXT and PAGE_PREV stay inside it, each with the deny tone; Back goes back to the list with its selection; PAGE_PREV at the top level plays the deny tone |
| `test_gallery_long_push_and_console_back` | The long push of the list knob and Backspace on the console leave the detail for the list; at the top level BACK plays the deny tone and does not change the tab |
| `test_gallery_one_turn_of_many_detents` | One turn event of 3 detents moves three rows; a turn of 12 moves 8 rows down, the cap; a turn of -12 moves 8 rows up |
| `test_gallery_turn_stops_at_the_end` | Thirteen steps down move the list one row at a time to the last row, then log the end twice and never wrap; eleven steps up return to row 0 |

`test_data_tapes` and `test_data_tape_hang` build the test holotapes from `tests/tapes/` with the Pip-OS SDK into `build/tapes/` and copies them to `/PIPBOY/HOLO/` on the test's card:

| Tape | Does |
|---|---|
| `tests/tapes/linetest/` | LINETEST.HTP, with an icon. It draws a frame, a line and its name, logs `linetest: ready`, waits for a click of the push and exits with status 42 |
| `tests/tapes/fault/` | FAULT.HTP, a utility. It draws a filled box, logs `faulttest: fault now` and runs an undefined instruction, so Pip-OS stops it |
| `tests/tapes/hang/` | HANG.HTP, a utility. It draws a filled box, logs `hangtest: spin now` and spins with no call, so the hang rule of Pip-OS ends it |

### The rescue start

`tests/test_rescue_start.py` holds the push of the list knob from power-on, as Pip-OS's own `test_rescue.py` does. `controls.RESCUE_ARGS` boots with qtest and drives every native dial line high before the guest starts, and leaves the push on pin 16 low. `controls.raw_rescue_choose()` lets go of the pin, waits for the kernel's release marker, turns to the row and pushes. A first boot writes both saves: INV with the knife changed, RADIO with station 1. QEMU writes the card back, so the next boot reads them.

| Test | Checks |
|---|---|
| `test_start_with_defaults` | "Start with defaults": both load lines say `skipped: defaults` with the default values, the start line is `tab=STAT mode=absent`, `deitrix: start defaults` comes, STAT matches `golden/stat_start_defaults.png` with the notice, and no save is written. Station 2 on RADIO is then saved, and the next normal boot loads `DEITRIX.SAV` with `tab=4` and `station=2` and the old `INV.SAV` |
| `test_normal_start_reads_the_saves` | "Start": both saves load `ok` and Deitrix opens on RADIO, with no `deitrix: start defaults` |

No test card sets `[watchdog] hang_ms` but the one of `test_data_tape_hang`. Every other test runs with the kernel's 10000 ms.

`tests/test_culvert.py` boots Deitrix with the default card, which holds CULVERT.HTP. Each test goes to DATA, then TAPES, and starts the tape with SELECT. `make test-target` builds `build/host/culvert_solve` from `logic.c`: it prints the turns that solve a level, and the test plays them. The tape logs each step after its frame is on screen, so a test waits for the line, then takes the screenshot. The goldens leave out the time at the right of the status row. DATA's own tests delete the default card's tapes first, so their lists hold only the test tapes.

### The holotape slot

QEMU has no SD card on SPI0, so the real slot driver cannot run there. `make holotest-kernel` builds Pip-OS with `-DPIPOS_HOLO_TEST` into `build/holotest/pipos.img`, through Pip-OS's own Makefile, as Pip-OS's `tests/test_slot.py` does: that Makefile adds a command-line `EXTRA_CFLAGS` to its flags. Nothing in `external/` changes. That kernel serves slot cards from guest RAM. Each test writes `[holotape] slot = on` into the card's `PIPOS.CFG`, makes FAT card images with the test tapes in their root, loads card `n` at `0x02000000 + n * 0x00800000` with QEMU's `-device loader`, and drives the slot with the `holo` script command: `insert`, `pull`, `delay` and `pending`. The slot is that test backend, not the real driver, and the kernel is never shipped.

| Test | Checks |
|---|---|
| `test_slot_insert_and_pull` | A card goes in while TAPES shows: bits 1, the list gains the slot tape first with `*`, the selection goes to the slot tape on row 1, the notice `Tape loaded. 1 item.` shows, `golden/data_tapes_slot_notice.png`; DOWN and UP work meanwhile; after the notice, `golden/data_tapes_slot.png`. The selected slot tape is pulled: bits 2, the row stays, now LINETEST, the removal notice. On MAP a card goes in: the notice shows and the tab stays; back on TAPES the slot tape is listed The card's `DEITRIX.SAV` has `Tape autorun` off: the log holds `deitrix: autorun off FAULT.HTP`, and no launch line. |
| `test_slot_tape_shadows_a_boot_tape` | A slot LINETEST.HTP, built from FAULT, hides the boot card's: one row, marked, and the boot tape's result line goes; SELECT runs the slot one, which faults; the pull brings back the boot card's The card's `DEITRIX.SAV` has `Tape autorun` off. |
| `test_slot_bad_card` | A card without a FAT volume: bits 4, "Tape slot: card unreadable.", the list unchanged; the pull: bits 2 and the removal notice |
| `test_slot_tape_pulled_while_it_runs` | LINETEST runs from the slot; the card is pulled and a key wakes the tape, so Pip-OS ends it: `ev=holo_kill reason=eject`, rc -41, "Tape pulled while running.", the list without it, the removal notice; FAULT then runs with its own line The card's `DEITRIX.SAV` has `Tape autorun` off. |
| `test_slot_slow_attach` | With `holo delay 3000` the attach takes 3 s: during it, DOWN and UP answer at once, the list shows no slot tape and no notice shows; then bits 1 and the tape is listed. The test fails when the attach ended before the keys, since then it did not meet its case The card's `DEITRIX.SAV` has `Tape autorun` off. |
| `test_slot_off_shows_nothing` | With `slot = off` the test kernel reports no slot: `deitrix: tape slot off`, no bits line, no notice and no `*` after a `holo insert` |
| `test_shipped_kernel_has_no_slot` | The kernel of the card, with Pip-OS's sample `PIPOS.CFG`: `deitrix: tape slot off` |

Deliberate breaks tried once each, and the tests that failed:

| Break | Failed |
|---|---|
| No service wake on `PIP_EV_TAPE` | `test_slot_insert_and_pull` on `raspi0`; four slot tests in `test_data.c` |
| The result line set before the new listing | `slot_tape_pulled_while_it_runs` and `tapes_list_changes_after_a_launch` in `test_data.c` |
| A result line kept when its file left | `slot_insert_and_pull_while_tapes_shows` in `test_data.c` |
| No new listing on a new generation | Three slot tests in `test_data.c` |
| The `SLOT` mark without the slot check | `no_slot_shows_nothing_of_a_slot` in `test_data.c` |
| `dx_tapes_poll()` that drops the bits it read | `slot_tape_pulled_while_it_runs` in `test_data.c`, `tapes_poll_after_a_launch` in `test_notice.c` |
| A full queue that drops the notice shown | `notice_full_queue_drops_the_oldest_waiting` in `test_notice.c` |
| A selection that does not follow its file after a pull | `a_pull_keeps_the_selection_on_its_file` in `test_data.c` |
| A new tape that does not select the first row | `slot_insert_and_pull_while_tapes_shows` in `test_data.c`, `test_slot_insert_and_pull` on `raspi0` |

#### A tape that starts by itself

`tests/test_tape_autorun.py` boots the slot test kernel too. Its tapes are card images built from `rimg.data_item()` items, so a label is the item `TAPE.HTP` of kind 5. The card tool writes the files of a tape in name order, which is then the folder order of the tape. The test kernel also reads a boot record: three little-endian words at `0x04000000`, behind the last card, `0x544F4F42`, the card number and its blocks. It then starts with that card in the slot, and the first slot report carries the boot bit, so `deitrix: tape slot bits=9`. The tests read these lines:

```text
deitrix: tape in items=<n> label=<none|ok|title> start=<FILE|->
deitrix: autorun <none|boot|wake|off|text|audio|program> [FILE]
deitrix: autorun <waits|unsaved|dropped> <FILE>
```

| Test | Checks |
|---|---|
| `test_one_program_starts_on_any_tab` | On STAT a LINETEST tape goes in: bits 1, `autorun program`, the launch, `linetest: ready`; a push ends it with the notice `Tape ended, status 42.` and no tab change; out and in again starts it again |
| `test_one_recording_plays_on_any_tab` | On MAP an audio tape goes in: `item play` at 0, the notice `Playing Field recording`, the first chunk's CRC, no launch; RADIO shows `Playing tape`; a pull, then the same tape resumes past 0; a long push on its row of TAPES stops it |
| `test_several_items_open_the_list` | Two audio items: `autorun none`, `Tape loaded. 2 items.`, the list with row 0 selected, no play and no launch after one second |
| `test_label_heading_order_and_start` | The same three items without a label list in folder order and start nothing; with a label they list in its order, `SIDE_A.HTP` plays and is selected, `golden/data_tapes_label.png` after a long push stops it |
| `test_text_item_needs_a_newer_system` | A text item alone: `autorun text`, the notice "This item needs a newer system.", no launch and no play |
| `test_tape_in_at_power_on_starts_nothing` | A tape with a label in at power-on through the boot record: bits 9, `tape in items=1 label=ok`, `autorun boot`, the notice, no launch; TAPES lists it; out and in again starts it |
| `test_nothing_starts_in_standby_or_at_the_wake` | A tape that goes in during standby makes no bits line; at the wake bits 1, `autorun wake` after `power on`, the notice and no launch |
| `test_program_waits_for_the_screen` | In the light: `autorun waits` and no launch; the light ends and LINETEST runs. Again in the light, then standby: `autorun dropped` before `power off`, and no launch after the wake |

Deliberate breaks, one at a time on `raspi0`:

| Break | Failed |
|---|---|
| The seam's mask drops the boot bit | `test_tape_in_at_power_on_starts_nothing`: the program starts before the first frame, so `deitrix: ready` never comes |
| `dx_tapes_hide()` does not set the wake flag | `test_nothing_starts_in_standby_or_at_the_wake` |
| The shell passes 1 as the screen | `test_program_waits_for_the_screen` |
| `tape_in()` passes no label to `dx_tape_start()` | `test_label_heading_order_and_start` |

The first two tests boot without an RTC, so the header shows `--:--` and the goldens do not depend on the time. The goldens are 640x480 QEMU screenshots, or crops of them, and must match on every board pixel for pixel.

The gallery logs each list and text move before its redraw. To be sure a frame is on screen, the tests send one more key that changes nothing and wait for its line: the shell draws before it takes the next event. On TABS that key is UP, which logs `gallery: sub idle=<n>` with the sub-tab shown.

No QEMU test holds a key, and no control repeats. A turn of several detents in one event is a QEMU case: `test_gallery_one_turn_of_many_detents`, the turn of five detents in `test_navigation`, and the tuner's spins in `test_tuner_spin_starts_one_station` and `test_tuner_stops_at_the_last_station`. The host tests check the rules on further detents without a clock. `translate_list_knob` and `translate_submenu_wheel` in `test_ui.c` check that a turn gives one UI event per detent, with `repeat` set on the further ones. The rules on further detents are host tests:

- A count steps once per detent up to 999: `count_to_both_limits` in `test_inv.c`.
- The further detents of SELECT or BACK in INV act once: `repeats_of_select_and_back_open_and_close_once` in `test_inv.c`. Each detent of the wheel from INV's detail pages: `wheel_turn_closes_the_detail_and_pages` in `test_inv.c`.
- The further detents of SELECT on TAPES run a tape once: `a_repeat_of_select_launches_a_tape_once` in `test_data.c`.
- The further detents of SELECT or BACK on NOTES open and close a note once: `repeats_of_select_and_back_open_and_close_a_note_once` in `test_data.c`. Each detent of the wheel from an open note pages: `a_wheel_turn_from_a_note_pages_each_detent` in `test_data.c`.
- A push with `repeat` set on CLOCK neither opens the setter, moves its field nor stores: `push_repeats_neither_open_move_nor_store` in `test_data.c`. Each detent of the wheel from the setter pages: `wheel_closes_the_setter_and_pages` in `test_data.c`.
- Each detent of the wheel from a place's detail pages: `a_wheel_turn_from_the_detail_pages_each_detent` in `test_map_screen.c`. The further detents of SELECT or BACK on MAP open and close the detail once: `repeats_of_select_and_back_open_and_close_once`.
- A list moves on each detent and stops at its end: `selection_and_ends` in `test_list.c`.
- SELECT turns a Culvert tile once per press, and a release does nothing: `culvert_select_turns_once` in `test_culvert_game.c`. `test_culvert_input.c` checks that a turn reaches the game once per detent, at most 8 times.
- A tuner spin on RADIO tunes each station it passes, and only the last one starts: `a_tuner_spin_starts_one_station` in `test_radio_tab.c`. Its further detents past the end are ignored: `the_tuner_stops_at_both_ends`.

The audio trace may show no `op=stop` when a tune gives way to a PCM station. The ROM calls `audio_stop`, then `sample`. RobCo-Core's `audio_stop()` and `audio_play_pcm()` both write the one pending request, and the audio tick reads it later. When both calls land before the same tick, the tick sees only the PCM request. It stops the sequence without a trace line and prints `op=pcm`. So the test checks that no tone follows `op=pcm`. A stop from PCM always prints `op=stop`: the tick traces the cut stream.

`test_radio_streams_pcm` depends on timing: the ROM must queue each chunk within the second the one before plays. It waits up to 30 s for two chunks. `test_setting_survives_a_reboot` waits up to 20 s for the save, written 2 s after the change.

`test_clock_minute_change` depends on timing. The ROM redraws at most about 1 s after the minute changes. The test allows 10 s more. If it fails on a loaded machine, rerun it alone before you conclude:

```sh
.venv/bin/pytest tests -k minute_change --board raspi2b
```

### Audio items

`tests/test_tape_audio.py` plays audio items of the boot card on every board, and one of the slot card on the slot test kernel. Each item comes from `rimg.data_item()` of RobCo-Core's tool, with a byte pattern a function makes as its sound. No sound file is committed. The voice service logs six lines for an item:

```text
deitrix: item play <FILE> rate=<rate> at=<place>
deitrix: item pause <FILE> at=<place>
deitrix: item stop <FILE>
deitrix: item end <FILE>
deitrix: item pulled <FILE>
deitrix: item unreadable <FILE>
```

The place is a payload offset in bytes. The tests read the kernel's `op=pcm` and `op=pcm_next` trace lines, with their `len`, `vol` and `crc`, after a mark, and compare the trace's own `t_ms`.

| Test | Checks |
|---|---|
| `test_item_plays_pauses_resumes_and_stops` | A push plays `VOICE.HTP` at 8000 Hz from 0: the first chunk has 8000 bytes, the CRC of the first second and the `vol=` of the stock `recordings` level; a push pauses it at the place it reached, an `op=stop` follows and no chunk plays; a push resumes it there, with the CRC of the second at that place; a long push stops it and a push starts it from 0; it plays out to `item end` and an empty line |
| `test_item_at_37500_loops` | A looping item at 37500 Hz: chunks of 37500 bytes, six queued chunks with the CRC of each second in a ring, no `op=pcm_end`, no underrun; a long push stops it and a turn plays a UI tone |
| `test_item_meets_the_radio` | RADIO shows `Playing tape MUSIC.HTP`, `golden/radio_tape.png`; a push on station 1 pauses the item and plays the station; TAPES then shows no line; a push resumes the item at the place of its pause |
| `test_item_standby_and_launch` | Standby pauses the item before `deitrix: power off`; the wake plays nothing and shows `Paused`; a push resumes it; LINETEST pauses it before `linetest: ready`; after the program the item shows `Paused` and resumes at its place |
| `test_item_pulled_while_it_plays` | On the slot test kernel, a looping item of the slot card plays and the card is pulled: `item pulled`, an `op=stop` within 1000 ms of the pull by `t_ms`, no chunk after it, "Tape pulled while playing.", the list without it and the removal notice; the same card back in, a push resumes it inside its payload The card's `DEITRIX.SAV` has `Tape autorun` off. |
| `test_playing_shows_on_another_row` | The card of `test_data_tape_kinds` with a looping item: the item plays, a push on the `?` row gives the newer-system line, `golden/data_tapes_playing.png`; a long push on the item's row stops it |

The host test `a_pull_stops_the_sound_within_one_top_up` in `test_voice.c` holds the bound of 250 ms. The QEMU bound of 1000 ms only shows that the queued seconds did not play out. On each board the stop came 5 to 12 ms after the pull.

What no test covers: a real tape, a real card and its read speed, any sound on a speaker, a stream at 37500 Hz on a board, and a pull between the open and the first read. For a tape that starts by itself: a real slot, a tape in at power-on on a board, a program that starts by itself on `Full` in QEMU, where the host tests cover its start sound, and the time the listing and the label take on a real card while a station plays. The start by itself ran in QEMU and on the host, on cards served from RAM. Nothing ran on a board.

## The boot sound preview

QEMU has no sound. `make boot-sound` boots the card of `make sdimage` on `raspi0`, or on `BOARD`, with Deitrix as the ROM. `tests/test_boot_sound_log.py` writes a `PIPOS.CFG` with `char_delay_ms = 20`, `line_delay_ms = 200`, volume 80, the beep and `system_sound = yes`. It waits for the weep, then 3 s, then until no audio record has come for 1 s. It saves the serial log in `build/boot_sound/serial.log` and fails when the rest ramp, the soft beep, a disk click, a scroll blip or the weep is missing. The suite never collects it: it runs only with `--boot-sound-log`.

The target then dumps the kernel's sound buffers with Pip-OS's `tools/sound_table.py --dump` into `build/boot_sound/pcm/`, the weep with `tools/mkweep.py --dump` into `build/boot_sound/weep/`, and renders the log with RobCo-Core's [`tools/audio_preview.py`](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/tools/audio_preview.py) into `build/boot_sound.wav`. It removes the old log first and stops when the boot did not run. The file holds the whole boot: the ramp, the beep, the clicks, the note, the scroll, the weep and the clicks Deitrix's card reads owe under the ROM.

## The session sound preview

`make sfx-preview` boots the same card on `raspi0`, or on `BOARD`, with the `PIPOS.CFG` of the boot sound preview and a `DEITRIX.SAV` with "UI sounds" on `Full + hum`. `tests/test_sfx_preview_log.py` drives one session:

- the boot, up to the weep and the hum's start after it
- the mode selector through INV, DATA, MAP and RADIO, so all five modes
- a station on, then off: the Morning tune plays for 3 s
- four rows down on RADIO, the stations 2 to 5
- the mode selector to INV, PAGE_NEXT to the next category, SELECT and BACK
- the mode selector to DATA, PAGE_NEXT to TAPES, then Culvert launched and left by Quit on its title, up to the hum's return and its part two

The UI sounds play as heads over the hum, each with its rest queued behind. The station's start and stop play `tuner`, and the tape plays `tape_start` and `tape_stop`, all three plain. The kernel keeps only the newest sound request in one 10 ms tick, so each input waits for its sound before the next one. Each part ends with about half a second of the hum. The test fails when the session plays no tuner, tape start, tape stop or hum table, or no head and rest of mode, tab, scroll, select or highlight. The suite never collects it: it runs only with `--sfx-preview-log`.

The target saves the log in `build/sfx_preview/serial.log`. It dumps the kernel's buffers into `build/sfx_preview/pcm/`, the weep into `build/sfx_preview/weep/` and Deitrix's tables, heads and rests with RobCo-Core's `tools/sfx_table.py --dump --bed hum` into `build/sfx_preview/sfx/`. Then `tools/audio_preview.py` writes `build/sfx_preview.wav`. The target fails when the log is missing, when the tool prints a warning or when the file is silent. Nothing commits the file.

## The sound level previews

`make levels-preview` writes seven WAV files into `build/levels_preview/`, to compare sound levels by ear. `make levels-preview-<name>` writes one of them. Each file is one session of `tests/test_levels_preview_log.py` in QEMU, on `raspi0` or on `BOARD`. The master is 80 in every file.

| File | Radio tunes | Effects | Recordings | Games | Session |
|---|---|---|---|---|---|
| `levels-before.wav` | 100 | 100 | 100 | 100 | The level session |
| `levels-default.wav` | 30 | 100 | 80 | 50 | The level session |
| `levels-radio-20.wav` | 20 | 100 | 80 | 50 | The level session |
| `levels-radio-40.wav` | 40 | 100 | 80 | 50 | The level session |
| `levels-games-40.wav` | 30 | 100 | 80 | 40 | The level session |
| `levels-games-70.wav` | 30 | 100 | 80 | 70 | The level session |
| `levels-sweep.wav` | 100, then down to 0 and back | 100 | 100 | 100 | The sweep session |

`levels-default.wav` uses the kernel's built-in levels, the ones a card with no level set starts at. The other files move one level away from them. Nobody has heard these files on a device. They come from QEMU's audio trace and the tool's model of the pin.

### How each session sets its levels

The six level files write the four levels under `[audio]` of the card's `PIPOS.CFG`, after the lines of the boot sound preview. Every session writes all four, also at 100, so no file depends on a built-in default. This needs no input and no card write. The sweep changes the radio level on DATA's audio page, since only the ROM changes a level while a sound plays. Each session checks that the kernel's `ev=config` line shows the master and the four levels it wrote, and that no `ev=levels` line came.

### The level session

The card has a `DEITRIX.SAV` with "UI sounds" on `Full`, with no hum, so the quiet parts stay quiet. The session:

- the boot, up to the weep
- the mode selector to INV, PAGE_NEXT, SELECT and BACK, then the mode selector back to RADIO
- DOWN and UP on RADIO
- SELECT on Morning, a tune, for 5 s from its first note
- the walk to Hearth, a recorded station, and SELECT, for 5 s from its first buffer
- the mode selector to DATA and TAPES, then Culvert: level 1 solved with a pause of 0.3 s after each turn, then Quit

Each input waits for its sound before the next one. The session then checks the trace:

- at least 6 notes of the tune, each at the radio level
- at least one buffer of the recording, each at the recordings level
- in the tape, the tick of 900 Hz, the connect notes 1320 then 1760 Hz and the solved tune 784, 988 and 1175 Hz, each tone at the games level
- every table at volume 80 with no gain, and the tables mode, tab, select, highlight, scroll, tape start, tape stop, the tuner twice and the weep
- no `op=gain` line, no `deitrix: save PIPOS.SET` line and no exception

### The sweep session

The card has every level at 100 and "UI sounds" off. So the file holds the boot, then the tune and nothing else, and a click would stand out. Morning plays for 2 s. The session opens DATA's audio page, adjusts Radio tunes and walks the radio level from 100 to 0 and back to 100 in steps of 5, with 0.25 s after each step. It holds 6 s, so the autosave stores the levels and the kernel drops the clicks that write owes. Then it ends adjusting, closes the page and stops the station on RADIO.

It checks the trace from the first step to the station's stop: all 40 steps came, the `op=gain` values follow the steps in order, at least 20 of them came, every audio line is a tone, a stop or a gain, no tone is a UI tone, one note plays under volume 80, and the last note before the stop is back at 80 with no gain. A step in a rest of the tune prints no `op=gain`, so fewer than 40 come. One run printed 37. A disk click may follow the station's stop. That is the device's own sound for the card write, after the checked part.

### The goals

`levels-preview-dumps` runs once per make run. It removes and writes four folders under `build/levels_preview/work/`: the kernel's buffers, the weep, Deitrix's tables and the radio tracks of `build/pcm/` cut by `tools/mkpcm.py --chunks` into the 8000-byte buffers Deitrix hands the kernel. The tool finds each buffer of a recording by its CRC.

Each goal removes its old log, warnings and WAV first. It saves the log in `build/levels_preview/work/<name>.log` and renders it with RobCo-Core's [`tools/audio_preview.py`](https://github.com/RobCo-Industries/RobCo-Core/blob/86b1ec35d62729a42d3b0797223030a8cd97fc1b/tools/audio_preview.py) into `build/levels_preview/levels-<name>.wav`. It fails when a check of the session fails, when the log is missing, when the tool prints a warning and when the file is silent. A missing chunk is a warning, so it fails the goal.

One session took 36 to 41 s on `raspi0`, and one goal 43 to 48 s with its render. All seven take about 6 minutes. Nothing commits the files, and the suite never collects the session: it runs only with `--levels-preview-log` and `--levels-preview`. No other goal runs these.

## Real hardware

No test runs on a real board. Each hardware run is recorded here by hand: the board, the commits, the exact serial log and what it shows. The runs below used Pip-OS `2d10c2c`. Nothing has run on hardware with the current pin, Pip-OS `c799276`, and no board has a holotape slot yet.

### Hardware checklist

| Check | State |
|---|---|
| The card from `make bootdir` boots Pip-OS and loads Deitrix | Done on a Zero W 1.1 only, 2026-11-24 |
| Every file of the sample card loads | Partial, on a Zero W 1.1, 2026-11-24: see [What each file showed](#what-each-file-showed) |
| Keys move through the tabs and views | Partial, on a Zero W 1.1, 2026-11-24: serial LEFT reached all five tabs. LEFT, RIGHT, DOWN, SELECT and BACK worked in STAT, INV, RADIO, DATA's TAPES and Culvert. The UP key, a note body and the MAP views are open. |
| The settings save reaches the card with the right bytes | Done for DEITRIX.SAV on a Zero W 1.1 only, 2026-11-24. Only the last of five writes was read back. |
| The settings save loads at the next boot | Done for DEITRIX.SAV on a Zero W 1.1 only, 2026-11-24, in run 2 |
| INV.SAV is written and loads | Open |
| The push of the list knob and the buttons | Open |
| The list knob, the submenu wheel, the tuner and the mode selector | Open |
| The volume wheel, the flashlight button, the power button and the control expander | Open |
| The picture on HDMI or an SPI panel | Open |
| Sound: key tones, tunes and PCM stations | Open |
| The clock chip | Open |
| A holotape starts and ends, Culvert included | Partial, on a Zero W 1.1, 2026-11-24: Culvert started, took keys, quit with status 0 and Deitrix resumed. A solved level, CULVERT.SAV and a holotape fault are open. |
| A power cut during a save | Open |
| The holotape slot: insert, pull, a bad card, a pull while a tape runs | Open. No board has a slot; the QEMU tests use Pip-OS's RAM card backend. |
| Any other board | Open |

The runs below used the dial and six buttons of the Pip-OS of their day, sent as keys over serial. Pip-OS now reads the four encoders on GPIO and the mode selector and the two buttons through the control expander. No run has tried these controls.

### Run 1: Pi Zero W 1.1, 2026-11-24

| Item | Value |
|---|---|
| Board | Raspberry Pi Zero W rev 1.1, BCM2835 |
| Revision code | `0x009000c1`, as `board_rev` in the boot log |
| Deitrix | [`ba21d5a`](https://github.com/RobCo-Industries/Deitrix/commit/ba21d5abb0a7cf8c46aaa2325f8b5cf4e72c31fd) |
| Pip-OS | `2d10c2c207e17dc8df4e9e8f3c50d60a3dff0bf3`, pinned by that Deitrix commit |
| RobCo-Core | `f5bba36132a0b10940898c681dde50b453bfffad`, inside that Pip-OS |
| Firmware | Raspberry Pi firmware tag `1.20260915` |
| Date | 2026-11-24 |
| Card | One 16 GB SDHC card, one FAT32 partition with an MBR, formatted on macOS. It held the 22 files of `make bootdir`, copied with `cp -RX`, with no `._*` file left. No `.dtb` file and no `overlays/` folder. |
| Serial | A CP2102 USB adapter at 3.3 V on header pins 6, 8 and 10, 115200 8N1 |
| Wired | Nothing else: no screen, no speaker, no buttons, no dial, no clock chip |

The boot log, exact:

```
@RC stage=pipos ev=boot midr=0x410fb767 soc=bcm2835 base=0x20000000 board_rev=0x009000c1 mem=0x1c000000 entry_mode=svc
@RC stage=pipos ev=mmu on=1
@RC stage=pipos ev=heap base=0x0006f8d0 size=3737392
@RC stage=pipos ev=tick hz=100
@RC stage=pipos ev=input gpio=0 serial=0 mini=0 script=0 repeat=0
@RC stage=pipos ev=audio_init rc=0 backend=pwm probe=ok
@RC stage=pipos ev=clock rtc=absent time=unset
@RC stage=pipos ev=card rc=ok
@RC stage=pipos ev=mount part=0 type=0x0b lba=8192 blocks=31107072 marker=1
@RC stage=pipos ev=config rc=ok path=/PIPBOY/PIPOS.CFG line=0 scheme=green line_delay_ms=150 volume=80 beep=1
@RC stage=pipos ev=gfx bb=0x00c00000 size=307200 user=0 heap_end=0x00400000
@RC stage=pipos ev=syscalls served=0000000f00ff07ff0003007f000ffffe
*************** PIP-OS(R) V7.1.0.8 ***************
COPYRIGHT 2075 ROBCO IND.
**************************************************
LOADER V1.1
EXEC VERSION 41.10
64K RAM SYSTEM
38911 BYTES FREE
@RC stage=pipos ev=holo count=1
1 HOLOTAPE FOUND
@RC stage=pipos ev=load path=/PIPBOY/ROM1.ROM size=71672 crc=0xacfaddef addr=0x00400000 name=DEITRIX
@RC stage=pipos ev=rom rc=ok name=DEITRIX version=0.1.0 size=71672 crc=0xacfaddef
LOAD ROM(1): DEITRIX 0.1.0
**************************************************
PIP-OS KERNEL INITIALIZED
PIP-OS READY
**************************************************
@RC stage=pipos ev=jump entry=0x00400000
deitrix: load PROFILE.INI gauges=4 attrs=6 about=3
deitrix: load ITEMS.INI items=14 categories=4
deitrix: load NOTES notes=4
deitrix: load MAP.INI maps=2 lines=16 places=12
deitrix: load RADIO.INI stations=5
deitrix: load RADIO/MORNING.TUN notes=49 ms=28800
deitrix: load RADIO/WALK.TUN notes=56 ms=14530
deitrix: load RADIO/LULLABY.TUN notes=19 ms=19994
deitrix: load RADIO/HEARTH.PCM bytes=256000
deitrix: load RADIO/DRIFT.PCM bytes=256000
deitrix: load DEITRIX.SAV missing tab=0 volume=80 sound=1 station=0
deitrix: load INV.SAV missing
deitrix: ready
```

Keys went to the PL011 as ANSI sequences, about 1.5 s apart. Each key gave two kernel lines, `@RC stage=pipos ev=key type=key src=serial code=<key> value=1`, then `value=0`. Deitrix answered:

```
right   -> deitrix: stat shows ATTRS sel=0 top=0
right   -> deitrix: stat about Deitrix=0.1.0 | Pip-OS=7.1.0 | ABI=1.2 | SoC=BCM2835 | RAM=448 MiB | Uptime=0d 00:01:01 | Time=no clock
right   -> deitrix: tab=INV
down    -> deitrix: inv cat=0 row=1          then: deitrix: save DEITRIX.SAV ok
select  -> deitrix: inv open=rope
back    -> deitrix: inv back row=1
left    -> deitrix: stat about ... Uptime=0d 00:01:09 ...   and: deitrix: tab=STAT
left    -> deitrix: stat shows ATTRS sel=0 top=0     then: deitrix: save DEITRIX.SAV ok
left    -> deitrix: stat shows STATUS
left    -> deitrix: tab=RADIO
select  -> deitrix: radio station=1 / deitrix: radio shows Playing Morning     then: deitrix: save DEITRIX.SAV ok
down x3 -> deitrix: radio row=1, row=2, row=3
select  -> deitrix: radio station=4 / deitrix: radio shows Playing Hearth      then: deitrix: save DEITRIX.SAV ok
down x2 -> deitrix: radio row=4, row=5
left    -> deitrix: radio volume=70
left    -> deitrix: radio volume=60          then: deitrix: save DEITRIX.SAV ok
```

No `deitrix: radio underrun` line and no `ev=exception` line appeared. The capture ran about 15 s after Hearth started.

The card, read on a computer afterwards:

- Pip-OS made `PIPBOY/SAVE/`. It was not among the copied files.
- `PIPBOY/SAVE/DEITRIX.SAV` holds 20 bytes: `44 58 53 54 01 00 01 00 d0 6b 77 b0 04 3c 01 04 00 00 00 00`.
- No `~DEITRIX.SAV` or `#DEITRIX.SAV` work file is left. No `INV.SAV`: the inventory did not change.
- The folder and the file carry the date 1 January 2026, since no clock chip was fitted.

The save bytes, checked against `dx_settings_encode` and `header` in `src/model/saves.c`:

| Bytes | Field | Value |
|---|---|---|
| `44 58 53 54` | Magic | `DXST` |
| `01 00` | Version | 1 |
| `01 00` | Record count | 1 |
| `d0 6b 77 b0` | CRC-32 of the 8 payload bytes | `0xb0776bd0`, which matches the payload |
| `04` | Last tab | 4, RADIO |
| `3c` | Volume | 60 |
| `01` | UI sounds | 1, on |
| `04` | Last station | 4, Hearth in the sample `RADIO.INI` |
| `00 00 00 00` | Reserved | 0 |

#### What each file showed

The boot lines come from `dx_content_load` in `src/content.c`. A `load` line with counts means the loader got that far. It does not mean every byte was used. The key sessions then touched a few files again.

| File | What the run showed | What stays open |
|---|---|---|
| `PROFILE.INI`, `ITEMS.INI`, `MAP.INI`, `RADIO.INI` | Read whole and parsed at boot, in both runs. The counts match the sample. STAT and INV used the profile and items in run 1. | Run 2 opened MAP, but the log shows no map drawn. Nothing was seen on a screen. |
| `NOTES/*` | Four files read whole at boot, for their titles only. Run 2 opened DATA, which listed four notes. | No note body was opened. |
| `MORNING.TUN`, `WALK.TUN`, `LULLABY.TUN` | Read whole and parsed at boot. Morning played from memory for about 6 s of its 28.8 s in run 1. | Walk and Lullaby never played. Nothing was heard. |
| `HEARTH.PCM`, `DRIFT.PCM` | Only the size from the folder entry at boot: 256000 bytes each. Hearth then streamed for about 15 s of its 32 s in run 1, with no underrun line. | Drift was never opened. The rest of Hearth and its loop were not reached. Nothing was heard. |
| `DEITRIX.SAV` | Missing at the first boot. Five writes logged `ok` in run 1, and the last was read back on a computer. Run 2 loaded it with `ok` and started on the saved tab, then logged one more write. | Reading the run 2 write back. |
| `INV.SAV` | Missing at both boots. Never written, as the inventory did not change. | Writing it and loading it. |
| `HOLO/CULVERT.HTP` | Pip-OS counted one holotape. In run 2, Deitrix launched it, it played level 1, quit with status 0 and Deitrix resumed. | A solved level, `CULVERT.SAV`, a holotape fault. Nothing was seen or heard. |
| `PIPOS.CFG`, `ROM1.ROM` | Pip-OS read both: `config rc=ok` and `rom rc=ok` with the CRC. | Nothing for this run. |

This run confirms that, on this board:

- The card from `make bootdir` boots Pip-OS, which loads Deitrix 0.1.0 from `ROM1.ROM`.
- Deitrix reads the sample card's data files at boot as the table shows and reaches `deitrix: ready`. It reads only the size of the two PCM files.
- Serial keys LEFT, RIGHT, DOWN, SELECT and BACK move through STAT, INV and RADIO. They open and close an item, pick two stations and change the volume.
- Deitrix logs five DEITRIX.SAV writes. The file left on the card has the expected bytes, and no work file is left.

This run does not show:

- Any picture: no screen was wired. Nothing was drawn where anyone could see it.
- Any sound: no speaker was wired. `backend=pwm` and `Playing` show only that the calls did not fail.
- GPIO buttons or the dial. `gpio=0` shows only that the backend started with nothing wired.
- The DATA and MAP tabs, any note body, the map, or the UP key.
- Walk, Lullaby or Drift playing, or Hearth past about 15 s.
- The clock chip, a holotape launch, Culvert, INV.SAV, a reboot that loads the save, or a power cut during a save.
- Any other board, or any other commit of Deitrix or Pip-OS. Pip-OS `2d10c2c` has no SPI panel backend and no ABI 1.3.

### Run 2: the same Pi Zero W 1.1, 2026-11-24

Run 2 used the same board, card, files, commits, firmware and serial wiring as run 1. Nothing else was wired. Between the runs, a computer read `PIPBOY/SAVE/DEITRIX.SAV` from the card. Nothing on the card was changed. Run 2 was the second power-on of that card.

The boot log matched run 1 up to `deitrix: load RADIO/DRIFT.PCM bytes=256000`. Then it read:

```
deitrix: load DEITRIX.SAV ok tab=4 volume=60 sound=1 station=4
deitrix: load INV.SAV missing
deitrix: ready
```

`ok` comes from `dx_settings_decode` in `src/model/saves.c`, called by `dx_content_load_saves` in `src/content.c`. It means the file had the `DXST` magic, version 1, one record of the right size and a CRC that matched. The four values on the line are the ones applied. They match the bytes read back after run 1. `dx_content_load_saves` then hands the volume and the UI sound setting to the platform.

Keys went over serial as in run 1. Each key gave the same two `ev=key` lines. Five LEFT presses from the start tab gave:

```
deitrix: tab=MAP
deitrix: data notes sel=0 top=0 count=4
deitrix: tab=DATA
deitrix: tab=INV
deitrix: tab=STAT
deitrix: tab=RADIO
```

The first LEFT gave MAP, the tab left of RADIO, so Deitrix started on the saved tab 4. The fifth LEFT wrapped from STAT back to RADIO. The MAP tab logged only `tab=MAP`. The map screen logs nothing on the first frame after the tab opens, so the log neither shows nor rules out a drawn map.

Then LEFT, LEFT, RIGHT and SELECT:

```
left    -> deitrix: tab=MAP
left    -> deitrix: data notes sel=0 top=0 count=4 / deitrix: tab=DATA
right   -> deitrix: data tapes sel=0 top=0 count=1 |      then: deitrix: save DEITRIX.SAV ok
select  -> deitrix: data launch CULVERT.HTP
           @RC stage=pipos ev=holo_start name=CULVERT.HTP
           culvert: load rc=-2
           culvert: title
```

`ev=holo_start` is the kernel entering a holotape, per Pip-OS `docs/BOOT.md`. `culvert: load rc=-2` prints the return of `pip_read_save("CULVERT", ...)` in `holotapes/culvert/main.c`. -2 is `-PIP_ENOENT` in `pipos/abi.h`: no Culvert save exists yet. The game then starts with no solved levels.

In the game:

```
select  -> culvert: level n=1 w=5 h=4 seed=0x128f528f
right   -> culvert: cursor x=3 y=2
select  -> culvert: turn x=3 y=2 connected=7
down    -> culvert: cursor x=3 y=3
select  -> culvert: turn x=3 y=3 connected=7
select  -> culvert: turn x=3 y=3 connected=7
left    -> culvert: cursor x=2 y=3
select  -> culvert: turn x=2 y=3 connected=6
back    -> culvert: pause
down    -> culvert: menu item=1
down    -> culvert: menu item=2
select  -> culvert stats: grid draws=8 ms=70
           culvert: exit rc=0
           @RC stage=pipos ev=holo_exit status=0
           deitrix: data tape rc=0
           deitrix: data tapes sel=0 top=0 count=1 | Tape ended, status 0.
left    -> deitrix: data notes sel=0 top=0 count=4
```

What these lines mean, from the code:

- `connected=` is the number of tiles the water reaches after the turn, from `cv_flood` in `holotapes/culvert/logic.c`. Level 1 has 20 tiles, so the level was not solved.
- Item 2 of the pause menu is Quit.
- `grid draws` counts the frames in `apply` in `holotapes/culvert/main.c` that redrew the whole screen or the whole grid, outside the title and the exit. Here that is the level start, four turns, the pause and two menu moves. Cursor moves are not counted.
- `ms` is the sum of `pip_ticks_ms` around `cv_draw` for those frames. `ticks_ms` moves in steps of 10 ms, so each frame reads as 0, 10 or more. The frames were drawn to memory, with no screen wired. The number is one sample on one board, not a benchmark.
- `ev=holo_exit status=0` is the kernel's line when a holotape calls `exit` or returns, per Pip-OS `docs/BOOT.md`. Culvert returned 0 from `pip_main`.

No `ev=exception`, `ev=panic`, `rom_kill` or `holo_kill` line appeared.

This run confirms that, on this board:

- The DEITRIX.SAV written in run 1 loads at the next boot, and Deitrix starts on the saved tab.
- Serial LEFT reaches all five tabs and wraps. RIGHT opens the TAPES sub-tab.
- Deitrix launches `CULVERT.HTP`. Pip-OS logs `holo_start`, the game reads no save, takes keys, starts level 1, moves the cursor, turns tiles, pauses and quits.
- The holotape ended by itself with status 0. Pip-OS logged `holo_exit`, Deitrix got the status back, showed it in TAPES and kept taking keys.

This run does not show:

- Any picture or sound. Nothing was wired.
- A drawn map, any note body, or the UP key.
- A solved level, a `CULVERT.SAV` write or load, or the title's Continue entry.
- A holotape fault or a kill. None was provoked, so the sandbox's kill path is not tested here.
- INV.SAV: still missing, as the inventory did not change.
- The card after this run. It was not read on a computer.
- GPIO buttons, the dial, the clock chip, a power cut during a save, or any other board or commit.

## Goldens

After a deliberate change to the screen, write the goldens again on one board, then check every board:

```sh
make sdimage kernel gallery venv
DEITRIX_UPDATE_GOLDEN=1 .venv/bin/pytest tests --board raspi2b
make test-target
```

Look at each changed PNG before you commit it.

The footer names the controls of the device. That changed 41 goldens: the STAT, INV, DATA, MAP and RADIO views with a hint of their own, the TAPES list of the Culvert tests, and the gallery's LIST, TEXT, detail and TABS. 38 of them changed in the footer band only. These goldens show:

| Golden | Shows |
|---|---|
| `gallery_list.png`, `gallery_list_end.png` | The LIST tab with the hint `TURN: move  PUSH: open` |
| `gallery_text.png`, `gallery_text_end.png` | The TEXT tab with the hint `TURN: scroll` |
| `gallery_tabs.png` | The TABS tab with the text "The wheel changes the page." and "After the last comes the first." |
| `stat_about_top.png` | The top of STAT's ABOUT page, with the Pip-OS row at `0.1.0` and the ABI row at `1.0` |
| `inv_empty.png`, `map_empty.png`, `map_no_places.png` | The empty states, with the shell's hint `MODE: change tab` |
| `data_setter.png` | The clock setter on the month at 2026-02-01 07:00, with the hint `TURN: set  PUSH: next  HOLD: back` and the last row "The last push stores it, 0 seconds." |
| `gallery_bar.png`, `gallery_kv.png`, `gallery_font.png`, `gallery_icon.png`, `gallery_tabs.png` | The gallery tabs without a hint of their own, with the shell's hint `MODE: change tab` |

DATA gained a fourth sub-tab, SETTINGS. That changed the sub-tab row of 13 goldens in the box `344,44,472,84`, the label's box: `data_notes.png`, `data_note.png`, `data_notes_empty.png`, `data_tapes.png`, `data_tapes_empty.png`, `data_tapes_status.png`, `data_tapes_fault.png`, `data_tapes_slot.png`, `data_tapes_slot_notice.png`, `data_clock_none.png`, `data_setter.png`, `culvert_tapes.png` and `culvert_tapes_return.png`. These goldens show:

| Golden | Shows |
|---|---|
| `data_settings.png` | SETTINGS with its `Audio` row selected, `Tape autorun` with `On`, and the hint `TURN: move  PUSH: open` |
| `data_audio.png` | The audio page on Radio tunes, the levels 40, 100, 50 and 30, with the hint `TURN: move  PUSH: adjust  HOLD: back` |
| `data_audio_adjust.png` | Games adjusted to 35 with the `>` mark, the line `Turn to set the level. Push when done.` and the hint `TURN: level  PUSH: done` |

RADIO lost its Volume and UI sounds rows and the rule over them. That changed `radio.png`, `radio_playing.png`, `radio_nothing.png` and `radio_restored.png` in the box `0,344,640,430`, the body from that rule down. `radio_empty.png` changed in that box and in the footer, which shows the shell's hint `MODE: change tab`. `data_audio.png` and `data_audio_adjust.png` did not change: the page draws its gauge rows with the same pixels.
The volume wheel added `volume_wheel.png`: STAT with the `VOLUME` row at 70 in the footer. It was written on `raspi2b` and checked against STAT's first frame with `golden_diff.py --allow footer tests/golden/stat.png tests/golden/volume_wheel.png`, which exits 0: the two differ in the footer band only.

Culvert's hints name the device. That changed six goldens, each in the box of its hint only, in screenshot pixels as `x0,y0,x1,y1`. `culvert_title.png` and `culvert_title_continue.png` show `TURN: choose  PUSH: confirm` in `64,436,576,468`. `culvert_level1.png`, `culvert_mid.png` and `culvert_pause.png` show `HOLD: menu` in the header, `456,10,616,42`. `culvert_solved.png` shows `HOLD: menu` in that box and `PUSH: next level` in `176,244,464,276`. They were written on `raspi2b` and checked against the old PNGs with `golden_diff.py --allow <box>`, which exits 0 for each.

TAPES names the kinds of items. That added `data_tapes_kinds.png`: LINETEST selected with its icon and `GAME`, then `Field recording` with `AUDIO`, `A note` with `TEXT` and `From later` with `?`. No row reads `Level data` or `Field journal`. It was written on `raspi2b` and checked against `data_tapes.png` with `golden_diff.py --allow 0,128,640,224 tests/golden/data_tapes.png tests/golden/data_tapes_kinds.png`, which exits 0 with 3348 changed pixels, all in the body: rows 1 to 3 of the list.

The audio player added two goldens, and none changed. Both were written on `raspi2b`:

| Golden | Shows | Check |
|---|---|---|
| `radio_tape.png` | RADIO on Morning with `Playing tape` and `Dance band` under the rule | `golden_diff.py --allow 0,268,640,332 tests/golden/radio.png tests/golden/radio_tape.png`: 2760 pixels, all in the body |
| `data_tapes_playing.png` | TAPES with `Dance band` reading `PLAYING`, `From later` selected, and "This item needs a newer system." under the list | `golden_diff.py --allow 0,96,640,224 --allow 0,394,640,430 --allow footer tests/golden/data_tapes_kinds.png tests/golden/data_tapes_playing.png`: 44216 pixels, 41320 in the body and 2896 in the footer |

A tape that starts by itself added `data_tapes_label.png`: the heading `Field journal`, then `Intro`, `Side A` and `Side B` with `SLOT AUDIO`, `Side A` selected, `Line test tape` with `GAME`, and the hint `TURN: move  PUSH: play`. It was written on `raspi2b` and checked with `golden_diff.py --allow 0,96,640,256 --allow footer tests/golden/data_tapes_slot.png tests/golden/data_tapes_label.png`: 41124 pixels, 38260 in the body and 2864 in the footer, none outside. `tests/golden` holds 64 files.

To prove that a change stayed in one band of the screen, keep the old PNG, write the new one, then compare them:

```sh
cp tests/golden/stat.png /tmp/stat-old.png
DEITRIX_UPDATE_GOLDEN=1 .venv/bin/pytest tests/test_deitrix.py --board raspi2b
.venv/bin/python tests/tools/golden_diff.py --allow header /tmp/stat-old.png tests/golden/stat.png
```

`--allow` takes a band, `header`, `subtabs`, `body` or `footer`, or a box `x0,y0,x1,y1` in picture pixels, and can repeat. The bands follow `src/ui/ui.h` and `src/ui/subtabs.h`, doubled for the 640x480 screenshot. The tool prints the changed pixels in all, in each band and outside the allowed regions, with the box around those. It exits 0 when no changed pixel lies outside the allowed regions, 1 when one does, and 2 on bad arguments, a file it cannot read, two sizes, or a band name for a picture that is not 640x480. It needs Pillow, so it runs with `.venv`. It proves only where the pixels changed, not that the new pixels are right: look at the picture too.
