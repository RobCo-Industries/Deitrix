# Architecture

Deitrix is one ROM image. Pip-OS loads it at `0x00400000`, starts it in user mode and calls `pip_main()`. The ROM never returns.

## Source layout

### `src/main.c`

The entry and the main loop. `dx_main()` starts the ROM, then runs `dx_app_step()` forever. `src/app.h` declares the loop's state and the service interface, so the host tests can run it one step at a time.

### `src/content.c`

The one copy of the model the ROM keeps. `dx_content_load()` reads every content file once at start, `dx_content_load_saves()` applies the saves on top. Screens read the model through small accessors, such as `dx_content_items()`. See [The data model](#the-data-model).

### `src/platform/`

The only code that calls Pip-OS. `platform.c` defines `pip_main()` and wraps the system calls Deitrix uses behind `platform.h`: the scheme colour, the clock, the tick counter, `wait_event`, `log`, `tone`, the drawing table, whole-file reads, file handles, `dir_list`, the saves, the audio calls, the system information with `hw_flags`, the holotape calls and the slot's `holo_eject_event`. It also wraps two libpip functions, `pip_ini_parse` and `pip_crc32`, as `dx_ini_parse` and `dx_crc32`. Nothing outside this folder includes a `<pipos/...>` header.

The host tests link `tests/host/fake_platform.c` in its place. It has an in-memory card, a save store, a recorded audio voice that plays against its tick counter, and a settable clock. Its `dx_ini_parse` and `dx_crc32` call RobCo-Core's `ini.c` and `crc32.c`, the code libpip wraps, so the host tests run the same parser as the ROM.

### `src/model/`

Pure data code, with no drawing and no system calls. `mode.c` turns a read of the mode selector into the shell's answer: a position, none or absent. `clock.c` turns Unix seconds into the minute of the day, its `HH:MM` text and the wait to the next minute. The other files are the data model: see [The data model](#the-data-model).

### `src/services/`

The background services: the radio, the hum, the autosave, the uptime and the tape slot. `sfx.c` holds the hum service with the sound effects. See [Services](#services).

### `src/ui/`

The UI framework: the core types in `ui.h`, the frame every tab shares, and the widgets. See [The UI framework](#the-ui-framework).

### `src/screens/`

One file per tab, each defining one `dx_screen_t`: `stat.c`, `inv.c`, `data.c`, `map.c` and `radio.c`. `table.c` lists them in tab order. Every tab is built, see [Screens](#screens). `stat_draw.c` draws STAT's name and gauges. DATA keeps TAPES in `data_tapes.c`, CLOCK in `data_clock.c`, SETTINGS in `data_settings.c` and its audio page in `data_audio.c`.

### `holotapes/`

The holotapes that ship on the card, one folder each. See [Holotapes](#holotapes).

### `assets/`

The icons, as plain PBM files. `tools/pbm2c.py` turns them into `build/gen/icons.c` at build time. That file is not committed.

### `content/`

The sample content of the card: `PIPBOY/DATA/` with the profile, items, notes, maps, stations and tunes. `make card-tree` copies it to `build/card/` and adds the two PCM tracks from `tools/mkpcm.py`. `make sdimage` and `make bootdir` copy `build/card/` to the card root. The formats are in [CONTENT.md](CONTENT.md).

### `tests/`

`tests/host/` holds the C host tests, the fake platform and the `pbm2c.py` test. `tests/tools/` holds the tests of the content tools. `tests/gallery/` holds the widget gallery's screens. `tests/*.py` are the QEMU tests, with their screen goldens in `tests/golden/`. See [TESTING.md](TESTING.md).

## The UI framework

### The platform seam

`platform.h` declares `dx_gfx_t`, a table of drawing functions: `clear`, `line`, `rect`, `text`, `polyline`, `arc`, `blit1`, `clip` and `present`. Each call takes its own colour, so no drawing state carries over between calls. `platform.c` maps each one to the Pip-OS call that does it: it sets the colour with `set_color`, then draws. `blit1` fills a background rectangle first when one is given, because `blit_1bpp` draws set bits only. Arguments outside the kernel's limits draw nothing. `DX_COLOR_NONE` is a transparent text background.

Every platform call that starts a sound takes its kind first: `DX_SOUND_RADIO`, `DX_SOUND_SFX`, `DX_SOUND_RECORDINGS` or `DX_SOUND_GAMES`, the values of Pip-OS's `PIP_SND_*`. These are `dx_plat_tone`, `dx_plat_play_seq`, `dx_plat_sample` and `dx_plat_sample_queue`. So no sound starts without a kind. Each of the four calls sets the kind with `sound_kind`, starts the sound, and sets the kind before back when the first call returned 0 or more. A play keeps the kind it started with, so the kind in force is sfx again whenever a platform call returns. No code above `platform.c` holds a kind. A failed kind call never stops the sound. A queued sample that joins a play keeps that play's kind. `dx_plat_master()` reads the master level with `sound_level` and sets nothing. When the read fails it returns a negative value.

Three calls reach the sound levels. `which` is a kind or `DX_LEVEL_MASTER`, 4, the value of `PIP_LEVEL_MASTER`. `dx_plat_level(which)` reads a level with `sound_level(which, PIP_LEVEL_ASK)`. `dx_plat_level_set(which, level)` sets one and returns the level before. `dx_plat_levels_store()` calls `sound_store`, which writes the master and the four levels to `/PIPBOY/PIPOS.SET`. Each passes the kernel's error code on, such as `DX_EIO` or `DX_ENOSPC`.

The seam passes Pip-OS's events through as they are: `DX_EV_BUTTON`, `DX_EV_DIAL`, `DX_EV_TAPE`, `DX_EV_MODE` and `DX_EV_SYSTEM`. The one button is `DX_BTN_PUSH`, the push of the list knob. Its values are `DX_PRESS_RELEASE`, `DX_PRESS_DOWN`, `DX_PRESS_LONG` and `DX_PRESS_CLICK`, so a push ends as press, release and click, or as press, long push and release. A dial event's code names one of three dials: `DX_DIAL_LIST` for the list knob, `DX_DIAL_SUB` for the submenu wheel and `DX_DIAL_TUNE` for the tuner. Its value is the signed detent count. The seam passes an unknown type or code through too, and the UI drops it.

`dx_plat_mode()` reads the mode selector with `pip_read_mode()` and hands the result to `dx_mode_from()` with the `hw_flags` of `sys_info`. It gives one of three answers. A read of 0 or more is the position, as it is: the shell judges a position past the last tab. A failed read is `DX_MODE_NONE` when `hw_flags` has `DX_HW_CONTROLS`, so a selector is there and gave no position yet. Without that bit it is `DX_MODE_ABSENT`. Pip-OS sets `DX_HW_CONTROLS` when the control expander answered at boot. QEMU has no expander unless a test adds one, so there the read answers absent before the first mode key since boot.

`dx_plat_holo_open()` opens an item of a tape by name with `holo_open`, at byte 0 of its file. Pip-OS looks on the tape first, then on the boot card. `dx_plat_file_seek()` sets the position of the next read with `file_seek`. A handle of an item of the tape goes dead when the tape leaves: `dx_plat_file_read()` and the seek then answer `DX_ENODEV`, and every other error stays `DX_FILE_ERROR`. A read of no byte answers `DX_ENODEV` on a dead handle and 0 on a live one. The ROM does not ask the kernel whether it has the two calls. A Pip-OS without them answers `DX_ENOSYS`.

`dx_plat_holo_events()` hands on four bits of `holo_eject_event`: `INSERTED`, `REMOVED`, `BAD` and `DX_HOLO_EV_AT_BOOT`, bit 3, which marks the one report of a card that was in at power-on. It drops every bit above them.

The host fake gives a recorder instead. Each call becomes one line of a draw list, for example `text 8 4 "STAT" fg none s1`. Colours that match the theme print as `fg`, `dim`, `faint` or `bg`.

### The theme

`dx_theme_from_fg()` builds the theme from the scheme colour Pip-OS reports in `gfx_info`. `dim` is that colour at 1/2 per channel and `faint` at 1/4. `bg` is black. No other code names a colour.

### Events and routing

`dx_ui_translate()` turns one Pip-OS event into a number of unit steps and the `dx_ui_event_t` of one step. `dx_app_input()` routes that event once per step, with `repeat` 0 on the first and 1 on each further one. So `repeat` now means a further detent of one turn. No control repeats in time.

| Pip-OS event | UI event | Steps |
|---|---|---|
| List knob, a turn | `DX_UI_UP` back, `DX_UI_DOWN` forward | One per detent, at most `DX_TURN_MAX`, 8 |
| Submenu wheel, a turn | `DX_UI_PAGE_PREV` back, `DX_UI_PAGE_NEXT` forward | One per detent, at most `DX_TURN_MAX` |
| The push, a click | `DX_UI_SELECT` | 1 |
| The push, a long push | `DX_UI_BACK` | 1 |
| Mode selector | `DX_UI_MODE`, the position in `value` as the event sent it | 1 |
| Tuner, a turn | `DX_UI_TUNE_DOWN` back, `DX_UI_TUNE_UP` forward | One per detent, at most `DX_TURN_MAX` |
| A press, a release, a system event, a slot event, anything unknown | None | 0 |

A turn of 0 detents gives no step. Pip-OS times the long push: 600 ms unless its `PIPOS.CFG` says else. The page events name a page, not a key, because the device's tab comes from a selector with one position per tab, and its sub-pages from a wheel.

The navigation rule:

- In a detail view or any nested level, only BACK means "back one level". The page events page from every view: INV's detail, DATA's open note, DATA's clock setter, DATA's audio page and MAP's detail close the view and page on each page event. With one page the screen ignores them and the view stays.
- At the top level of a tab, the page events move between sub-tabs. Past the last sub-tab comes the first, and before the first the last. When the screen ignores a fresh one, as on a tab with one page, the shell plays the deny sound. The shell ignores BACK too, so BACK never changes the tab. An ignored BACK plays the deny sound, like an ignored UP, DOWN or SELECT.
- Only the mode selector changes the tab.

A screen that keeps a depth tests `dx_ui_is_back()`. It is true for `DX_UI_BACK` alone, further detents too. So the long push and the console's Backspace work the same.

A screen that edits a value tests `dx_ui_turn()`. It gives 1 for a list knob detent clockwise, `DX_UI_DOWN`, -1 for one back, `DX_UI_UP`, and 0 for any other event. Clockwise is the next row in a list and the larger value in an editor, so an editor never names UP or DOWN.

The SDK seals the ROM and Culvert for ABI 1.0, the version its headers implement. Pip-OS reports ABI 1.0 and refuses an image built for another major, such as one of an older SDK that says 2.0. STAT's ABOUT page shows `ABI 1.0`. Deitrix calls `holo_eject_event`, `sample_rate`, `sound_kind`, `sound_level` and `read_mode`, as the ABI defines them. It compares no ABI version: it reads `hw_flags` for what a device may lack.

Only RADIO takes the tuner's events. Every other screen ignores them, and the shell plays the deny sound for a fresh one. Pip-OS handles the volume wheel, the flashlight button and the power button itself, and sends a `DX_EV_SYSTEM` event for each. The translation drops the type, and the shell takes the volume wheel's event before it: see [The volume service](#the-volume-service). The screen event, code `DX_SYSEV_SCREEN`, carries the new screen state: `DX_SCREEN_OFF`, `DX_SCREEN_ON` or `DX_SCREEN_LIGHT`. The shell takes it as the light's state, never as a toggle: see the routing steps below. The volume wheel moves the master by 5 per detent, on every tab and while a holotape runs, and its event, code `DX_SYSEV_MASTER`, carries the new master. It comes at a limit too, with the level unchanged. The buttons turn the screen white, off or on. Pip-OS paints the white itself, and Deitrix draws on in the light. Off puts Deitrix in standby: see [Standby](#standby). The power button held 3 s, or `[input] power_hold_ms`, halts Pip-OS with no event first. A change made in the last 2 seconds before the halt, so while you hold the button, is lost. With `[input] power_hold_ms` under 2500, a change made just before the press can be lost. While a holotape runs the ROM writes nothing, so a turn of the volume wheel made then is stored only after the tape ends. A card that refuses the write loses the change, as at any other time. On a board, the four encoders sit on GPIO and the mode selector and the two buttons sit on the control expander. None of it is tried on hardware.

The shell sets the tab by position. A mode event never reaches a screen and never plays the deny sound. The shell does not trust the event's value. It reads the mode with `dx_plat_mode()` and uses that read:

- A position below the tab count that is not the tab shown changes the tab: `leave`, `enter`, the save's last tab, the mode sound, the redraw and the `deitrix: tab=` line.
- The tab shown changes nothing: no `leave`, no `enter`, no redraw, no sound and no log line.
- `DX_MODE_NONE` changes nothing. The event's value is not used then.
- A position at or past the tab count, or any other negative value, changes nothing.
- `DX_MODE_ABSENT`: the event's value takes the read's place, under the same rules.

So when the selector passes two positions before the shell reads the first event, the first event already lands on the last position and the second finds the tab shown.

A `PIP_EV_TAPE` event is not a control. The shell does not route it: it only wakes the services, and the tape slot service asks Pip-OS what changed.

The app shell routes each step:

1. While the screen is in the light, every step but a mode event is dropped first: no screen sees it, no sound plays, nothing is redrawn and the notice stays. A screen event with `DX_SCREEN_LIGHT` turns the light on and logs `deitrix: light on`. One with `DX_SCREEN_ON` or `DX_SCREEN_OFF` turns it off, logs `deitrix: light off` and redraws. A value that changes nothing, or one out of range, does nothing. While a holotape runs the tape gets the screen event, so a light still on at the tape's end counts as off.
2. While the shell has a notice, any routed step ends it and asks for a redraw.
3. A mode event sets the tab by the rules above. The screen does not see it.
4. Every other step goes to the active screen. It returns `DX_UI_IGNORED`, or `DX_UI_HANDLED`, optionally with `DX_UI_DIRTY` to ask for a redraw and `DX_UI_RESYNC` when the kernel's input state may have changed without an event, as while a holotape ran.
5. With `DX_UI_RESYNC` the shell reads the mode once. A position below the tab count that is not the tab shown changes the tab, as a mode event does. Any other read changes nothing. The change plays the sound of any tab change. With `DX_UI_SOUNDED` in the result no other sound plays.
6. Anything the screen ignores does nothing. A fresh ignored page event plays the deny sound, a further detent plays nothing.

The rule on further detents is the same on every tab. A screen opens or closes a nested view on a fresh SELECT or BACK only, and ignores a further detent of either. Each detent of a wheel turn pages, from a nested view too. Further detents also reach the screen for UP and DOWN in lists and text, INV's count, the master on DATA's audio page, and the clock setter's fields.

A tab change calls `leave` on the old screen and `enter` on the new one, then redraws.

### Footer hints

The footer names the controls that do something in the current state. Every hint follows one style, set in `ui/frame.h`:

- Each group is `KEY: action`. The keys are `TURN`, `WHEEL`, `TUNER`, `PUSH`, `HOLD` and `MODE`. They name a turn of the list knob, the submenu wheel, the radio tuner, the push of the list knob, its long push and the mode selector.
- Two spaces separate the groups.
- `TURN`, `WHEEL` and `TUNER` come first, then `PUSH`, then `HOLD`.
- A hint has at most 38 characters, so it keeps one column free on each side.
- No screen hint names the tab change. The header shows the tabs, and the mode selector always changes them. A hint for every state would not fit with the tab words in 38 characters. A state with no control of its own shows the shell's hint, `MODE: change tab`.
- `WHEEL` shows only where it does something other than paging, or where paging is the only thing to do. The sub-tab row shows the pages.
- Only RADIO's station rows name `TUNER`, since only RADIO takes the tuner's events.

`tests/host/test_hints.c` walks every state on three cards and checks each hint against these rules and this table:

| Tab | State | Hint |
|---|---|---|
| STAT | STATUS, ABOUT, ATTRS with at most 1 attribute | `WHEEL: page` |
| STAT | ATTRS with 2 or more attributes | `TURN: move` |
| INV | List | `TURN: move  PUSH: open` |
| INV | Empty category, two or more categories | `WHEEL: page` |
| INV | Empty category, the only one | `MODE: change tab` |
| INV | Detail | `TURN: +/-  PUSH: mark  HOLD: list` |
| INV | No items | `MODE: change tab` |
| DATA | NOTES list | `TURN: move  PUSH: open` |
| DATA | NOTES, TAPES without entries | `WHEEL: page` |
| DATA | Note open, longer than the screen | `TURN: scroll  HOLD: list` |
| DATA | Note open, short | `HOLD: list` |
| DATA | TAPES list on a program, also with a result line such as "Tape ended, status 0." or "Save failed. Push again runs it." | `TURN: move  PUSH: run tape` |
| DATA | TAPES on an audio item that is not current, also on one whose push failed | `TURN: move  PUSH: play` |
| DATA | TAPES on the audio item that plays | `PUSH: pause  HOLD: stop` |
| DATA | TAPES on the paused audio item | `PUSH: resume  HOLD: stop` |
| DATA | TAPES on a text item or a kind above 5 | `TURN: move` |
| DATA | CLOCK | `PUSH: set time` |
| DATA | Setter, on the year, month, day or hour | `TURN: set  PUSH: next  HOLD: back` |
| DATA | Setter, on the minute | `TURN: set  PUSH: store  HOLD: back` |
| DATA | SETTINGS, on `Audio` | `TURN: move  PUSH: open` |
| DATA | SETTINGS, on `Tape autorun` | `TURN: move  PUSH: change` |
| DATA | Audio page, on a row | `TURN: move  PUSH: adjust  HOLD: back` |
| DATA | Audio page, adjusting | `TURN: level  PUSH: done` |
| DATA | Audio page, UI sounds | `TURN: move  PUSH: change  HOLD: back` |
| MAP | Two or more places | `TURN: place  PUSH: open` |
| MAP | One place | `PUSH: open` |
| MAP | No place, two maps | `WHEEL: page` |
| MAP | No place and one map, or no map | `MODE: change tab` |
| MAP | Detail | `HOLD: map` |
| RADIO | Station | `TURN: move  TUNER: tune  PUSH: play` |
| RADIO | Station on air | `TURN: move  TUNER: tune  PUSH: stop` |
| RADIO | No stations | `MODE: change tab` |

### Sounds

Every sound in this section is sfx: the key tones, the weep, the tables and the hum. Pip-OS plays it at its sfx level. One tone is not: a step on DATA's audio page plays the MOVE tone as the kind of its row, with `dx_ui_sound_as()`. It takes the same gates as `dx_ui_sound()`, which calls it with sfx.

`dx_ui_sound()` plays a short tone through the platform: MOVE, SELECT, BACK or DENY. It plays nothing when the user turned UI sounds off in the settings, or while the radio plays. `dx_ui_sound_for()` picks it: MOVE for a tab change or a handled step that changed the screen, SELECT or BACK when the screen handled one, and DENY for UP, DOWN, SELECT, BACK, a page event or a tuner event that the screen ignored on a fresh step. Further detents never deny, and a mode event plays nothing. `DX_UI_SOUND` in `ui.h` turns every tone off when set to 0.

The weep is a short rising chirp under the first frame. The shell calls `dx_sfx_weep()` of `src/services/sfx.c` once, right after the first `present` and the `deitrix: ready` line. It sets the sample rate to 37500 Hz, plays the 5250 bytes of `dx_weep` with `sample` and sets the rate before back at once. The play keeps its rate, so later samples, such as the radio's, play at 8000 Hz again. `dx_sfx_weep_allowed()` makes the choice, from plain values so the host tests cover every case. The weep stays silent when:

- UI sounds are off in the settings.
- The radio plays.
- `sys_info` fails: its `hw_flags` read as 0.
- `hw_flags` lacks `PIP_HW_AUDIO`: no audio driver.
- `hw_flags` lacks `PIP_HW_AUDIO_MID`: the output rests low, so a sample would start and end with a thump. Pip-OS sets this bit only with `[audio] system_sound` on, so a stock card plays no weep.

The table is two glides summed. The bright one runs from 2344 to 4500 Hz by a constant ratio over 140 ms, with a peak of 66.9 steps and its second harmonic 10 dB under, 21.1 steps. The lower one starts 10 ms in and runs from 700 to 2300 Hz over 130 ms, also by a constant ratio, with a peak of 17.6 steps. Each fades in over 10 ms and out over 15 ms. The first and last bytes are 128. `tools/mkweep.py` writes `src/services/weep_table.c` and `.h` from `tools/weep_params.json`, with the exact arithmetic of Pip-OS's `tools/sound_table.py`, so the bytes are the same on every machine. The files are committed. `make weep-table` writes them again, and `make weep-table-check` stops the ROM and host test builds when they are stale.

The table sounds come from `src/services/sfx_table.c`, see [CONTENT.md](CONTENT.md#sound-effects). The "UI sounds" setting has four values: 0 off, 1 on, 2 full, 3 full with the hum. The shell calls `dx_ui_sound_event()` with the sound and whether the tab changed. With full, `dx_ui_sound_table()` picks one table per event through `dx_sfx_play()`. A move plays `mode` when the tab changed, which only the mode selector or the read after a holotape does, else `tab` with the result flag `DX_UI_TAB_MOVED`, else `scroll` with `DX_UI_ROW_MOVED`. A select plays `select` and a back plays `highlight`. Deny keeps its tone. Every other sound, and a table that cannot play, falls back to the tone. `dx_sfx_play()` follows the weep's rules: both audio flags and no radio. It sets the rate to 37500 Hz, starts the table with `sample` and sets the rate before back at once. It never waits for the play. DATA's audio page offers full and full with the hum only when `dx_sfx_full()` says the kernel set both flags. A saved 3 on a kernel without them plays the tones, as a saved 2 does.

### The hum

Value 3 adds the hum, a quiet loop under the other sounds. Pip-OS plays one sound at a time, so the ROM keeps the hum going itself. The rule: a sound over a loop is a head, with the loop's rest queued behind it.

- At start the hum service mixes each of the eight tables with the hum's first bytes into a static buffer: `head[i] = clamp(shot[i] + bed[i] - 128, 0, 255)`. `dx_sfx_mix()` is the pure function, and `DX_SFX_HEADS_SIZE`, the sum of the header's head lengths, sizes the buffer: 56 732 bytes of BSS.
- The hum is two parts of 43 326 and 43 325 bytes, since `sample` takes 65536 bytes at most. Part one starts with `sample`. Every 250 ms, `DX_HUM_POLL_MS`, the service queues the next part with `sample_queue` when the queue is free, so the parts take turns with no gap. When nothing plays, it starts part one again.
- While the hum runs, `dx_sfx_play()` starts the table's head with `sample` and queues the rest of part one behind it. Part two comes next. With value 2, or while the hum does not run, the same call plays the plain table.
- `dx_hum_step()` is the top-up as a pure state machine. Off, it stops the hum once. With the radio on, it stops running and leaves the voice to the radio. When another sound took the voice, it waits for `audio_status` to read idle, then starts part one.
- Leaving value 3 stops the hum at once through `dx_hum_leave()`, in the same pass as the change, from the row's keys or a settings load: it cuts the hum or a head over it, never a tone or a plain sound, and logs `deitrix: sound left hum t_ms=`. Entering value 3 waits for the next top-up.
- A tone, the weep and a plain table call `dx_hum_halt()`: they replaced the hum, so the service waits for their end. A tone after a key is never cut: the service keeps its own period, and the wake of every service after a key does not top it up early.
- A station calls `dx_hum_halt()` before its `tuner` sound, so the tuner plays plain. The tuning state then still sees the tuner end through `audio_status`, as on value 2. A stop's `tuner` plays plain too. The hum starts again at the next top-up after it.
- A tape launch calls `dx_hum_halt()` before `tape_start`, so the start sound plays plain and the 500 ms wait ends with it. Pip-OS stops every sound at the launch and the return. `tape_stop` plays plain, and the hum starts again at the first top-up after it ends.
- Each call that sends the hum or a head sets the rate to 37500 Hz and sets the rate before back at once. A queued part plays at the rate of the play it joins. So the rate in force stays 8000 Hz, and a radio track always starts at 8000 Hz, before or after the hum.
- The rest behind the longest head, `tape_start`, is 27 057 bytes, 721 ms. It outlasts a top-up period plus a full panel frame of 128 ms. A host test checks 500 ms or more.
- The hum's peak is 16 steps. With the loudest table, 88, the sum stays at 104, under 127, so the clamp never acts. A host test checks it from the header.
- The kernel's disk clicks never mix with a ROM's sound. So while the hum plays, the kernel plays no click. The ROM does not touch that rule.

### Layout

`ui.h` holds the bands of the screen. The skeleton's positions stay, so its goldens still match:

| Band | Rows |
|---|---|
| Header: the tab bar and the clock, with a rule at row 21 | 0 to 21 |
| Body | 22 to 214 |
| Footer: a rule at row 215 and the hint at row 220 | 215 to 239 |

A row of text is 16 px, the font cell. At scale 1 the screen holds 40 columns of 8 px.

Every tab lays out its body on one grid, `src/ui/grid.h`. Rows below count from the top of the body, row 22:

| Constant | Row | What sits there |
|---|---|---|
| `DX_GRID_BAND_H` | 0 to 19 | The sub-tab row, or a detail's title row, with a faint rule on its last line |
| `DX_GRID_BAND_TEXT_DY` | 1 | The text of that band |
| `DX_GRID_TOP` | 6 | The first content row when there is no band, as on RADIO |
| `DX_GRID_BAND_TOP` | 26 | The first content row under the band |
| `DX_GRID_STATUS_RULE_DY` | 171 | A faint rule over the status row |
| `DX_GRID_STATUS_DY` | 175 | A status or summary row: INV's summary, MAP's place, a tape's result |

`DX_GRID_GAP`, 6 px, is the gap under the header rule or the band. An empty-state message is centred in the area under the band, or in the body when there is no band.

The tab labels must end 8 px before the clock, at x 268. The header puts 8 px on each side of a label. When the labels do not fit, it narrows that space, down to 2 px. When they still do not fit, it cuts every label to 4 letters, then to 3. `dx_frame_tab_cut()` gives the letters it keeps. The limits are 8 tabs and 5 letters per name, and with them 3 letters always fit:

| Tabs of 5 letters | Letters shown |
|---|---|
| 1 to 6 | 5 |
| 7 | 4 |
| 8 | 3 |

`dx_app_init()` refuses a NULL table, a NULL entry, no screens, more than 8, or a name that is empty or longer than 5 letters. It checks every entry before it reads any. It logs `deitrix: refused: ...` and the ROM stops there.

### The screen interface

A screen is a `dx_screen_t`: a tab label of 1 to 5 letters, six callbacks and a state pointer. Any callback may be NULL.

- `enter` and `leave` run when the tab becomes active and when it stops.
- `event` gets each routed event.
- `tick` runs when the screen's wake time passes. It returns the next wake time in ticks, or 0 for none, and may set `DX_UI_DIRTY`. The shell calls it once on `enter` and once after each handled event. The tick counter wraps at 2^31, so a screen builds its wake time with `dx_ticks_add(now_ms, ms)`, at most one day ahead; the helper never returns 0.
- `draw` draws the body only. The shell clips to the body first.
- `hint` returns the footer text, or NULL for the shell's own. See [Footer hints](#footer-hints).

`dx_ctx_t` carries the drawing table, the theme and the current tick time. A minimal screen with a counter:

```c
static int count;

static unsigned event(void *st, const dx_ui_event_t *ev)
{
    (void)st;
    if (ev->type != DX_UI_SELECT) {
        return DX_UI_IGNORED;
    }
    count++;
    return DX_UI_HANDLED | DX_UI_DIRTY;
}

static void draw(void *st, const dx_ctx_t *ctx, dx_rect_t area)
{
    char num[12];

    (void)st;
    dx_itoa(count, num);
    ctx->gfx->text(area.x + 4, area.y + 4, num, ctx->theme.fg, DX_COLOR_NONE, 2);
}

const dx_screen_t dx_screen_count = { "COUNT", NULL, NULL, event, NULL, draw, NULL, NULL };
```

### The main loop

Each step of `dx_app_step()`:

1. Reads the clock and the tick counter. Without a clock, the minute is "none".
2. Calls each service's `tick` when its wake time has passed. Then `dx_tapes_autorun()` starts the start item of a tape that went in: an audio item at once, a program only when the light is off. After a program, or its start sound, the shell reads the mode and the master, takes the events the start sound's wait kept, and ends the step. Then the screen's `tick` runs when its wake time has passed.
3. Redraws when the tab or the minute changed, or a screen or a service asked for it: clear, header, body inside the clip, footer, then one `present`. The footer shows, in this order: the tape slot service's notice while it has one, else the shell's notice while it has one, else the hint.
4. Logs on serial after the `present`: `deitrix: ready` after the first frame, `deitrix: tab=<NAME>` after a frame for a new tab.
5. Reads the clock and the tick counter again, since the tick and the draw take time. Waits in `wait_event` until the earliest of the next whole minute, the screen's wake time and the services' wake times, or with no timeout when there is none. When the minute changed or the wake time passed during the draw, the timeout is 0 and the next step starts at once. The loop compares and subtracts ticks only through `dx_ticks_due` and `dx_ticks_since`, which mask the difference to 31 bits as the Pip-OS ABI asks.
6. Translates the event and routes it, once per detent of a turn. A `PIP_EV_TAPE` event only wakes every service for the next step.

The clock has whole seconds only, so the wait can end up to 1 s before the minute changes. Then the next step sees the same minute, does not redraw, and waits again, at most 1 s. The time is shown in UTC: Pip-OS has no time zone.

The framework allocates nothing. Widget state lives in structs the screen owns. The shell's state is static in `dx_main()`.

### Standby

A screen event with the value off starts standby. The light ends first, with its line. Then the shell stops the radio with `dx_radio_stop()`, which pauses an audio item that plays, makes the hum wait with `dx_hum_halt()`, stops any other sound, such as the tuner sound of a station in the tuning state, with `dx_plat_audio_stop()`, and writes every save with `dx_autosave_flush()`. Nobody sees the screen in standby, so the shell then hides the volume bar with `dx_volume_hide()` and drops every tape notice with `dx_tapes_hide()`, which logs `deitrix: notice -` when one showed. `dx_tapes_hide()` also drops a program that waits to start by itself, and the first report of the slot after the wake starts nothing. A bar or a notice with time left ends here too. It then logs `deitrix: power off` and sets `asleep`. A failed write stays counted, and the autosave tries again at the first step after the wake. Nothing is reset: the tab, the open view, the selections, the last station and the settings stay.

Asleep, `dx_app_step()` ticks no service and no screen, and draws nothing. It waits for one event, at most `DX_UPTIME_SAMPLE_MS`, and samples the uptime with `dx_uptime_s()` at each step, so a standby of any length loses no wrap of the tick counter. A volume wheel event runs `dx_volume_sync()` and shows nothing. Since no service ticks, the shell runs the autosave's own write rules with `dx_autosave_poll()` while a turn waits, and waits until the time it returns. The shell keeps no save timing of its own: a turn is written `DX_SAVE_QUIET_MS` after the last change, and at the latest `DX_SAVE_MAX_MS` after the first. An event that changes nothing, such as a turn at a limit, starts and moves no write. A screen event with the value on wakes the ROM. Light keeps it asleep, and every other event is dropped. `dx_app_route()` and `dx_app_input()` drop every event while asleep, the mode too.

The wake first calls `dx_autosave_resume()`. It writes at once every change not on the card, a turn that waits from standby too, so no write waits longer for the wake. Then it sets the unsaved mark to whether a change is still off the card, so the first frame shows the mark exactly then. The wake then reads the master with `dx_volume_sync()` and shows the tab of the mode selector with no sound. Its first frame is the frame a step at the wake's time would draw. The wake sets `ctx.now_ms` to the ticks of the wake. The tick counter wraps at 2^31 ms, about 24.8 days, and `dx_ticks_due()` reads a deadline more than 2^30 ms back as a future one, so no deadline from before the standby is kept. The bar and the notice ended at power-off. A save that stays off the card is due again at the next step, even one the retries gave up on. `dx_hum_resume()` makes the hum's next top-up due at once. The services tick at the next step, after the wake's line, so the hum does not sound and the autosave does not log before it. The wake then wakes every service, so their wake times start from the wake too, ticks the screen at the same time, as a step does before its draw, and draws the frame. After its `present` it logs `deitrix: tab=<NAME>` when the tab changed, `deitrix: volume hidden` when the bar showed at power-off, then `deitrix: power on`. The radio stays off, and no weep or tone plays.

A held power button halts Pip-OS with no event first, so the ROM cannot write at that moment. A build-time check in `src/platform/platform.c` keeps `DX_SAVE_QUIET_MS` plus 500 ms at most `PIP_POWER_HOLD_MS`, so a change made before the press reaches the card before the halt. Pip-OS gives a holotape the screen events while it runs. When a tape ends with the screen off, the ROM runs behind the dark screen until the next click: no call reads the screen state.

### Widgets

The list, text, gauge, key and value, and sub-tab widgets are structs the screen owns, with `dx_<name>_init()` and `dx_<name>_draw(widget, ctx, area)`. The list, the text block and the sub-tabs take keys through `dx_<name>_event()`, which returns `DX_UI_IGNORED` or `DX_UI_HANDLED | DX_UI_DIRTY`. The gauge and the key and value rows are read-only, so they have no event function.

- `list.h`: rows from a callback, each with a label, an optional value at the right and flags for disabled and marked. UP and DOWN move the selection, further detents too. At either end the list stays and returns `DX_UI_IGNORED`. The window scrolls by one row to keep the selection in view. The selected row is drawn inverse. A long label is cut with `~` before the value. An empty list draws a centred message. A scroll bar shows at the right when the rows do not fit.
- `text.h`: a block of text wrapped to the area on word boundaries by `dx_wrap()`. A word longer than a line is split, `\n` forces a break and a tab counts as a space. UP and DOWN scroll a line at a time, with the same scroll bar. It keeps at most 128 lines and reads at most 256 KiB; a longer text ends with a `[text cut]` line.
- `gauge.h`: a label, a bar for `value` of `max` and the numbers at the right. The value is clamped to 0 to `max`. `max` 0 draws an empty bar. The numbers sit right-aligned in a column of `value_cols` characters. Give every gauge of a group the same `value_cols`, from `dx_gauge_value_cols()`, and their bars share both edges. A selected gauge draws its row inverse, like a list's selected row. `value_only` shows the value without `/max`, and `pad` moves the label in from the left edge.
- `kv.h`: read-only key and value rows, the values in one column after the longest key.
- `subtabs.h`: a row of up to 5 labels under the header. The page events move between them and wrap: after the last comes the first. With one label or none they return `DX_UI_IGNORED`. The active label is bright and underlined.
- `icon.h`: draws a 1-bit icon from `assets/` centred in an area. `dx_icon_find()` looks one up by its file name.
- `vfont.h`: a stroke font for large text: digits, A to Z, space and `: - . / %`. Each glyph is a few polylines on a grid 4 units wide and 6 high, drawn with `line` at any unit size. From unit 3 the strokes are 2 px wide. The dots of `:` and `.` are filled squares, drawn with `rect`, as wide as the strokes around them would be. A character the font lacks draws as a crossed box. `dx_vfont_width()` measures a string.
- `frame.h`: the header and the footer every tab shares.

### The widget gallery

`make gallery` builds a second ROM into `build/gallery/`, with its own card at `build/gallery/pipos/sd.img`. It is for the QEMU tests only and never goes on the default card. `tests/gallery/gallery.c` replaces `src/screens/`, so the same app shell runs it. It has five tabs, as the ROM has, so its header is laid out like the ROM's: LIST, TEXT, BAR, KV and TABS. TABS has four sub-tabs: ALL and TOOLS show a line of text, ICON shows the icons and FONT shows the vector font. The sample data is fixed. SELECT on a LIST row opens its detail, one level down, and BACK comes back. The detail ignores the wheel, and since LIST has no pages the shell plays the deny sound. The mode selector changes the gallery's tab, as in the ROM, and a page event at the first or the last sub-tab of TABS wraps to the other end. Each list and text move and each detail key logs a `gallery:` line for the tests.

## The data model

### Modules

Each content file has one module in `src/model/`. Each has a `load` function that takes the file's bytes, or the error from `dx_plat_read_file`, and fills a struct with fixed tables sized from the limits in [CONTENT.md](CONTENT.md). Nothing is allocated. A file that is ignored leaves its struct empty, with the reason in its `dx_load_t`: missing, too large, a read error, a parse error and its line, or a bad version.

| Module | File | What it keeps |
|---|---|---|
| `profile.c` | PROFILE.INI | The owner's name and line, up to 6 gauges, 12 attributes and 8 about lines |
| `items.c` | ITEMS.INI | Up to 5 categories and 64 items. The overlay: a count and a marked flag per item. `dx_items_set_count`, `dx_items_add` and `dx_items_toggle_marked` change it, `dx_items_total` sums a category |
| `notes.c` | NOTES/ | Up to 32 notes in name order, each with its file name and title. `dx_notes_body` turns a note's bytes into its body |
| `map.c` | MAP.INI | The local and world maps: box, title, up to 64 lines and 24 places each. `dx_map_fit` fits a box into a pixel rectangle |
| `radio.c` | RADIO.INI and RADIO/ | Up to 6 stations. A tune's notes, parsed once by `dx_tun_parse`. Whether each station can play |
| `saves.c` | DEITRIX.SAV, INV.SAV | The settings, and the encoding and decoding of both saves |
| `tape.c` | `TAPE.HTP` on a tape | The rules of a tape: which items are visible, the start item, the label with its `version`, `start` and the keys `1` to `31` of `[items]`, the order of the list, and the checks of the label's data block and CRC |
| `load.c` | all INI files | The shared INI loading: the size, the parse, the version key, the reason text |
| `util.c` | | Strings, numbers and names, with no C library |

The INI modules use one rule for repeats: keys arrive in file order and the last one wins. So a repeated `g1` replaces the first, even when it is bad. A repeated section merges.

The overlay and the settings each keep a `changes` counter. Every change that alters a value adds one. The autosave service watches the counters.

`dx_map_fit` uses integers only. It picks the smaller of the two scales, `(w - 1) / box width` and `(h - 1) / box height`, as a fraction `num / den`. It centres the box on the other side. `dx_map_to_px` rounds each point to the nearest pixel, so the corners land on the rectangle's edges.

### Loading at start

`dx_content_load()` reads the files in this order: PROFILE.INI, ITEMS.INI, the notes, MAP.INI, RADIO.INI, then each station's file. Each file is independent: one that is ignored does not stop the others. Every file but a PCM track goes through one static 32 KiB buffer. The notes list comes from `dir_list`, 16 entries per call; the ROM reads each listed note once for its title. A PCM station takes its size from the listing of `RADIO/` and is not read at start.

Each file logs one line on serial:

```
deitrix: load ITEMS.INI items=14 categories=4
deitrix: load MAP.INI ignored: bad version
deitrix: load RADIO/HEARTH.PCM bytes=256000
deitrix: load DEITRIX.SAV ok tab=4 volume=80 sound=1 station=1
deitrix: start tab=RADIO mode=absent
```

The last line comes from the start tab step below, after the loads and before `deitrix: ready`.

### Startup order

`dx_main()` starts the ROM in this order:

1. The app shell: the drawing table and the theme, then the screen table check.
2. The content, as above.
3. The saves, on top of the content. `pip_main()` reads `hw_flags` and `start_flags` from `sys_info` once, before `dx_main()`, and `dx_plat_start_flags()` gives the second, 0 when the call failed. With `DX_START_DEFAULTS` set, `dx_content_load_saves()` reads no save and decodes both as missing files, so the defaults apply. Both statuses are `DX_SAVE_SKIPPED` and the log says `skipped: defaults`. The volume default is the level Pip-OS had at start. `dx_start_volume()` reads it. It reads the master with `sound_level` and sets nothing. When that read fails it reads the level with `volume(100)`. The UI sound setting applies at once. The saved volume sets the master only when `dx_plat_master()` is negative.
4. The services: the radio, the hum, the autosave, the uptime, the tape slot and the volume.
5. The master rule, `dx_start_levels()`. The kernel's master wins. The settings' copy takes the master Pip-OS started at. When that changes the copy, it counts one settings change and one change of the levels, so the autosave writes `DEITRIX.SAV` and `PIPOS.SET` once. Deitrix cannot tell a wheel turn during the boot from an edit of `PIPOS.SET`, so it stores in both cases. It runs after the services, because the autosave's `init` forgets earlier changes.
6. The start tab, `dx_start_tab()`. It reads the mode once:
   - A position below the tab count: the ROM opens on it and stores it as the last tab, also when it is the first tab and nothing moved. No notice.
   - `DX_MODE_NONE`: the ROM opens on the saved last tab and shows the notice "Mode selector gives no position." in the footer until the first event.
   - `DX_MODE_ABSENT`: the ROM opens on the saved last tab. No notice, and the settings do not change. QEMU has no control expander unless a test adds one, so a cold start there reads absent and logs `mode=absent`.
   - A position at or past the tab count: the ROM opens on the saved last tab. No notice, and the settings do not change.

   It logs `deitrix: start tab=<NAME> mode=<m>`. `<m>` is the position in decimal, also past the last tab, or `none` or `absent`. The start does not count as a tab change. With `DX_START_DEFAULTS` it then logs `deitrix: start defaults` and shows the notice `Started with defaults.` until the first event. That notice wins over the notice of the mode selector. Then the first frame and `deitrix: ready`.

### The hang rule

Pip-OS restarts the device when the ROM makes no progress for `[watchdog] hang_ms`, 10000 ms by default. A system call, its return and the control work inside a blocking call all count as progress. Deitrix never computes for long between two calls: each step of the main loop draws through calls, and when nothing is due it blocks in `wait_event`, where the kernel polls the controls. This holds in every state: standby with the screen off, the light, a long card read, which counts at each block, and a long draw. A tape runs inside `holo_launch`, so the tape itself must make calls. Culvert's pause menu blocks in `wait_event` too. A tape that makes no call for `hang_ms` is ended by the kernel, and `holo_launch` returns `DX_ETIMEDOUT`.

## Services

A service is a `dx_service_t`: a name, `init`, `tick` and `stop`. `dx_app_start_services()` takes a table of up to 6. The shell calls a service's `tick` when its wake time passes, and once after every routed event, so a service sees a change at once. `tick` returns the next wake time, built with `dx_ticks_add()`, or 0 for none. The loop's wait is the earliest of the next minute change, the screen's wake time and every service's wake time.

A service asks for a redraw the way a screen does: `tick` sets `DX_UI_DIRTY` in its `flags` argument when something a screen may show has changed. The shell then redraws the tab shown in the same step, with one `present`. It redraws whatever tab is shown, even one that shows nothing of the service. Such changes are rare, so the extra frame costs little. A tick that changes nothing visible leaves the flags alone and costs no frame: the streaming wakes every 250 ms draw nothing. A screen that calls a service directly, such as `dx_radio_play`, does so in its event handler, which already returns `DX_UI_DIRTY`.

### The radio

The radio service is the voice service. Pip-OS has one voice, and two sources share it: a station of the radio, or an audio item of a tape or of the boot card. Never both play. It plays whatever tab is shown. Its states are off, playing a tune, playing a PCM track, tuning, and `DX_RADIO_ITEM`, an audio item. RADIO calls `dx_radio_play`, `dx_radio_tune`, `dx_radio_stop`, `dx_radio_current` and `dx_radio_failed`. DATA's audio page calls `dx_radio_set_volume`. `dx_radio_failed` gives the station an error stopped: its file was missing or could not be opened, read or played. A start or a stop clears it.

- A tune plays as radio, and a PCM track as a recording. Pip-OS plays each at the level of its kind. `TUNE_SOUND` and `PCM_SOUND` in `radio.c` name the two kinds.
- A tune goes to `play_seq` in one call. The service wakes when the tune's length has passed. If `audio_status` says the sound still plays, it checks again every 50 ms. Then it starts the tune again.
- A PCM track streams from a file handle kept open. Chunks are 8000 bytes, 1000 ms each at 8000 Hz. The first goes to `sample`, the rest to `sample_queue`. One chunk plays, one waits in Pip-OS and one waits in the ROM's buffer. At the end of a looping track the ROM closes the file, opens it again and fills the rest of the chunk from the first byte. An audio item seeks instead, see below. Every chunk is whole, so the joint has no gap.
- While a track streams, the service wakes every 250 ms, a quarter of a chunk. `sample_queue` takes a chunk only once the one before starts to play. So the slot opens at most 250 ms before the service fills it, and at least 750 ms of sound are still queued. In the steady state a wake reads at most one chunk from the card.
- `-PIP_EBUSY` keeps the chunk for the next wake. When `audio_status` says nothing plays before a chunk goes out, the queue ran dry: the service logs `deitrix: radio underrun` and that chunk starts the sound again.
- A track with `loop = no` ends after its last chunk: the radio goes off.
- A tick asks for a redraw when the state, the station or the underrun count changed: the end of a track, a read error that stops it, a failed tune restart, an underrun. A tune's replay and a chunk handed over ask for none. The RADIO tab logs `deitrix: radio shows <line>` when a frame shows another station or off.

Pip-OS has one voice, and a UI tone would replace the radio. So while the radio plays, it blocks the UI tones with `dx_ui_sound_block()`. They come back when it stops.

With UI sounds on `Full` a station starts through a fourth state, tuning. The RADIO tab stops the radio, which lifts the block, and plays the `tuner` table. Then `dx_radio_tune()` sets the state to `DX_RADIO_TUNING`, makes the station current and blocks UI sounds again. So no other UI sound plays between the stop and the start. The service's tick starts the station once `dx_radio_tuned()` says so. At least 100 ms, `DX_RADIO_TUNING_MS`, must have passed since the tuner was asked for, and `audio_status` must read idle. So the station never cuts the tuner. After 300 ms, `DX_RADIO_TUNING_MAX_MS`, the station starts whatever the status says, so a stuck status cannot keep the radio silent. If the station's file is gone or the play fails then, the service logs `deitrix: radio cannot play` and ends in the state of a failed immediate start. A stop while tuning calls no `audio_stop`: only the tuner plays then. A stop plays the tuner too. The tab then returns `DX_UI_SOUNDED`, so the shell plays no `select` over it. With `On` or `Off` a push starts the station at once, as before. The tuner uses the tuning state on every setting of UI sounds, and plays the `tuner` table only on `Full`. A second `dx_radio_tune()` while tuning stops no sound: it takes the new station and a new time. So of the stations a fast spin passes, only the last one starts.

Before a holotape starts on `Full`, TAPES plays `tape_start` and waits for `audio_status` to turn 0, 500 ms at most, `DX_SFX_DRAIN_MS`. Pip-OS stops a ROM's sound when a tape starts, so the sound must end first. The wait goes through `dx_plat_wait` in 10 ms steps, as the main loop waits, so the kernel keeps its services running. The kernel's clock ends the wait, not a count of steps, because a key ends a step at once. A cap of 5000 steps, `DX_SFX_DRAIN_ROUNDS`, ends it if the clock stands still. Pip-OS empties the queue at the tape's start, so the wait keeps each event the ROM would lose for good: screen events, master events and mode events. A master and a mode are states, so the wait keeps only the newest of each, at the place of the last one in the arrival order. Screen events are not a state for the shell: off then light keeps a sleeping ROM asleep, while light alone turns the light on. So the wait keeps every screen event in order, up to 8, `DX_SFX_SCREEN_MAX`. A person clicks only a few times in the 433 ms of the sound. When the 8 slots are full, a new screen event takes the place of the newest one, so the last state is never lost. With one slot each for the master and the mode, `DX_SFX_KEPT_MAX` is 10. It drops keys and dials, as the tape's start would. When the wait ends, for any reason, it reads the rest of the queue with no wait, at most 64 events, `DX_SFX_TAIL_MAX`, so the tape's start clears no kept kind. Only a few log calls run between that last read and the launch. An event in that gap is lost: the resync after the tape reads the master and the selector live, but a screen off in that gap of microseconds is lost. `dx_app_route()` hands the kept events to the shell as its last step, in the order they came, each through its normal handler, after the resync, the wake state, the sound and the services of the screen's event. A kept event may change the tab, start the light or start standby, so nothing taken from the old screen is written after the replay. A mode event in the wait does not hold the tape: the tape plays, and when it ends the ROM shows the new tab with its own tick state. The mode change itself reads the live selector, as every mode event does. A screen off ends the wait at once. Any screen off in the wait holds the tape, whatever follows it, since the off cut the start sound short and a launch would cut the rest. TAPES logs `deitrix: tape held for power off` and starts no tape. The replay then puts the ROM in the state the events give: standby with its saves written after off, standby after off then light, and awake on TAPES after off then on, where a push starts the tape again. A light with no off does not hold the tape. Light on then off leaves no light. A replayed master event shows the bar and keeps the level with no tone, through `dx_volume_note_quiet()`. The resync after the tape has already read the live master, so a tone there would always be the deny tone, and it would come long after the turn. No other wait outside the main loop takes events: the wait after a refused screen table only waits forever. When the tape returns with a status of 0 or more, TAPES plays `tape_stop`.

#### The audio item

`dx_voice_play()` plays an item of kind `DX_HOLO_AUDIO`. It opens the item with `dx_plat_holo_open()` and reads its first `0x140` bytes. It checks the kind, the format code, the rate and the bounds of the data block, and reads no CRC. A format code other than 0 returns `DX_VOICE_NEWER`. Any other fault returns `DX_VOICE_BAD`. The loop flag is bit 0 of the data block's flags, and every other bit is ignored.

One item is current: it plays, or it is paused. `dx_voice_state()` says which. A chunk is one second at the item's rate: 8000 bytes at 8000 Hz, 37500 bytes at 37500 Hz. The service sets the rate when the item starts and sets 8000 when it gives the voice back. The item plays as a recording and streams as a track does. At the end of an item that loops the service seeks back to the first payload byte and fills the chunk on.

- No call of Pip-OS tells how far a play is. So the service counts the place by the clock: it knows what it handed over and when, and the kernel plays the rate in bytes each second.
- A pause keeps the place the wearer hears, stops the sound, and keeps the file open. A resume is one seek. A stop and the natural end go back to the start, and no item is current then.
- The places of the last 16 items stay in a table in memory, under the CRC field of each item's header. A full table gives up the entry used longest ago. They are gone at power-off.
- `dx_radio_stop()` pauses an item. So standby and a launch pause it with no new call. A station that can play ends the current item, which keeps its place. A second item pauses the first.
- A handle of an item of the tape goes dead when the tape leaves. At each top-up the service reads no byte from the item's file. `DX_ENODEV` means the tape left: the sound stops within one top-up, and the item is no longer current. A paused item hears of it at the next event, since every event wakes the services. An item of the boot card plays on.
- While an item plays, UI sounds, the tables, the weep and the hum stay silent, as for a station. They come back when it pauses.
- `dx_voice_reason()` tells why the item that played stopped by itself: its tape left, or a read failed.

The service logs `deitrix: item play <FILE> rate=<rate> at=<place>`, `deitrix: item pause <FILE> at=<place>`, `deitrix: item stop <FILE>`, `deitrix: item end <FILE>`, `deitrix: item pulled <FILE>` and `deitrix: item unreadable <FILE>`. An underrun logs `deitrix: radio underrun`, as for a station.

```mermaid
stateDiagram-v2
    [*] --> Off
    Off --> Station: push or tuner on RADIO
    Off --> Item: push on an audio item
    Station --> Off: push on the station, error, end of track
    Station --> Item: push on an audio item
    Item --> Station: push or tuner on RADIO
    Item --> Paused: push on the item, standby, program launch
    Paused --> Item: push on the item
    Item --> Off: long push, end of the item, pull, read error
    Paused --> Off: long push, pull
    Paused --> Station: push or tuner on RADIO
```

### The autosave

The autosave writes DEITRIX.SAV and INV.SAV when their counters change. It writes 2 s after the last change, and at most 10 s after the first one, so a burst of changes writes once. It writes only the saves that changed. Each write logs `deitrix: save DEITRIX.SAV ok` or `failed`. A failed write is tried again 5 s later. After 3 failed retries it gives up and logs `deitrix: save gave up` once. 

The unsaved mark tells the owner that changes are not on the card. It is a `!` in the normal colour, just left of the clock. It does not blink. It shows once a change has waited 12 s without reaching the card, `DX_SAVE_MARK_MS`: the longest wait of a healthy save, 10 s, plus 2 s. So a card that works never shows it. It stays while the changes are not saved, also after the autosave gave up. It goes as soon as every change is on the card, after the next change or a holotape's save. The service's tick turns it on and off, asks for a redraw and logs `deitrix: unsaved mark on` or `off`. It then stops its retries, so a broken card is not hit again and again. The changes stay marked as not saved. A new change to that save starts a fresh round of retries. `dx_autosave_flush()` writes at once. It tries every save that is not on the card once, even after a give-up. It returns 0 only when every save is on the card. The service's `stop` calls it. `dx_autosave_unsaved()` returns 1 while a change is not on the card. `dx_autosave_pending()` returns 1 only while the service plans a write, so it is 0 after a give-up. A write in QEMU takes 20 to 120 ms, and the UI waits only that long.

The autosave also stores the sound levels. `dx_autosave_note_levels()` counts one change: DATA's audio page calls it after each step of a level or of the master, and the volume service after a wheel turn that moved the master. It does nothing when `sys_info` fails. The store follows every rule of a save: the quiet time, the 10 s bound, the retries, the give-up, the flush, the unsaved mark, `dx_autosave_pending()` and `dx_autosave_unsaved()`. It runs after the two saves, with `dx_plat_levels_store()`, and logs `deitrix: save PIPOS.SET ok` or `deitrix: save PIPOS.SET failed rc=-5` with the kernel's code. A tab change, a station or the UI sounds setting never asks for a store. No screen shows the saves, so the autosave never asks for a redraw.

### The volume service

Pip-OS owns the master: the volume wheel moves it, and the ROM never sets it for a turn. `src/services/volume.c` keeps a copy in `dx_settings_t.volume` and shows the level in the footer.

- `dx_app_input()` takes a `DX_EV_SYSTEM` event before the translation. Code `DX_SYSEV_MASTER` with a value of 0 to 100 calls `dx_volume_note()`, marks the frame dirty and wakes every service. The event is not routed, so it does not end the shell's notice. Any other code, and a value out of range, does nothing.
- The event's level is only a hint that the master moved. A step of the audio page's Volume row can sit in the queue ahead of it and move the master again. So `dx_volume_note()` reads the live master with `dx_plat_master()` and uses the event's level only when that read fails. It never stores a level the kernel does not hold.
- `dx_volume_note()` sets the copy with `dx_settings_set_volume()`. When the copy changed, it calls `dx_autosave_note_levels()`. The tone is a separate question: it compares the event's value with the level the service knew before, which is the previous event's value, or the copy when another path changed it since. A new value plays the move tone, the same value, at a limit, plays the deny tone. Two queued events can both move the master while only the first changes the copy. Both tones go through `dx_ui_sound()`: they are tones on every setting, silent with UI sounds off and while the radio plays. The indicator then shows for `DX_VOLUME_SHOW_MS`, 1500 ms after the last event.
- The indicator keeps no level of its own. While it shows, `dx_volume_shown()` reads the live master for each frame, or the copy when that read fails. So a step of the audio page's Volume row, or a tape that moved the master, changes the bar at the next frame, and the bar and the row always agree. Neither restarts the 1500 ms.
- The autosave writes `DEITRIX.SAV` and stores `PIPOS.SET` by its own rules: 2 s after the last detent, at most 10 s after the first. A wheel event never writes the card by itself.
- The service's tick hides the indicator once the time passed and asks for a redraw. No control ends it early.
- The footer shows, in order: the volume, the tape slot's notice, the shell's notice, the hint. `dx_frame_volume()` draws the rule and one gauge row `VOLUME` at y 220, with the columns of the audio page's rows. The body is never covered.
- The shell logs `deitrix: volume shown=<n>` after the `present` of the first frame at level n, and `deitrix: volume hidden` after the first frame without it.
- While a holotape runs, the tape gets the wheel's event. After a step whose result has `DX_UI_RESYNC`, the shell calls `dx_volume_sync()` beside the mode read. A level that differs from the copy sets it and counts one change of the levels, with no tone. It never brings up the indicator. When the indicator still shows, it shows the new level.

### The tape slot

`src/services/tapes.c` follows the holotape slot. At start it reads `sys_info`. The slot is on only when `sys_info` answers and `hw_flags` has `PIP_HW_TAPE`. It logs `deitrix: tape slot on` or `off`, then `deitrix: tape autorun on` or `off` from the `Tape autorun` setting. With the slot off the service never calls `holo_eject_event`, shows no notice and no slot mark, and its `tick` returns 0.

With the slot on, each `tick` calls `holo_eject_event`, as the ABI's ROM loop asks. The shell ticks every service after each routed event and after each `PIP_EV_TAPE`. The event is only a hint: Pip-OS empties the queue around a launch, so `dx_tapes_run()` also calls `dx_tapes_poll()` after each `holo_launch` returns. A non-zero mask logs `deitrix: tape slot bits=<n>`, counts a generation that TAPES watches, and queues footer notices:

| Bit | Notice |
|---|---|
| `REMOVED` | "Tape slot: card removed." |
| `INSERTED` | "Tape loaded. 1 item." or "Tape loaded. <n> items.", with the count of the visible items of the tape. "Tape loaded. No items." for a tape with none, or when the listing failed. |
| `BAD` | "Tape slot: card unreadable." |

When a tape goes in, the service reads it once. It lists the items with `holo_enumerate` and counts the visible items of the tape: every kind but program data and the label. It looks for the label: the row `TAPE.HTP` of kind 5 on the tape. A label on the boot card is no label, and the service opens the file only when the listing holds it on the tape, so `holo_open`, which looks on the tape first, opens that file. The service reads the first `0x140` bytes and checks the data block: kind 5, format 0, and a payload of 1 to 2048 bytes inside the file. A file of at most 2368 bytes is read whole and its CRC checked. A larger file is read through its data block with no CRC check. The payload then parses as INI text, with `version = 1` before any section. The file is closed on every path. The title of the label is the heading of the tape. A label that cannot be read, fails a check, does not parse or has another `version` keeps its title and nothing else. A pull or a bad card forgets the tape. `src/model/tape.c` holds the rules, and the service logs:

```text
deitrix: tape in items=<n> label=<none|ok|title> start=<FILE|->
```

`title` means the label gives its title and its keys are not used. `start` names the item the rules give, or `-` for none.

Then the service chooses what happens, logs `deitrix: autorun <why>` with the file of the start item when there is one, and the first case that fits wins:

| Case | `<why>` | What happens |
|---|---|---|
| No start item | `none` | The notice with the count. TAPES selects the first row. |
| The report holds `DX_HOLO_EV_AT_BOOT` | `boot` | The same |
| The first report after the screen went off | `wake` | The same |
| `Tape autorun` is off | `off` | The same |
| A text item | `text` | The notice "This item needs a newer system.". TAPES selects it. |
| An audio item | `audio` | It waits for the shell. TAPES selects it. |
| A program | `program` | The same |

A listing error logs `deitrix: autorun none`. One start waits at most. The shell calls `dx_tapes_autorun()` at each step, awake, after the services ticked. An audio item then plays at once, on any tab and in the light, with `dx_hum_halt()` and `dx_voice_play()` on a copy of its listing row. Its notice is `Playing ` and its title, cut to 37 characters with `~`, or "The item could not be read." or "This item needs a newer system." when it cannot play. A program needs the screen: in the light it waits and logs `deitrix: autorun waits <FILE>` once. With the screen on it runs through `dx_tapes_run()`, as a push does, and the notice shows its result line. A failed save holds it: the service logs `deitrix: autorun unsaved <FILE>`, shows the notice with the count, and a push on TAPES starts it by the rule of two pushes. A pull, a bad card and standby drop a start that waits, with `deitrix: autorun dropped <FILE>`. A tape that went in while a program ran is found by the poll of `dx_tapes_run()`, and starts at the next step.

```mermaid
flowchart TD
    I["A tape goes in while the ROM is awake"] --> B{"In at power-on, or found at the wake?"}
    B -- yes --> N["Notice with the count. The list on TAPES."]
    B -- no --> O{"Tape autorun on?"}
    O -- no --> N
    O -- yes --> S{"Start item"}
    S -- none --> N
    S -- audio --> A["Play at once, on any tab"]
    S -- program --> P{"Screen on?"}
    P -- yes --> R["Save, start sound, run"]
    P -- "no, the light" --> W["Wait for the screen"]
    S -- text --> X["Notice: the item needs a newer system"]
```

Several bits in one mask lose their order, so a removal queues first, then what the slot holds now. `src/ui/notice.c` holds the queue: up to 4 notices, each shown for 3 s, `DX_NOTICE_MS`. The queue keeps a copy of each text, at most 39 characters, so a caller may write its buffer again at once. A full queue drops the oldest notice that waits. The same text twice in a row queues once. The service wakes when the notice shown ends and asks for a redraw then. Each change of the notice logs `deitrix: notice <text>`, or `-` when none shows.

The footer draws a notice in the normal colour between two small squares, in place of the dim hint. It is not a dialog: it never takes a key, and the keys work as the hidden hint says.

```mermaid
sequenceDiagram
    participant K as Pip-OS
    participant S as Shell
    participant T as Tape service
    participant D as TAPES
    K->>S: PIP_EV_TAPE
    S->>T: tick on the next step
    T->>K: holo_eject_event
    K-->>T: INSERTED
    T->>T: generation + 1, notice queued
    T-->>S: redraw
    S->>D: hint and draw
    D->>K: holo_enumerate, since the generation moved
```

### The uptime

`src/services/uptime.c` samples `ticks_ms` at least once an hour, `DX_UPTIME_SAMPLE_MS`, and counts its wraps at 2^31. A fall of more than 2^30 between two samples is a wrap. `dx_uptime_s()` gives the whole seconds since the start and samples too. It divides without 64-bit arithmetic, since the ROM has no libgcc.

## Screens

These sections name the controls by the UI's words: UP and DOWN for the list knob's turn, PAGE_PREV and PAGE_NEXT for the submenu wheel, SELECT for the push and BACK for the long push. Only the mode selector changes the tab.

### STAT

`src/screens/stat.c` has three sub-tabs: STATUS, ATTRS and ABOUT. PAGE_PREV and PAGE_NEXT, the submenu wheel, move between them. At STATUS a turn back goes to ABOUT, and at ABOUT a turn forward goes to STATUS. The sub-tab and the ATTRS selection stay when the tab is left, so a return shows the same view. No view of STAT changes state, so it writes no save.

- STATUS shows the owner's name, the owner's line in dim text under it, then up to 6 gauges in file order. The gauges share one label column and one value column. The name uses the stroke font at unit 4, or unit 3 when 4 does not fit in 312 px. A name that fits neither, or holds a character the stroke font lacks, uses the normal font. `dx_stat_name_unit()` makes that choice. UP, DOWN, SELECT and Back do nothing, and the shell plays the deny tone.
- ATTRS shows up to 12 attributes as a list: the name at the left, the value at the right. Ten rows fit, so 11 or 12 scroll. UP and DOWN move the selection. SELECT does nothing and denies. With no attributes it shows "No attributes in the profile.".
- ABOUT shows the device data as key and value rows: the Deitrix version, the Pip-OS version and ABI, the SoC, the RAM, the uptime and the time in UTC. Under them it shows the profile's about lines in dim text, as many as fit: 3. The keys do nothing there, except PAGE_PREV and PAGE_NEXT.

When PROFILE.INI is missing, STATUS and ATTRS show "No profile on the card.". When the file was ignored, they show "The profile was not read." and the reason, such as "PROFILE.INI line 12". ABOUT still shows the device data.

The device rows come from `dx_plat_sysinfo()`. "Pip-OS" is `pipos_version` and "ABI" is `abi_version`. "SoC" is `soc` as BCM2835, BCM2836 or BCM2837. "RAM" is `mem_size`: the RAM the firmware gives the ARM, in MiB. The Deitrix version is `VERSION` in the Makefile, the version the SDK seals the ROM with. The Makefile passes it to the code as `DX_VERSION`. `src/model/stat_fmt.c` writes every value as text.

The uptime is shown as `d hh:mm:ss`. Pip-OS's only uptime source is `ticks_ms`, which wraps at 2^31 ms, 24 days 20:31:23. The uptime service counts the wraps, see [The uptime](#the-uptime), so the page shows the true uptime past that. The time comes from `get_time`, or reads "no clock".

Only ABOUT ticks. Its tick wakes on each whole second of `ticks_ms` and asks for a redraw when the uptime second or the clock changed. On STATUS or ATTRS the tick returns 0, so the shell stops it. The shell ticks the screen after each event, so a move to ABOUT starts it at once. A frame of ABOUT reads the clock itself, so the time can show up to 1 s late.

The tab logs one line when a frame shows another view, just before the present. The first STATUS frame after the tab opens logs nothing:

```
deitrix: stat shows ATTRS sel=3 top=0
deitrix: stat shows STATUS
deitrix: stat about Deitrix=0.1.0 | Pip-OS=0.1.0 | ABI=1.0 | SoC=BCM2836 | RAM=960 MiB | Uptime=0d 00:00:12 | Time=no clock
```

ABOUT logs its line when the page shows and when the uptime's minute changes, not on every frame. A test that needs a newer value leaves the page and comes back. The profile's gauge data is `dx_profile_gauge_t` in `model/profile.h`, apart from the widget's `dx_gauge_t`. `src/screens/stat_draw.c` draws the name and the gauges.

### INV

`src/screens/inv.c` shows ITEMS.INI. `src/model/inv_fmt.c` holds its pure helpers: which item is row N of a category, and the text of a count, a weight and a summary.

The views:

- **The list.** The sub-tabs show the category labels in file order. Under them, the items of the active category in file order, 9 rows at a time. A row shows the name and, at the right, the count and unit, such as `20 m`. A count of 0 is dim. A marked item has the list's mark. A dim row under the list gives the entry count and the total weight of the category, such as `4 entries, 760 g`. The total uses `dx_items_total`. Below 1000 g it shows grams, else kilograms with one decimal, rounded half up to 100 g. When no item of the category has a weight, the row shows the entry count only.
- **The detail.** SELECT on a row opens it. It shows the name, then Count, Weight when the item has one, Category and Marked, then the note in dim text. The note never scrolls, since the list knob changes the count. A note longer than the space ends with `~`.
- **Empty states.** Without a loaded ITEMS.INI, or with no category, the body says "No items on the card." and, for a file that did not load, the reason, such as `ITEMS.INI missing`. A category without items says "Nothing here.".

The keys:

| View | Key | Does |
|---|---|---|
| List | UP, DOWN | Move the selection, further detents too |
| List | PAGE_PREV, PAGE_NEXT | Change the category. Past the last comes the first, and before the first the last. With one category the tab ignores them, and a fresh step plays the deny tone |
| List | SELECT | Opens the detail of the selected item |
| Detail | DOWN, UP | DOWN, a detent clockwise, adds one to the count and UP takes one, through `dx_ui_turn()`, one per detent, within 0 to 999 |
| Detail | SELECT | Marks or unmarks the item |
| Detail | BACK | Back to the list, on the same row |
| Detail | PAGE_PREV, PAGE_NEXT | Close the detail and change the category, as in the list, on every detent. With one category the tab ignores them, the detail stays, and a fresh step plays the deny tone |

At 0 or 999 the model refuses the step. The tab ignores the key, so the shell plays the deny tone for a fresh step and nothing for a further detent. BACK at the list is ignored too.

The tab keeps the active category and the selected row of each category while the ROM runs. Leaving the tab closes the detail, so coming back shows the list.

Changes go through `dx_items_add` and `dx_items_toggle_marked`. They count a change in the overlay, and the autosave writes INV.SAV. A refused step counts none.

The footer hints are in [Footer hints](#footer-hints). The state without items keeps the shell's hint.

Each key the tab takes logs one serial line before the redraw, for the QEMU tests: `deitrix: inv cat=1 row=0`, `open=knife`, `count=3`, `refused count=999`, `marked=1`, `back row=0` when BACK closes the detail, `end row=0` at a list end, and `idle` for a key that changes nothing. PAGE_PREV or PAGE_NEXT in the detail logs the list's `cat=` line and no `back` line. PAGE_PREV or PAGE_NEXT that the tab ignores logs no `inv` line.

### DATA

`src/screens/data.c` has four sub-tabs: NOTES, TAPES, CLOCK and SETTINGS. It holds the sub-tabs and NOTES. `data_tapes.c` holds TAPES, `data_clock.c` holds CLOCK, and `data_settings.c` holds SETTINGS with the audio page of `data_audio.c`. PAGE_PREV and PAGE_NEXT move between the sub-tabs at the top level. At NOTES PAGE_PREV goes to SETTINGS, and at SETTINGS PAGE_NEXT goes to NOTES. Leaving the tab closes an open note, the setter or the audio page, and drops the TAPES result line and the CLOCK status line. The sub-tab and the list selections stay.

SELECT and BACK open, close, store or launch only on a fresh step. An open note, the setter and the audio page take no page event: PAGE_PREV and PAGE_NEXT go to the sub-tabs, which close the view and page on every detent. So a turn of two detents forward from the setter lands on NOTES, and a turn of two back from a note lands on CLOCK. UP and DOWN act on every detent in the lists, the note text and the setter fields.

NOTES lists the notes the model loaded, in name order, by title. Ten rows fit. UP and DOWN move the selection. SELECT opens the note: its title, a faint rule, then the body in the text widget, 38 columns and 9 lines. UP and DOWN scroll it. A body over 128 wrapped lines ends with `[text cut]`. The body comes from `dx_content_note_body` into a 4 KiB buffer the screen owns. A read error shows "The note could not be read." under the title. BACK returns to the list with the same note selected. PAGE_PREV and PAGE_NEXT close the note and change the sub-tab. The selection stays. With no notes the list shows "No notes on the card.". When the folder could not be read it shows "The notes were not read." and the reason.

TAPES lists the items from `dx_plat_holo_list`, the seam's `holo_enumerate`, which hands on every kind. A row shows the title, or the file name when the title is empty, and the kind at the right: `GAME`, `UTIL`, `AUDIO`, `TEXT`, or `?` for a kind above 5. Program data, kind 2, and the label of a tape, kind 5, have no row. The page drops them right after the listing and closes the gaps, so every count, the `count=` of the frame line and the `n=` of the list line, is a count of rows. An item on the slot card shows `SLOT` before its kind, as `SLOT GAME`, from `PIP_HOLO_SLOT` in the entry's `flags`, and only while the tape slot service says the slot is on. Pip-OS lists the slot tapes first. A slot tape shadows a boot card tape of the same file name, so the list shows one row for that name, the slot's. Deitrix keeps Pip-OS's order and adds no row, except for a tape with a label: `dx_tape_order()` puts the items of the tape in the order of the label's keys `1` to `31`, then the other items of the tape in folder order, then the boot card's. The label's title then shows in a row above the list, in the dim colour at x 4, and the list starts one row lower with 8 rows in place of 9. No label, or a label with no title, shows no heading. The selected tape's 32x32 icon sits at the top right when it has one, under a heading too. The list is read when the sub-tab opens, after each launch, and on the next frame after the slot service counted a change. When a tape went in, `dx_tapes_inserts()` moved, and the selection goes to the row of the tape whose file is `dx_tapes_focus()`, the item that starts by itself, else to the first row. Else the selection stays on the same file. When that file left, it stays on the same row, or the last row. A tape is its file name and its source, slot or boot card. When the selected tape is not the same, the result line and a pending second press go, even when a tape of the same name takes the row. After a launch the result line shows even when the tape left, as "Tape pulled while running.". When a tape went in while the program ran, the selection is on the new tape, so the program's result line is dropped. Each listing logs `deitrix: tapes list n=<n> <FILE> ...`, with `*` after a slot tape. With no tapes it shows "No holotapes on the card.". When the listing fails it shows "The holotapes could not be read.".

SELECT runs the selected tape. The save, the radio stop, the start sound, the launch and the poll of steps 2 to 5 live in `dx_tapes_run()` of the tape slot service, the one place that runs a program:

1. An audio item goes to `audio_push()`, see below: no save, no `tape_start` sound and no call. Any other item that is no program is not run: no save, no radio stop, no `tape_start` sound and no call. The result line says "This item needs a newer system.". Only a game or a utility runs.
2. `dx_autosave_flush()` writes any change that is not on the card, so a tape that crashes the device loses nothing. This includes changes the autosave gave up on. When a write fails, the tape does not run and the result line says "Save failed. Push again runs it.". The radio keeps playing. The next fresh SELECT runs the tape even if the write fails again. Moving the selection or leaving the sub-tab or the tab drops that line and the second chance. Only a fresh SELECT counts. A card that cannot be written must not block every tape, and the user must know the changes are not safe first.
3. `dx_radio_stop()` stops the radio, and pauses an audio item that plays. Pip-OS stops the sound when a tape starts, so the service must not think it still plays. After the tape the radio stays off and the item stays paused, with its file open: the ROM's handles live through a launch.
4. `dx_plat_holo_launch(file, "")` runs the tape. The ROM waits inside the call. A move of the mode selector while the tape runs makes Pip-OS end it one second later, and the call returns `DX_ECANCELED`, -43, which is `-PIP_ECANCELED`. A tape that reads the mode event can leave by itself first, as Culvert does, and then returns its own status. The log says `deitrix: data tape rc=-43`, and no `tape_stop` plays, since the result is negative.
5. `dx_tapes_poll()` asks for the slot changes, the listing is read again and the whole frame redraws, since the back buffer holds what the tape drew.
6. `launch()` adds `DX_UI_RESYNC` to its result, whatever the tape returned, and the shell reads the mode, since the selector can move while a tape runs. The two early returns of steps 1 and 2 do not.

The result line shows under the list until the selection moves or the sub-tab is left: "Tape ended, status N." for an exit status, "Tape was stopped by the system." for a fault, "Not a holotape." for a program that fails validation, "Card error." for a read error, "Tape not found." when the file vanished, "Tape pulled while running." for `-PIP_ENODEV`, when the slot card of the running tape left, "Tape ended by the mode selector." for `DX_ECANCELED`, and "The tape could not start." for any other error. After `DX_ECANCELED` the line shows only when the selector is back on DATA, since the tab's `leave` drops it.

An audio item plays in the voice service, see [The audio item](#the-audio-item). TAPES only starts it, stops it and shows it. A fresh SELECT on an audio row calls `audio_push()`: on the item that plays it calls `dx_voice_pause()`, else `dx_hum_halt()` and `dx_voice_play()`. A failed play sets the result line: "This item needs a newer system." for `DX_VOICE_NEWER`, "The item could not be read." for any other failure. A fresh BACK on the selected row, when that row is the current item, calls `dx_voice_stop()`. On any other row, on a further detent or on an empty list it is ignored. The kind word of the current item reads `PLAYING` or `PAUSED`, with `SLOT` in front for a slot item, wherever the selection is. The line under the list is the result line when there is one, else `Playing 02:14 of 05:30` or `Paused 02:14`, and the frame line logs the same text. So a result of the selected row wins, and the now playing line comes back when the selection moves. While an item plays, the tick wakes every 250 ms and draws when the second changed.

Each frame and each event first asks `dx_voice_reason()`. When an item stopped by itself, the page calls `dx_tapes_poll()` first, since a pull may not be counted yet, reads the list again when the count moved, and then sets "Tape pulled while playing." or "The item could not be read.". Set after the listing, the line survives the new listing, which drops the result line of a tape that left. `dx_data_tapes_enter()` drops the reason, so no line shows for something that happened while another page showed: the slot's footer notice tells it there.

CLOCK shows the time as `HH:MM:SS` in the stroke font at unit 6, the date and the weekday under it, and "The clock runs in UTC.". `src/model/data_time.c` computes the weekday and converts Unix seconds to fields and back for 2000 to 2099. Without a clock the page shows `--:--:--` and "No clock. Push to set the time.". The tick reads the clock every 250 ms and asks for a redraw only when the second changed. On TAPES the tick of `dx_data_tapes_tick()` runs while an audio item plays: it wakes every 250 ms and asks for a redraw when the second of the item's place changed. On NOTES, and on TAPES while no item plays, the tick returns 0.

SELECT opens the setter: year, month, day, hour and minute in one row, the active field inverse. It starts from the clock, or from 2026-01-01 00:00 when there is no clock or its year is outside 2000 to 2099. A turn changes the active field through `dx_ui_turn()`: DOWN, clockwise, adds one and UP takes one, further detents too. A turn clears the error line. Each field wraps at its ends: year 2000 to 2099, month 1 to 12, day 1 to the month's length, hour 0 to 23, minute 0 to 59. A change of year or month clamps the day. A fresh SELECT moves to the next field, and on the minute it stores. A fresh BACK moves to the previous field, and on the year it closes the setter without storing. A SELECT or BACK with `repeat` set does nothing. PAGE_PREV and PAGE_NEXT close the setter, drop the edit and change the sub-tab. The store sends the time with 0 seconds through `dx_plat_set_time`, the seam's `set_time`. Pip-OS also writes the clock chip when one answered at boot. On success the setter closes and the page shows "Time set." with "Lost at power-off without a clock chip." in dim text under it. The ABI does not say whether a chip is present, so the second line is true either way. A failed chip write shows "The clock chip did not take the time." and keeps the setter open on the minute. The clock keeps the new time then, as Pip-OS documents.

The tab logs one line when a frame shows another view, just before the present. A launch logs the file before the call and the result after it. A store logs the seconds and the result:

```
deitrix: data notes sel=2 top=0 count=4
deitrix: data note SHOP01.TXT top=0 lines=12
deitrix: data tapes sel=0 top=0 count=2 | Tape ended, status 42.
deitrix: data launch LINETEST.HTP
deitrix: data tape rc=42
deitrix: tapes list n=2 FAULT.HTP* LINETEST.HTP
deitrix: data clock 09:30:07 2026-11-23 Monday | 
deitrix: data setter field=1 2026-02-01 07:00 | 
deitrix: data set_time 1769929200 rc=0
```

The CLOCK page logs once a second while the time runs.

SETTINGS is a list with two rows, `Audio` and `Tape autorun`, at the NOTES list's place. Each frame of it logs `deitrix: data settings sel=<n> count=2`. A fresh SELECT on `Audio` opens the audio page, on every kernel. A fresh SELECT on `Tape autorun` steps it between `On` and `Off`, counts a change for `DEITRIX.SAV` and logs `deitrix: settings autorun=on` or `off`.

**The audio page.** `src/screens/data_audio.c` is a nested level of SETTINGS. It has six rows: `Volume`, `Radio tunes`, `Effects`, `Recordings`, `Games` and `UI sounds`. When `sys_info` answers, the open reads the four levels with `dx_plat_level`. When a read fails, the page shows `Volume` and `UI sounds` only. It starts on `Volume`. It draws under the sub-tab row as an open note does: `AUDIO` at x 12, a faint rule at 22, the rows from 28. The five gauge rows are drawn by the page's own `gauge_row()`, with the gauge widget. `UI sounds` shows its label and the value's word at the right. 8 px under the rows a dim line says what the selected row covers. Deitrix keeps no copy of the levels outside the open page: Pip-OS holds them.

Pip-OS owns the master too, and the volume wheel moves it without Deitrix. The page keeps no copy of it. For each frame and each step it reads `dx_plat_master()`, or `dx_settings_t.volume` when that is negative. A wheel event marks the shell's frame dirty, so the row follows the turn in the same step, and the next step starts from the new level. The volume service keeps the copy and asks for the stores.

A fresh SELECT on a row starts adjusting it. The row then shows `>` at x 2, and the line under the rows says `Turn to set the level. Push when done.`.

| Key | On a row | While adjusting |
|---|---|---|
| UP, DOWN | Move one row. At an end the key is ignored, so a fresh step plays the deny tone | The row's level to the next multiple of 5, within 0 to 100, through `dx_ui_turn()`: clockwise is up. Further detents step too. One `dx_plat_level_set` and one `dx_autosave_note_levels()` per step, then the MOVE tone as the row's kind and `DX_UI_SOUNDED`. At a limit, or when the set fails, the key is handled and a fresh step plays the deny tone |
| UP, DOWN on Volume | As on a row | The master from the level read now to the next multiple of 5. A step calls `dx_radio_set_volume()`, then `dx_settings_set_volume()` whatever it returns, then `dx_autosave_note_levels()`, and returns `DX_UI_HANDLED | DX_UI_DIRTY`, so the shell plays its move tone at the new level. It is refused only when the stepped level equals the level read, at 0 or 100 |
| SELECT | Starts adjusting. On `UI sounds` it steps the setting once instead: `dx_ui_sound_next()`, `dx_settings_set_ui_sound()`, `dx_ui_sound_enable()` | Ends adjusting |
| BACK | Closes the page | Ends adjusting. The page stays |
| PAGE_PREV, PAGE_NEXT | `data.c` closes the page and pages | The same, and adjusting ends |

A further detent of SELECT or BACK does nothing. A move of the mode selector changes the tab, and DATA's `leave` closes the page. `dx_data_reset()` closes it too. The values stay.

Each event the page takes logs one line: `deitrix: audio open volume=80 radio=40 sfx=100 recordings=50 games=30` at the open, or `open volume=80` with two rows, `row=recordings`, `end row=sound`, `adjust radio`, `done volume`, `radio=45`, `volume=75`, `refused games=0`, `refused volume=100`, `failed sfx rc=-5`, `failed volume rc=-1`, `sound=0`, `closed`, and `idle` for an event that changes nothing.

DATA writes no save of its own. The audio page asks the autosave to store the levels and the master, and a master or UI sounds step changes the settings that `DEITRIX.SAV` holds. The only state it changes outside the screen is the clock, through `set_time`.

### MAP

`src/screens/map.c` shows the maps of MAP.INI, one sub-tab per map in file order: LOCAL, then WORLD. A card with one map has one sub-tab. PAGE_PREV and PAGE_NEXT move between them. At the first sub-tab PAGE_PREV goes to the last, and at the last PAGE_NEXT goes to the first. With one map the screen ignores them, and a fresh step plays the deny tone. No view of MAP changes state, so it writes no save. Nothing ticks: the screen redraws only after a key.

- The map view draws the map's lines in dim, fitted into the pane between the sub-tab row and the status row with `dx_map_fit()`. The fit keeps the aspect ratio, centres the map and leaves a margin of 8 px. The pane is the clip rectangle while the map draws. Each place is a 5 px square in fg. The selected place is a reticle: a 9 px ring around a 3 px dot, with a 3 px tick out of each side. The map's title sits at the right of the sub-tab row in dim text. Under a faint rule, the status row shows the selected place's name at the left and its kind at the right in dim text. UP and DOWN cycle the places in file order and wrap at both ends. SELECT opens the detail. With no places the row says "No places on this map.", and UP, DOWN and SELECT deny. With one place UP and DOWN deny too. A map with places and no lines shows the places alone.
- The detail shows the place's name in the title row, then four key rows: the kind, the position as the file gives it, the map's title and the place's number, such as "2 of 7". Under them a locator shows the whole map in a faint frame, the other places dim and the place as the reticle. Back returns to the map with the same place selected. PAGE_PREV and PAGE_NEXT close the detail and show the other map on every detent. Each map keeps its place. With one map the screen ignores them, the detail stays, and a fresh step plays the deny tone. UP, DOWN and SELECT deny.

The format has no owner position and no unit, so the detail shows no distance. It has no note per place either.

When MAP.INI is missing, ignored or holds no valid map, the body shows "No map on the card." and a dim reason, such as "MAP.INI missing", "MAP.INI line 4" or "MAP.INI holds no map.". The controls do nothing there, and a fresh step of each plays the deny tone.

Leaving the tab closes the detail. The sub-tab and each map's selected place stay.

The hint names the keys that do something now. See [Footer hints](#footer-hints). A single map without places and the empty state use the shell's hint.

`src/model/map_view.c` holds the pure helpers: the pane fit with its margin, a line in pixels, the place cycling, the marker squares and the position text. A map point lands on the pixel `dx_map_to_px()` gives: rounded to the nearest, halves up.

The tab logs one line when a frame shows another view, just before the present, and the time the map view took after each map frame. The first frame after the tab opens logs nothing:

```
deitrix: map shows LOCAL place=2
deitrix: map drew 0 ms
deitrix: map detail LOCAL place=2
deitrix: map shows none
```

The time comes from `ticks_ms`, which moves in 10 ms steps in QEMU. With the largest map the format allows, 64 lines of 16 points and 24 places, each redraw of the map view logged 0 ms on raspi0 and raspi2b in QEMU, and under 100 ms on every board.

### RADIO

`src/screens/radio.c` is the control panel of the radio service. It has one page and no sub-tabs.

- **The stations.** One row per station of RADIO.INI, in file order. A station whose file is missing or broken is dim. The station on air shows `ON AIR` at the right.
- **Now playing.** Under a faint rule, two rows. While an audio item plays: "Playing tape", then the item's title in dim text, cut to the row. No station shows `ON AIR` then, since `dx_radio_current()` is -1, and a paused item shows nothing here. While a station plays: "Playing" and its name, then its kind in dim text: `tune` for `kind = tune`, `recording` for `kind = pcm`. When nothing plays: "Radio off." in dim text. When the last start failed or an error stopped the station: "Station has nothing to play." and the reason, such as `LULLABY.TUN missing`.

The space under the block stays empty. The volume and UI sounds are set on DATA's audio page.

UP and DOWN move one cursor through the stations. They stop at the first and the last station: a step past either end is ignored and logs `end row=`, so a fresh step plays the deny tone. The selected row is inverse. With no stations there is no cursor.

| Row | Key | Does |
|---|---|---|
| Station | SELECT | Starts it, or stops it when it plays. Starting one stops the station before |
| Station | PAGE_PREV, PAGE_NEXT | Not handled: nothing happens, nothing logs, and a fresh step plays the deny tone |
| Station | TUNE_DOWN, TUNE_UP | Moves the cursor one station and tunes it |

A tuner step onto another station stops the radio, halts the hum, plays the `tuner` table when `dx_ui_sound_play()` allows it, and calls `dx_radio_tune()`, never `dx_radio_play()`. So the stations a spin passes open no file, and the one it ends on starts from the service's tick, 100 ms after the last detent at the earliest. A step onto the station on air, or onto the one that waits in the tuning state, only moves the cursor. A step onto a station that cannot play leaves the radio off and shows "Station has nothing to play.". A step past the first or the last station is ignored, so the shell plays the deny tone once for a fresh step. With no stations the tuner is ignored.

BACK does nothing on any row and logs `idle`. The service plays on whatever tab is shown, so leaving the tab does not stop the radio. The cursor stays while the ROM runs.

The tab reads the stations from `dx_content_radio()`, the last station from `dx_content_settings()`, and what plays from `dx_radio_current()` and `dx_radio_failed()`. A start sets the last station with `dx_settings_set_station`, which counts a change only when the value changes, and the autosave writes DEITRIX.SAV. A stop keeps it.

At start the cursor goes to the last station. The radio does not resume: the station is only selected.

When the service changes what plays, such as at the end of a track played once, its tick asks for a redraw. The tab has no tick of its own.

Without RADIO.INI, or with a file the loader ignored, the list area says "No stations on the card." and the reason in dim text, such as `RADIO.INI missing`. The tab then takes no event: `hint` returns NULL, so the footer shows the shell's `MODE: change tab`. A turn, a push and a long push are ignored and log `idle`, and a page event logs nothing. The shell plays the deny tone for a fresh one.

The footer hints are in [Footer hints](#footer-hints).

Each key the tab takes logs one serial line before the redraw: `deitrix: radio row=3`, `end row=0`, `station=4`, `off`, and `idle` for a key that changes nothing. A tuner step logs `station=2` when it tunes, `row=0` when it lands on the station on air and `end row=4` at an end. A start that fails adds `deitrix: radio cannot play`. A frame that shows another state logs `deitrix: radio shows Playing Hearth`, `shows Off` or `shows Cannot play Lullaby`, just before the present. While an audio item plays it logs `deitrix: radio shows Playing tape <FILE>`, with the file name, since a title can fill the line, and once more for each other item.

## Holotapes

A holotape is a separate image. DATA's TAPES list starts it with `holo_launch`, see [DATA](#data). Each one lives in its own folder under `holotapes/` with a Makefile that includes the SDK's `pipos-app.mk` with `KIND := holotape`. `make holotapes` builds them into `build/holo/`, and `make` builds them with the ROM. The top Makefile passes them to Pip-OS's `TAPE=` list, so `make sdimage`, `make run` and `make bootdir` put them in `/PIPBOY/HOLO/`.

### Culvert

Culvert is a pipe-turning puzzle, a game tape of about 14 KiB. Its save `CULVERT.SAV` sits in `/PIPBOY/SAVE` beside DEITRIX.SAV and INV.SAV, and none of them reads another. [CULVERT.md](CULVERT.md) says how to play it.

| File | Role |
|---|---|
| `logic.c`, `logic.h` | Pieces, the level generator, the flood fill, the solved test, the seed, the timer and the save record. Pure. |
| `game.c`, `game.h` | The state machine: title, play, pause, solved, exit. Its inputs are a press of a key, a turn of the tuner and the mode event. The mode event leaves from every state and writes the save. Pure. |
| `draw.c`, `draw.h` | The screens, through the drawing calls |
| `input.c`, `input.h` | Maps one kernel event to the game's input. A turn of the list knob is UP or DOWN, of the submenu wheel `CV_KEY_LEFT` or `CV_KEY_RIGHT`, once per detent and at most 8 times. A turn of the tuner is the game's dial event with its detents. The click of the push is SELECT and its long push BACK. A mode event of any position is the game's mode event, once. Any other event maps to nothing. Pure. |
| `main.c` | `pip_main()`, the event loop, the log lines, the sounds and the save calls |
| `icon.pbm` | The 32x32 META icon, a pipe elbow |

The pure files make no system call and keep no global, so the host tests link them. `game.c` takes an event or a tick and sets effect bits and one log code: what to draw, which sound to play, whether to save or exit. `main.c` acts on them. It maps each kernel event with `cv_input_map()` and gives the game the input as many times as the count says, 0 or 1 today. `main.c` also checks the kernel's numbers in `input.h` against the SDK's header with `_Static_assert`. It waits with `wait_event` and a timeout that ends at the next change on screen: the next second of the clock while a level runs, the next flourish frame after a solve, forever on the title and the pause menu.

A piece is a 4-bit mask of its openings: north 1, east 2, south 4, west 8. A clockwise quarter turn rotates the mask one bit left.

The level number fixes the puzzle:

1. The seed is MurmurHash3's 32-bit finaliser applied to the level number XOR `0x43554C56`, and never 0.
2. The size class is `(level - 1) / 3`, at most 8. The classes are 5x4, 6x4, 6x5, 7x5, 8x5, 8x6, 9x6, 10x6 and 10x7.
3. The source is the tile at `(w / 2, h / 2)`.
4. A random spanning tree grows from the source. Each step takes a random edge from the tree to a tile outside it, with xorshift32 seeded by the seed. A tile's piece is its set of tree edges. This is the solution.
5. Each tile turns a random 0 to 3 quarters. If the level is still solved, the first tile that is not a cross turns once more.

The flood fill goes from the source through openings that meet an opening of the neighbour. The level is solved when the fill reaches every tile and no opening faces a wall or a closed side.

The tile size is the largest multiple of 4 that fits the grid in 296x176 pixels, at most 40. It is 40 pixels at 5x4 and 24 at 10x7. The title row takes the top 28 pixels, the status row the bottom 28.

The save is `CULVERT`, 30 bytes, little-endian:

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | `CVLT` |
| 4 | 1 | Version, 1 |
| 5 | 1 | Size classes, 9 |
| 6 | 2 | Highest level reached, 1 or more |
| 8 | 18 | Fewest moves per size class, `0xFFFF` for none |
| 26 | 4 | CRC-32 of bytes 0 to 25 |

A record of another size, magic, version or class count, a bad CRC or a level of 0 is ignored, and the game starts fresh.

A push still down from the launch sends nothing more to the tape, as Pip-OS's input rules say. So the title waits for a fresh click.

The tape logs one line per step on the serial console, after the frame is on screen: `culvert: title`, `culvert: level n= w= h= seed=`, `culvert: cursor x= y=`, `culvert: turn x= y= connected=`, `culvert: menu item=`, `culvert: pause`, `culvert: resume`, `culvert: solved level= moves=`, `culvert: done` when the message shows, `culvert: idle` for a key that changes nothing, and `culvert: exit rc=0`. It also logs `culvert: load rc=` and `culvert: save rc=`. A mode event logs the exit line, then the save line. Before the exit line, `culvert stats: grid draws= ms=` gives the number of full grid redraws and their total time from `ticks_ms`.
