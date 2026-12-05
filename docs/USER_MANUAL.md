# User manual

This page is for the person who wears the device. It needs no programming knowledge.

Deitrix is the program the wrist computer runs after Pip-OS starts. It shows your status, your items, your notes, your maps and a radio on five tabs. It also runs holotapes, such as the game Culvert.

Deitrix has run on one real board: a Pi Zero W 1.1, on 2026-11-24. There it booted, read its data files, took keys sent over serial and saved its settings on the card. At the next power-on it loaded those settings, reached all five tabs and ran Culvert from TAPES until Quit. The knobs, the wheels, the mode selector, the screen and the speaker are still untested on any device, and nobody has heard the radio. QEMU only logs the sound.

The pictures on this page are the test screenshots of one emulated board. The tests compare each screen with them pixel for pixel. They are doubled to 640 by 480, as Pip-OS shows them.

## Contents

- [What you need](#what-you-need)
- [Turning it on](#turning-it-on)
- [The screen](#the-screen)
- [Controls](#controls)
- [STAT](#stat)
- [INV](#inv)
- [DATA](#data)
- [Playing Culvert](#playing-culvert)
- [MAP](#map)
- [RADIO](#radio)
- [Saving](#saving)
- [The clock](#the-clock)
- [Your own content](#your-own-content)
- [When it does not start as it should](#when-it-does-not-start-as-it-should)
- [Troubleshooting](#troubleshooting)

## What you need

- A device that runs Pip-OS. Pip-OS's [user manual](https://github.com/RobCo-Industries/Pip-OS/blob/98926b10b3b4d8cb0a65ab49a08bf60917b125ef/docs/USER_MANUAL.md) lists the boards and the parts.
- An SD card built for Deitrix. [BUILD.md](BUILD.md) explains how to build one.

## Turning it on

Pip-OS starts first and prints its boot lines. Among them, `1 HOLOTAPE FOUND` counts the holotapes on the card, and `LOAD ROM(1): DEITRIX 0.1.0` says Deitrix passed Pip-OS's checks. Pip-OS's manual explains [every boot line](https://github.com/RobCo-Industries/Pip-OS/blob/98926b10b3b4d8cb0a65ab49a08bf60917b125ef/docs/USER_MANUAL.md#what-you-see-at-boot).

Deitrix then reads its content and its saves from the card and opens the tab at the mode selector's position. Without a position it opens the tab you used last, or STAT the first time. The radio does not start by itself.

## The screen

The screen is 320 by 240 pixels. Pip-OS doubles it on a 640 by 480 display.

![The STAT tab, STATUS sub-tab, on the sample card](../tests/golden/stat.png)

| Part | Where | What it shows |
|---|---|---|
| Tab bar | Top row | STAT, INV, DATA, MAP and RADIO. The active tab is a filled block. |
| Unsaved mark | Top row, left of the clock | A `!` while your changes have not reached the card. See [The unsaved mark](#the-unsaved-mark). |
| Clock | Top right | The time as `HH:MM` in UTC, or `--:--` when the device has no time. See [The clock](#the-clock). |
| Sub-tabs | Under the tab bar | The pages of the tab. The active one is bright and underlined. RADIO has none. |
| Body | Middle | The page. A status row at the bottom of the body shows a summary or a result on some pages. |
| Footer | Bottom row | The controls that do something on this view, such as `TURN: move  PUSH: open`. For 3 seconds after a tape slot change, a notice instead. See [The tape slot](#the-tape-slot). |

The footer names the controls of the device. `TURN` is a turn of the list knob, `WHEEL` a turn of the submenu wheel, `PUSH` a push of the list knob and `HOLD` a long push. `TUNER` is a turn of the radio tuner, which only RADIO uses. The mode selector changes the tab on every view, so a footer never names it, except one: a view with no control of its own shows `MODE: change tab`. A view whose only control moves between sub-tabs shows `WHEEL: page`.

### The unsaved mark

![The header with the clock at 09:47](../tests/golden/clock_0947.png)

The picture above shows the clock area. When a change has waited 12 seconds without reaching the card, a `!` appears just left of the clock. It does not blink. A card that works never shows it, because a save takes at most 10 seconds.

The `!` goes away as soon as every change is on the card. If it stays:

1. Check that the card is in place, not full and not locked.
2. Make any change, or start a holotape. Both make Deitrix try to write again.
3. Do not power off while it shows. Changes not on the card are lost at power-off.

## Controls

The device has a mode selector with five positions, a list knob that you turn and push, a submenu wheel, a radio tuner, a volume wheel, a flashlight button and a power button. None of them has been tried on real hardware yet. On 2026-11-24 one Pi Zero W ran Deitrix with keys sent over serial, as the six buttons of the Pip-OS of that day. LEFT reached all five tabs then. Between them, LEFT, RIGHT, DOWN, SELECT and BACK worked in STAT, INV, RADIO, TAPES and Culvert. UP was not sent there.

| Control | What it does | Name on screen |
|---|---|---|
| Mode selector | Shows the tab at its position: STAT, INV, DATA, MAP or RADIO. It is the only way to another tab. | None |
| List knob, a turn | Moves the selection, scrolls a text or changes a value. One step per detent. | `TURN` |
| List knob, a push | Opens, starts, marks or confirms | `PUSH` |
| List knob, a long push | Goes back one level from a nested view. It never changes the tab. | `HOLD` |
| Submenu wheel | Moves to the previous or the next sub-tab. After the last comes the first, and before the first the last. On a tab with one page it does nothing and the low tone plays. In an item's detail it closes the detail and changes the category. In an open note it closes the note and changes the sub-tab. In the clock setter it closes the setter without storing and changes the sub-tab. On the audio page it closes the page and changes the sub-tab. In a place's detail it closes the detail and shows the other map. | `WHEEL` |
| Radio tuner | On RADIO, moves to the previous or the next station and tunes it, one station per detent. On any other tab it does nothing and the low tone plays. Culvert uses it too. | `TUNER` |
| Volume wheel | Pip-OS moves the master volume by 5 per detent, on every tab and while a holotape runs. A bar in the footer shows the level for 1.5 s after the last detent, and Deitrix keeps the level on the card. | None |
| Flashlight button | Pip-OS turns the whole screen white, and back on. In the light the list knob, its push, the submenu wheel and the tuner do nothing. The radio and a recording play on. | None |
| Power button | A short press: Pip-OS turns the screen off, and back on. Off, Deitrix sleeps: see [Standby](#standby). Held 3 s, or `[input] power_hold_ms`: Pip-OS halts. | None |

A nested view is a page you open from a list: an item's detail, an open note, a place's detail, the clock setter, the audio page. From inside any of them, the submenu wheel closes the view and changes the sub-tab: the category in INV, the sub-tab in DATA, the map in MAP. The clock setter closes without storing. With one sub-tab the wheel does nothing, the view stays and the low tone plays. Only the long push goes back one level.

The rest of this manual names each control by the word the screen shows: TURN for the list knob's turn, WHEEL for the submenu wheel, PUSH for the push and HOLD for the long push.

Pip-OS handles the volume wheel, the flashlight button and the power button itself. For a turn of the volume wheel, Deitrix shows a `VOLUME` bar in place of the footer hint for 1.5 s after the last detent. The controls still work as the hidden hint says. A turn plays the high tone, and the low tone at 0 or 100, where the level stays. The bar always shows the volume in force: a step of the `Volume` row on the audio page moves it too. The audio page follows the turn at once. While a holotape runs the tape gets the turn, and Deitrix reads the new volume when the tape ends. No bar comes up then, and a bar still shown takes the new volume. Deitrix gets an event for each button too.

While the screen is white, Deitrix drops a turn of the list knob, its push, its long push, a turn of the submenu wheel and a turn of the tuner. They change nothing and play no sound, and the long push does not end the light. The mode selector still changes the tab, and its sound plays. The volume wheel, its bar and its tone work as always. The radio and a recording play on, and the clock, the autosave and the tape slot run on. A tape that goes in during the light starts a recording, and a program waits until the light ends. Deitrix keeps drawing the tab underneath, so the right picture shows at once when the light ends. Two controls end the light: the flashlight button, which turns the screen back on, and a short press of the power button, which turns it off. The light has no time limit.

A holotape gets the flashlight button's event while it runs, and Deitrix does not. If the light is still on when the tape ends, Deitrix takes the screen as on, and the list controls work in the light. One press of the flashlight button ends the light then.

On a board, the four encoders sit on GPIO: the list knob with its push, the submenu wheel, the tuner and the volume wheel. The mode selector and the two buttons sit on the control expander. None of it is tried on hardware.

### Standby

A short press of the power button turns the screen off, and Deitrix sleeps. It stops the radio and every sound, pauses a recording that plays and keeps its place, writes every save that waits, and hides the volume bar and any tape notice. Then it takes no control until the screen comes on again. The list knob, its push, the submenu wheel, the tuner, the mode selector and the tape slot do nothing while it sleeps. Deitrix keeps the tab, the open view, every selection, the last station and the settings.

The next short press turns the screen on. The flashlight button turns it white first, and Deitrix sleeps on behind the white; its next press turns the screen on. At the wake Deitrix shows the view it left, such as an item's detail or an open note. When the mode selector moved while it slept, it shows that tab. The radio stays off, and no sound plays. A tape that went in during standby shows its notice and its list at the wake, and starts nothing. A paused recording stays paused: a push on it on TAPES resumes it where it stopped. Every change not yet on the card, such as one that failed at power-off or a volume turn made just before, is written at once, before the first frame. The first frame shows the [unsaved mark](#the-unsaved-mark) only when a change is still not on the card. This holds after a standby of any length.

The volume wheel still works while Deitrix sleeps. Pip-OS moves the volume, Deitrix shows no bar and plays no tone, and both files hold the new volume 2 seconds after the last detent, and at most 10 seconds after the first one. A detent at the end of the range changes nothing and does not delay the write.

A short press during the tape start sound on `Full` starts no tape: Deitrix sleeps as after any other press. A second press in the same sound wakes it on TAPES, and a push starts the tape. The flashlight button after the first press keeps Deitrix asleep, as in any standby. A holotape gets the power button's event while it runs, and Deitrix does not. If the screen is still off when the tape ends, Deitrix runs behind the dark screen until the next press of the power button.

A press of the power button held 3 s, or `[input] power_hold_ms`, halts Pip-OS with no warning to Deitrix. Deitrix writes a change 2 seconds after you make it, so a change made before the press is on the card. A change made in the last 2 seconds before the halt, so while you hold the button, is lost. With `[input] power_hold_ms` under 2500, a change made just before the press can be lost. While a holotape runs Deitrix writes nothing, so a turn of the volume wheel made then is stored only after the tape ends. A card that refuses the write loses the change, as at any other time.

At start, Deitrix reads the mode selector. On a device with the control expander it opens the tab at the selector's position and stores it as the tab you used last. With the selector between two positions it opens the tab you used last and shows `Mode selector gives no position.`. With no expander, as in QEMU, it opens the tab you used last, or STAT the first time. After a holotape it reads the mode selector again and shows that tab.

### Long push and turns

No control repeats. Holding the push down gives one long push, after 600 ms unless `PIPOS.CFG` sets another time. A fast turn of a knob gives several detents at once, and Deitrix takes at most eight of them from one turn. Further detents move lists, scroll text and change values, such as a count or the volume.

A turn of the submenu wheel from inside a view closes it and moves one sub-tab per detent. So a fast turn of two detents from a place's detail closes it and comes back to the map it started from.

### Key tones

With `system_sound = yes` in `PIPOS.CFG`, a short rising chirp plays when the first screen appears. It stays silent when UI sounds are off or the radio plays, and with the system sound off, the default.

A control that does something plays a short tone. A turn of the list knob, the submenu wheel or the tuner, a push or a long push that does nothing on the view plays a short low tone. Further detents of one turn never play the low tone. The mode selector on the tab already shown plays nothing. The tones stay silent while the radio plays, and when UI sounds are off on the audio page.

With UI sounds on `Full`, these actions play a sound of their own in place of their tones:

| Action | Sound |
|---|---|
| The mode selector changes the tab | `mode` |
| A sub-tab changes, an INV category included | `tab` |
| A list row moves | `scroll` |
| PUSH | `select` |
| HOLD | `highlight` |
| PUSH or the tuner starts a station, or PUSH stops one | `tuner` |
| PUSH starts a holotape | `tape_start`, before the tape starts |
| A holotape ends and returns to Deitrix | `tape_stop` |

When one control does two of these, the first row of the table wins, except that a station or a holotape plays its own sound and not `select`. A station starts once the `tuner` sound ends. A station tuned by the tuner starts a moment after the last detent, on every setting of UI sounds. A holotape starts once `tape_start` ends, half a second at most after PUSH. A control that does nothing keeps its low tone. A count change, a volume step, a text scroll and a new map place keep the move tone. `Full` needs `system_sound = yes` in `PIPOS.CFG`. Without it RADIO and the audio page offer only `On` and `Off`, and a saved `Full` shows `On` and plays the tones.

### The hum

With UI sounds on `Full + hum`, a quiet hum runs under the sounds of `Full`. It starts a quarter of a second after the first screen, once the chirp has ended. Each sound of the table above plays over it, and the hum goes on after the sound with no gap. The hum is a loop of 2.3 s. Its level swells and falls once per loop.

A station stops the hum. The `tuner` sound then plays alone, and the hum comes back a quarter of a second at most after the `tuner` sound of the stop. A holotape stops it too. It comes back after the tape returns and `tape_stop` has played. A key tone also stops it for a moment, then it comes back.

The hum is very quiet. At a volume under 50 it turns to grit. `Full + hum` needs `system_sound = yes`, as `Full` does. Without it a saved `Full + hum` shows `On` and plays the tones.

### In QEMU

Type the keys in the terminal that runs `make run`. They are the development keys of Pip-OS, and the same keys work on a board's serial console.

| Key | Control |
|---|---|
| `1` to `5` | The mode selector: STAT, INV, DATA, MAP or RADIO |
| Up, Down | A turn of the list knob: TURN |
| Enter | A push of the list knob: PUSH |
| Backspace, or Escape alone | A long push: HOLD, after the hold time |
| Left, Right | A turn of the submenu wheel: WHEEL |
| `[`, `]` | A turn of the tuner: TUNER |
| `-`, `=` | A turn of the volume wheel |
| `l` | A press of the flashlight button |
| `p` | A short press of the power button |
| `P` | The power button held until Pip-OS halts |

## STAT

STAT shows the owner of the device and the device itself. It has three sub-tabs: STATUS, ATTRS and ABOUT. Nothing on STAT changes your data.

**STATUS** shows the owner's name in large letters and the owner's line under it. Under a rule it shows up to 6 gauges, each with a bar and its value, such as `82/100`. See the picture in [The screen](#the-screen).

**ATTRS** lists up to 12 attributes, the name at the left and the value at the right. Ten rows fit, so a longer list scrolls.

![The ATTRS sub-tab](../tests/golden/stat_attrs.png)

**ABOUT** shows the device, refreshed each second:

![The top of the ABOUT sub-tab](../tests/golden/stat_about_top.png)

| Row | Meaning |
|---|---|
| Deitrix | The version of Deitrix |
| Pip-OS | The version of Pip-OS |
| ABI | The version of the interface between Pip-OS and Deitrix |
| SoC | The chip of the board, such as `BCM2836` |
| RAM | The memory the board gives the processor, in MiB |
| Uptime | Time since power-on, as days then hours, minutes and seconds, such as `0d 00:00:12` |
| Time | The date and time in UTC, or `no clock` |

Under these rows ABOUT shows up to 3 lines of text from the profile. A value Pip-OS does not give shows `unknown`.

| Sub-tab | Key | What it does |
|---|---|---|
| ATTRS, with 2 or more attributes | TURN | Move through the list |
| Any | WHEEL | Change the sub-tab. Left of STATUS comes ABOUT, and right of ABOUT comes STATUS. |

Other controls play the low tone.

| Message | Meaning |
|---|---|
| `No profile on the card.` | `PROFILE.INI` is not on the card. ABOUT still works. |
| `The profile was not read.` | `PROFILE.INI` is broken. The line under it gives the reason, such as `PROFILE.INI line 12`. |
| `No attributes in the profile.` | The profile has no attributes |

## INV

INV lists what you carry. Each category has a sub-tab, such as TOOLS, FOOD, GARDN and MISC on the sample card.

![The INV list](../tests/golden/inv.png)

**The list** shows the items of the category. Each row shows the name and, at the right, the count and its unit, such as `20 m`. A count of 0 is dim. A marked item has a small square before its name. The row at the bottom gives the number of entries and their total weight, such as `4 entries, 760 g`.

| Key | What it does |
|---|---|
| TURN | Move the selection |
| WHEEL | Change the category. Past the last comes the first, and before the first the last. With one category the low tone plays. |
| PUSH | Opens the item |

**The detail** shows the item's name, its Count, its Weight when it has one, its Category and whether it is Marked. Under them it shows the item's note.

![An item's detail](../tests/golden/inv_detail.png)

| Key | What it does |
|---|---|
| TURN | Clockwise adds one to the count, a turn back takes one, from 0 to 999. A fast turn counts fast. |
| PUSH | Marks or unmarks the item |
| HOLD | Back to the list, on the same row |
| WHEEL | Closes the detail and changes the category, as in the list. Each category keeps its row. With one category it does nothing and the low tone plays. |

Counts and marks are saved on the card. See [Saving](#saving). Leaving the tab closes the detail. INV remembers the category and the row until power-off.

| Message | Meaning |
|---|---|
| `No items on the card.` | `ITEMS.INI` is missing or holds no category. A second line gives the reason when the file is broken, such as `ITEMS.INI line 12`. |
| `Nothing here.` | This category has no items |

## DATA

DATA has four sub-tabs: NOTES, TAPES, CLOCK and SETTINGS. Leaving the tab closes an open note, the clock setter and the audio page, and clears the result lines. DATA remembers the sub-tab and the selections.

### NOTES

NOTES lists the notes on the card by title, in file name order. Ten rows fit.

![The NOTES list](../tests/golden/data_notes.png)

| Key | What it does |
|---|---|
| TURN | Move the selection |
| PUSH | Opens the note |

An open note shows its title, a rule, then its text. A very long note ends with `[text cut]`.

![An open note](../tests/golden/data_note.png)

| Key | What it does |
|---|---|
| TURN | Scroll the text one line, when it is longer than the screen |
| HOLD | Back to the list, on the same note |
| WHEEL | Closes the note and changes the sub-tab |

| Message | Meaning |
|---|---|
| `No notes on the card.` | The card has no notes, or no `NOTES` folder |
| `The notes were not read.` | The `NOTES` folder could not be read. A second line gives the reason. |
| `The note could not be read.` | This note's file could not be read |

### TAPES

A holotape is a cartridge that holds games, tools, recordings and texts. TAPES lists the items of the card, in `/PIPBOY/HOLO/`, with the extension `.HTP`. An item is a game, a tool, a recording or a text. Each row shows the item's title and its kind at the right: `GAME`, `UTIL`, `AUDIO`, `TEXT`, or `?` for a kind this Deitrix does not know. Two kinds have no row: the data a program keeps beside it, and the label of a tape. The selected item's icon shows at the top right when it has one. The default card holds one item, the game Culvert.

![The TAPES list with Culvert](../tests/golden/culvert_tapes.png)

![TAPES with a game, a recording, a text and an unknown kind](../tests/golden/data_tapes_kinds.png)

A game or a tool runs, and a recording plays: see [Recordings](#recordings). This Deitrix shows no text. The kinds ran in QEMU and on the host, not on a board.

| Key | What it does |
|---|---|
| TURN | Move the selection |
| PUSH | Runs a game or a tool. Plays, pauses or resumes a recording. On a text or a `?` item it starts nothing and says `This item needs a newer system.` |
| HOLD | Stops the recording that plays or is paused, when it is the selected row. It goes back to its start. |

A tape takes the whole screen while it runs. When it ends, Deitrix comes back on TAPES. When you turn the mode selector while a tape runs, Pip-OS ends a tape that still runs one second later, and Deitrix shows the selector's tab.

When you push the list knob, Deitrix does this:

```mermaid
flowchart TD
    A[PUSH on an item that is no recording] --> B{A program?}
    B -- no --> C["This item needs a newer system."]
    B -- yes --> D[Write every change not on the card yet]
    D -- write failed --> E["Save failed. Push again runs it."]
    E -- PUSH again --> F
    D -- written --> F[Stop the radio]
    F --> G[Run the tape]
    G --> H[Back on TAPES with a result line]
```

Deitrix writes your changes first, so a tape that crashes the device loses nothing. The radio stays off after the tape.

When the write fails, the tape does not start, and the radio keeps playing. The line under the list says `Save failed. Push again runs it.`. Push again to run the tape anyway: your recent changes are then not on the card. Moving the selection or leaving TAPES cancels this second chance.

After a tape, one line under the list says how it ended:

![TAPES after a tape ended with status 42](../tests/golden/data_tapes_status.png)

| Line | Meaning |
|---|---|
| `Tape ended, status N.` | The tape ended by itself. N is the number it returned, and the tape decides what it means. Culvert always returns 0. |
| `Tape was stopped by the system.` | The tape crashed and Pip-OS stopped it |
| `This item needs a newer system.` | The item is a text or a kind this Deitrix does not know, or a recording in a format it does not know. Nothing started. |
| `The item could not be read.` | A recording could not be opened or read, or its file is wrong. It stopped, or did not start. |
| A tape does not start by itself | It was in at power-on, it went in during standby, `Tape autorun` is off, or it holds several items and its label names none | Pull it and put it back in, turn `Tape autorun` on, or push on the item in TAPES |
| A tape starts a program you did not want | `Tape autorun` is on | Turn `Tape autorun` off in DATA, SETTINGS |
| `Tape pulled while playing.` | You pulled the slot card while one of its recordings played. The sound stopped. |
| `Not a holotape.` | The file failed Pip-OS's checks |
| `Card error.` | The card failed while Pip-OS read the tape |
| `Tape not found.` | The file is no longer on the card |
| `Tape pulled while running.` | You pulled the slot card while its tape ran. Pip-OS stopped the tape. |
| `Tape ended by the mode selector.` | You moved the mode selector while the tape ran, and the tape did not leave within one second. Pip-OS stopped it. The line shows when the selector is back on DATA by then. Culvert leaves by itself, so it ends with status 0 unless its save takes too long. |
| `The tape could not start.` | Any other error |

The line goes away when you move the selection or leave TAPES.

| Message | Meaning |
|---|---|
| `No holotapes on the card.` | `/PIPBOY/HOLO/` holds no item that TAPES shows |
| `The holotapes could not be read.` | Pip-OS could not list the tapes |

#### Recordings

A recording is an item of the `AUDIO` kind. PUSH on it plays it. PUSH on the recording that plays pauses it, and PUSH again resumes it where it stopped. HOLD on it, playing or paused, stops it and takes it back to its start. On another row HOLD does nothing.

![TAPES while a recording plays](../tests/golden/data_tapes_playing.png)

The row of the current recording reads `PLAYING` or `PAUSED` in place of `AUDIO`, wherever the selection is. The line under the list says `Playing 02:14 of 05:30` while it plays, and `Paused 02:14` while it is paused. It counts once a second. A result line of the selected row takes its place until the selection moves.

| Row | Key | Footer |
|---|---|---|
| A recording that does not play | PUSH plays it | `TURN: move  PUSH: play` |
| The recording that plays | PUSH pauses it, HOLD stops it | `PUSH: pause  HOLD: stop` |
| The paused recording | PUSH resumes it, HOLD stops it | `PUSH: resume  HOLD: stop` |

A recording plays on every tab, and in the light. The radio and a recording never play together: a recording stops the station, and a station pauses the recording. A second recording pauses the first. Each of the last 16 recordings keeps its place until power-off, so a push plays it on from there. Standby pauses a recording, and so does running a program: it stays paused after the program. A recording that ends goes back to its start, and the next one does not start by itself. The mode selector ends a game, never a recording. The tuner does nothing on TAPES, and the low tone plays. A recording plays at the `Recordings` level of the [audio page](#sound-levels).

The player ran in QEMU and on the host, with the slot card served from memory. Nothing ran on a board, and nobody heard it.

#### The tape slot

Some Pip-Boys have a holotape slot: a second card that goes in and out while Deitrix runs. Pip-OS turns it on with `[holotape] slot = on` in `PIPOS.CFG`. Deitrix uses it only when Pip-OS reports a slot. With no slot, nothing on the screen mentions one.

Put tapes in the root folder of the slot card, as `NAME.HTP`. Slot tapes come first in TAPES, and their kind reads `SLOT GAME`, `SLOT UTIL`, `SLOT AUDIO`, `SLOT TEXT` or `SLOT ?`. When a slot tape has the same file name as a tape on the boot card, TAPES shows only the slot tape. Pull the card and the boot card's tape comes back.

![TAPES with a slot tape first](../tests/golden/data_tapes_slot.png)

The list follows the slot while you look at it. You stay on TAPES. When a tape goes in, the selection goes to the item that starts by itself, else to its first item. When you pull a tape, the selection stays on the same tape, and when the selected tape leaves, on the same row.

A tape can carry a label, the item `TAPE.HTP`. Its title then shows above the list, and the items of the tape come in the label's order.

Each change shows a notice in the footer for 3 seconds, on any tab. The keys keep working while it shows.

![TAPES with the notice of a card that went in](../tests/golden/data_tapes_slot_notice.png)

| Notice | Meaning |
|---|---|
| `Tape loaded. 3 items.` | A card went in and its items are listed. The count leaves out the items that have no row. |
| `Tape loaded. No items.` | A card went in with nothing TAPES lists |
| `Tape slot: card removed.` | The card came out |
| `Tape slot: card unreadable.` | The card cannot be used. Its tapes are not listed until you pull it. |

A card can take a moment to load. Until the notice shows, its tapes are not in the list.

If you pull the card while one of its tapes runs, Pip-OS stops the tape. Deitrix comes back on TAPES with `Tape pulled while running.`, and the tape is gone from the list.

If you pull the card while one of its recordings plays, the sound stops at once, and TAPES shows `Tape pulled while playing.`. On another tab the footer notice tells it. A recording of the boot card plays on. Put the same card back in, and a push on the recording goes on where it stopped. A recording of the slot card reads `SLOT PLAYING` or `SLOT PAUSED`.

Nobody has tried a slot on real hardware yet. The tests use a slot that Pip-OS fakes in memory.

##### When a tape goes in

A tape with one item starts that item by itself. A tape with several items starts the item its label names, or shows its list. A recording plays at once on every tab, and the footer says `Playing` and its title. A game or a tool runs at once on every tab: Deitrix writes the changes first, as before a push. A text starts nothing in this Deitrix, and the footer says `This item needs a newer system.`. An item of a kind this Deitrix does not know never starts. The selection of TAPES goes to the item that started. After a program that started by itself, the footer says how it ended.

Some tapes never start by themselves: a tape that was in at power-on, a tape that went in during standby, and any tape while `Tape autorun` is off. Each shows the notice with the count and the list. In the light a recording starts, and a program waits until the light ends. A waiting program is forgotten when the tape comes out or the screen goes off. When the write of the changes fails, the program does not start by itself: a push on TAPES starts it. The same tape in again starts again, and a recording goes on where it stopped.

![TAPES with the title of a label, its order and its start item](../tests/golden/data_tapes_label.png)

The label of this tape names `Side A` as its start item, so it plays and is selected.

### CLOCK

CLOCK shows the time as `HH:MM:SS` in large digits, then the date, the weekday and `The clock runs in UTC.`. It refreshes each second.

Without a time it shows `--:--:--` and `No clock. Push to set the time.`.

![CLOCK without a time](../tests/golden/data_clock_none.png)

PUSH opens the setter. It shows `Set the time, in UTC` and the fields year, month, day, hour and minute in one row. The active field is inverse, with its name under it.

![The clock setter](../tests/golden/data_setter.png)

| Key | What it does |
|---|---|
| TURN | Changes the active field. Clockwise is larger. Each field wraps at its ends. A fast turn changes it fast. |
| PUSH | Goes to the next field. On the minute it stores the time, with 0 seconds. |
| HOLD | Goes back to the previous field. On the year it cancels. |
| WHEEL | Closes the setter without storing and changes the sub-tab |

The footer says `TURN: set  PUSH: next  HOLD: back`, and on the minute `TURN: set  PUSH: store  HOLD: back`. The last row says `The last push stores it, 0 seconds.`.

The year runs from 2000 to 2099. The setter starts from the current time, or from 2026-01-01 00:00 when there is none.

| Message | Meaning |
|---|---|
| `Time set.` | The time is stored. The line under it says `Lost at power-off without a clock chip.` |
| `The clock chip did not take the time.` | The clock runs with the new time, but the clock chip did not store it. The setter stays open. |
| `The time was not set.` | Pip-OS refused the time. The setter stays open. |

### SETTINGS

SETTINGS is a list with two rows. PUSH on `Audio` opens the [audio page](#sound-levels), on every Pip-OS. PUSH on `Tape autorun` steps it between `On` and `Off`, and the card keeps it. It starts `On`. With it `Off`, a tape that goes in starts nothing by itself: the notice with the count and the list still show.

![SETTINGS](../tests/golden/data_settings.png)

### Sound levels

The volume sets every sound. Four sound levels set each kind of sound under it. The audio page holds the volume, the four levels and UI sounds: DATA, SETTINGS, `Audio`, PUSH. It opens on `Volume`. HOLD closes the page. The submenu wheel closes it and changes the sub-tab. A move of the mode selector changes the tab and closes it too. The values stay.

![The audio page](../tests/golden/data_audio.png)

| Row | What it sets |
|---|---|
| `Volume` | Every sound of the device |
| `Radio tunes` | Stations that play a tune |
| `Effects` | Key tones, the tables of `Full`, the hum, the tape sounds, the tuner and the sounds of the boot |
| `Recordings` | Recorded stations, and recordings on TAPES |
| `Games` | Holotape games such as Culvert |
| `UI sounds` | `Off`, `On`, `Full` or `Full + hum` |

| Key | What it does |
|---|---|
| TURN | Move to another row. The line under the rows says what the row covers. At the first or the last row the low tone plays. |
| PUSH | Start adjusting the row. A `>` marks it, and the line under the rows says `Turn to set the level. Push when done.` On `UI sounds`, PUSH steps the setting once instead. A further detent of the push does nothing. |
| TURN, while adjusting | The level up or down to the next step of 5, from 0 to 100, one step per detent. Clockwise is up. At 0 or 100 the low tone plays. |
| PUSH, while adjusting | Stop adjusting |
| HOLD | Stop adjusting. On a row it closes the page. |
| WHEEL | Close the page and change the sub-tab |

![Adjusting Games](../tests/golden/data_audio_adjust.png)

A step applies at once, to the sound that plays too. With UI sounds on and the radio off, the step plays a short tone at the new level, so you hear it. A level is steeper than the volume: 50 gives about a quarter of the sound, not a half. A tune on a device with the system sound off follows a change at its next note.

A device starts at 30 for radio tunes, 100 for effects, 80 for recordings and 50 for games. A long tune at full level is far louder than the short interface sounds, so it starts lower. A level you set stays. A card whose levels were stored before keeps its stored numbers after an update. To get the built-in values back, remove `/PIPBOY/PIPOS.SET` from the card, or set the four levels by hand.

Pip-OS keeps the levels and the volume. The `Volume` row always shows the volume in force, also after a turn of the volume wheel, and a step starts from it. At power-on the volume Pip-OS starts at wins over the one in `DEITRIX.SAV`. Deitrix asks Pip-OS to store the levels on the card with the volume, as for a save, and keeps the volume and UI sounds in `DEITRIX.SAV`.

When Pip-OS cannot read the levels, the page shows `Volume` and `UI sounds` only.

## Playing Culvert

Culvert is a pipe-turning puzzle on the holotape `CULVERT.HTP`. Start it from DATA, TAPES. [CULVERT.md](CULVERT.md) has the full rules.

### The goal

The grid holds square tiles, each with a pipe piece: an end cap, a straight, an elbow, a tee or a cross. The tile with the ring is the source. Water flows from it through pipes that meet. Pipes with water are bright, the others dim.

You solve a level when every tile has water and no pipe opens into a wall or into a side with no pipe.

![A level in play](../tests/golden/culvert_mid.png)

### The title screen

![The Culvert title screen](../tests/golden/culvert_title.png)

The title offers `New game` and `Quit`. Once you have solved a level, it also offers `Continue (level N)` at the top, where N is the first level you have not solved.

| Key | What it does |
|---|---|
| UP, DOWN, or the tuner | Move the bar. It stops at the first and the last entry. |
| SELECT | Chooses |
| BACK | Quits to Deitrix |

### Playing

The status row at the bottom shows the level, the moves and the time as `m:ss`.

| Key | What it does |
|---|---|
| UP, DOWN | Move the cursor up or down, one tile per detent. It stops at the edges. |
| Submenu wheel | Move the cursor left or right, one tile per detent. It stops at the edges. |
| SELECT | Turns the tile a quarter turn clockwise |
| Tuner | Turns the tile one quarter per detent, in the tuner's direction |
| BACK | Opens the pause menu |

Each quarter turn counts as one move. Four quarters bring a tile back, so a fast spin of the tuner turns only the detents left over after whole turns. A spin of 5 detents turns one quarter.

Culvert needs BACK to pause or quit. On the device that is a long push of the list knob. In QEMU it is Backspace. Culvert's own hints name the device: `TURN`, `PUSH` and `HOLD`. A move of the mode selector writes Culvert's save and leaves the tape at once, on any screen. A level in play is not saved.

### Levels

The level number alone sets the puzzle, so a level is the same on every device. The grid starts at 5 by 4 tiles and grows every three levels, up to 10 by 7 from level 25 on. There is no last level.

When you solve a level, the pipes flash and a short tune plays. Then the screen says `Level N done in M moves`. SELECT starts the next level. BACK opens the pause menu.

### The pause menu

![The pause menu](../tests/golden/culvert_pause.png)

The time stops while the menu is open. UP, DOWN or the tuner move the bar, and SELECT chooses.

| Entry | What it does |
|---|---|
| Resume | Back to the level. BACK does the same. |
| Restart level | The same level from the start, with no moves and the time at 0:00 |
| Quit | Leaves the game. Deitrix shows TAPES with `Tape ended, status 0.` |

### The mode selector

A move of the mode selector ends Culvert at once, on every screen. Culvert writes its save and leaves. A level you did not solve is not saved, as after Quit. Deitrix then shows the selector's tab.

### How Culvert saves

Culvert writes its save, `CULVERT.SAV` in `/PIPBOY/SAVE/`, each time you solve a level. It keeps the highest level you reached and, for each grid size, your fewest moves. A level you quit before solving is not saved. A missing or damaged save starts fresh, with no message.

### Sound

A turn plays a short tick. A turn that brings water to new tiles plays two rising notes. A solved level plays a short tune. You can play without sound.

## MAP

MAP has one sub-tab per map: LOCAL and WORLD. A card with one map has one sub-tab. The map's title is at the right of the sub-tab row.

![The LOCAL map](../tests/golden/map_local.png)

The map shows its lines in dim and each place as a small square. The selected place has a ring and a cross around it. Its name and its kind are on the row under the map.

| Key | What it does |
|---|---|
| TURN | Select the previous or next place, when the map has two or more. The order wraps. |
| WHEEL | Change the map. Past the last comes the first, and before the first the last. With one map or none the low tone plays. |
| PUSH | Opens the place |

The place's detail shows its name, then Kind, Position, Map and Place, such as `2 of 7`. A small copy of the whole map under them shows where the place is.

![A place's detail](../tests/golden/map_detail.png)

HOLD returns to the map with the same place selected. WHEEL closes the detail and shows the other map. Each map keeps its place. With one map WHEEL does nothing and the low tone plays.

| Message | Meaning |
|---|---|
| `No map on the card.` | No map could be shown. The line under it gives the reason: `MAP.INI missing`, `MAP.INI holds no map.` or the broken line, such as `MAP.INI line 4`. |
| `No places on this map.` | The map has no places |

## RADIO

RADIO plays music. It lists the stations and says what plays. It has no sub-tabs.

![RADIO while a station plays](../tests/golden/radio_playing.png)

| Part | What it shows |
|---|---|
| Stations | One row per station. The one that plays shows `ON AIR`. A dim station has a missing or broken file. |
| Now playing | `Playing` and the station's name, then `tune` or `recording`. While a recording of TAPES plays, `Playing tape` and its title, and no station shows `ON AIR`. When nothing plays, `Radio off.`. |

TURN moves one cursor through the stations. It stops at the first and the last station, and the low tone plays. The selected row is inverse.

The tuner moves the same cursor, one station per detent, and tunes that station at once. It stops at the first and the last station: a turn past either end does nothing and the low tone plays once. On a fast spin the station starts only where the spin ends, a moment after the last detent: the stations it passes stay silent. Tuning to the station that plays changes nothing. A station with nothing to play stops the radio and says so. With no stations the tuner does nothing.

| Row | Key | What it does |
|---|---|---|
| A station | PUSH | Starts it, and pauses a recording that plays. On the station that plays, stops it and turns the radio off. |
| A station | TUNER | Moves to the previous or the next station and tunes it, and pauses a recording that plays |
| A station | WHEEL | Does nothing, and the low tone plays |

The radio keeps playing on the other tabs. At power-on it does not start: the cursor waits on the last station you played. Running a holotape stops it. The volume and UI sounds are set on the [audio page](#sound-levels), DATA, SETTINGS, and saved on the card.

| Message | Meaning |
|---|---|
| `No stations on the card.` | `RADIO.INI` is missing or broken. The line under it gives the reason, such as `RADIO.INI missing`. The tab then takes no control, and the footer says `MODE: change tab`. |
| `Station has nothing to play.` | The station could not start or stopped on an error. The line under it gives the reason, such as `LULLABY.TUN missing`. |

## Saving

Deitrix saves two files in `/PIPBOY/SAVE/` on the card:

| File | What it holds |
|---|---|
| `DEITRIX.SAV` | The last tab, the volume, UI sounds off, on, full or full with the hum, and the last station |
| `INV.SAV` | The count and the mark of every item |

On a Pip-OS with sound levels, Pip-OS also writes `/PIPBOY/PIPOS.SET` when Deitrix asks. It holds the volume and the four [sound levels](#sound-levels), and Pip-OS reads it at the next power-on. Deitrix asks after a change of the volume or of a level, a turn of the volume wheel included. At power-on the volume Pip-OS starts at wins: when `DEITRIX.SAV` holds another one, Deitrix takes the one of Pip-OS and writes both files once.

You never save by hand. Deitrix writes a file 2 seconds after the last change, and at most 10 seconds after the first one. It writes only when a value changed. Before a holotape runs, it writes at once.

A turn of the volume wheel is a change: both files hold the new volume 2 seconds after the last detent, and at most 10 seconds after the first one. A short press of the power button writes every change at once, before the screen goes dark. The wake writes every change that still waits, before the screen shows. A press held 3 s, or `[input] power_hold_ms`, halts Pip-OS with no warning: see [Standby](#standby) for what that can lose.

When the card cannot be written, Deitrix tries again 5 seconds later, up to 3 times, then waits for the next change. This holds for `PIPOS.SET` too, on a missing, locked or full card. Your changes stay on screen and in force but are not on the card, and the header shows the [unsaved mark](#the-unsaved-mark). They are lost at power-off. On TAPES, starting a tape then shows `Save failed. Push again runs it.`.

Pip-OS writes each save through two work files with the same name, one that starts with `~` and one that starts with `#`, such as `~INV.SAV` and `#INV.SAV`. After an interrupted save, it uses them to finish the save or bring back the old one. In normal use, leave these files in place.

To reset a save, turn the device off and put the card in a computer. Copy the `/PIPBOY/SAVE/` folder somewhere first if you may want it back. Then delete the save and its work files. If you delete only the `.SAV` file, Pip-OS can rebuild it from a work file.

- To start over, delete `DEITRIX.SAV`, `INV.SAV`, and any `~DEITRIX.SAV`, `#DEITRIX.SAV`, `~INV.SAV` or `#INV.SAV`.
- To start Culvert over, delete `CULVERT.SAV`, and any `~CULVERT.SAV` or `#CULVERT.SAV`.

## The clock

The clock runs in UTC. Pip-OS has no time zones.

- **With a clock chip** that holds a valid time, Pip-OS starts the clock from it at power-on. A time you set on DATA, CLOCK goes to the chip too, so it survives power-off.
- **Without a clock chip**, the device has no time at power-on. The header shows `--:--` and CLOCK shows `--:--:--`. Set the time on DATA, CLOCK. It runs until power-off.

The clock chip holds years 2000 to 2099, and the setter allows the same years. The tests use an emulated clock chip. No real chip has been tried with Deitrix yet.

## Your own content

Everything Deitrix shows comes from text files in `/PIPBOY/DATA/` on the card. Every file is optional. [CONTENT.md](CONTENT.md) gives the formats and every limit.

| File | Tab |
|---|---|
| `PROFILE.INI` | STAT |
| `ITEMS.INI` | INV |
| `NOTES/*.TXT` | DATA, NOTES |
| `MAP.INI` | MAP |
| `RADIO.INI`, `RADIO/*.TUN`, `RADIO/*.PCM` | RADIO |

1. Start from the sample files in `content/PIPBOY/DATA/` of the repository.
2. Edit them in a text editor. Keep `version = 1` at the top of each INI file. Keep each item's id when you change the item, so your saved counts stay.
3. Write a note as `NOTES/<NAME>.TXT`, with the title on the first line. Use upper-case 8.3 names for every file.
4. For music, write a `.TUN` tune and add a station to `RADIO.INI`. `python3 tools/tun2notes.py MY.TUN --wav my.wav` lets you hear it on a computer. For a recording, convert it to raw 8-bit unsigned mono at 8000 Hz. [CONTENT.md](CONTENT.md#making-your-own-content) gives a `sox` command.
5. Check the files: put them at `<dir>/PIPBOY/DATA/` and run `python3 tools/check_content.py <dir>`. It prints one line per problem and nothing when all is well.
6. Build the card again with `make sdimage` or `make bootdir`, or copy the files to the card's `/PIPBOY/DATA/`.

## When it does not start as it should

- **A bad save.** Hold the push of the list knob while you turn the device on. Pip-OS opens its [rescue screen](https://github.com/RobCo-Industries/Pip-OS/blob/98926b10b3b4d8cb0a65ab49a08bf60917b125ef/docs/USER_MANUAL.md#the-rescue-screen). Choose "Start with defaults". Deitrix then reads neither `DEITRIX.SAV` nor `INV.SAV` for that run. It opens as on a new card, and the footer says `Started with defaults.` until your first input. Deitrix deletes nothing. Your next change is saved as always and replaces the file.
- **A tape that hangs.** When a tape stops answering for ten seconds, Pip-OS ends it. Deitrix comes back and shows `Tape stopped: it did not answer.`.
- **A device that does not answer at all.** Hold the power button. After the halt it keeps going and restarts the device.

## Troubleshooting

| Symptom | Cause | What to do |
|---|---|---|
| `ROM(1) NOT LOADED: ...` at boot | Pip-OS could not load Deitrix | See Pip-OS's [boot table](https://github.com/RobCo-Industries/Pip-OS/blob/98926b10b3b4d8cb0a65ab49a08bf60917b125ef/docs/USER_MANUAL.md#what-you-see-at-boot) |
| `!` left of the clock stays | Changes cannot reach the card | Check that the card is in place, not full and not locked. Make a change to try again. Do not power off. |
| Changes are lost after power-off | The card could not be written, or power went off within 10 seconds of a change | Check the card. Wait until no `!` shows and 10 seconds have passed. |
| `--:--` in the header | The device has no time | Set it on DATA, CLOCK. Fit a clock chip to keep it. |
| The time is lost after power-off | No clock chip | Fit a clock chip, then set the time again |
| `The clock chip did not take the time.` | The chip did not store the time | The time runs until power-off. Check the chip. |
| `No profile on the card.` | `PROFILE.INI` is missing | Add it to `/PIPBOY/DATA/` |
| `The profile was not read.`, `PROFILE.INI line 12` | A broken line in the file | Fix that line. Run `tools/check_content.py`. |
| `No items on the card.` | `ITEMS.INI` is missing, broken or has no category | Read the line under it. Run `tools/check_content.py`. |
| Counts are back to the file's values | `INV.SAV` was deleted or damaged, or the item's id changed | Keep item ids the same when you edit `ITEMS.INI` |
| `No notes on the card.` | No `.TXT` files in `/PIPBOY/DATA/NOTES/` | Add notes there with 8.3 names |
| `The notes were not read.` or `The note could not be read.` | The folder or the file could not be read | Read the reason on the second line. Check the card on a computer. |
| `No holotapes on the card.` | No `.HTP` file in `/PIPBOY/HOLO/` | Put the tapes there with 8.3 names. `make bootdir` puts Culvert there. |
| `Save failed. Push again runs it.` | The card cannot be written | Check the card. A second push runs the tape without the save. |
| `Tape was stopped by the system.` | The tape crashed | Report it to the tape's author |
| `Not a holotape.` | The file is damaged or not a holotape | Copy the tape again |
| `Tape stopped: it did not answer.` | The tape made no call for ten seconds, so Pip-OS ended it | Report it to the tape's author |
| `Started with defaults.` in the footer | The device was started with "Start with defaults" | Nothing to do. Turn it off and on to read the saves again. |
| `This item needs a newer system.` | The item is a text or a kind this Deitrix does not know, or a recording in a format it does not know | Nothing to do: a game or a tool runs, and a recording in a known format plays |
| `The item could not be read.` | The recording is damaged, or the card failed | Copy the item again. Check the card. |
| `Tape pulled while playing.` | You pulled the slot card while its recording played | Put the card back and push on the recording: it goes on where it stopped |
| Culvert starts at level 1 again | Its save `CULVERT.SAV` was missing or damaged | Nothing to fix. The next solved level writes a new save. |
| `No map on the card.` | `MAP.INI` is missing, broken or holds no valid map | Read the line under it. Run `tools/check_content.py`. |
| `No stations on the card.` | `RADIO.INI` is missing or broken | Read the line under it. Run `tools/check_content.py`. |
| A dim station, or `Station has nothing to play.` | The station's file is missing or broken | Put the file named on the second line in `/PIPBOY/DATA/RADIO/` |
| No key tones | The radio plays, or UI sounds are off | Stop the radio, or turn UI sounds on, on the audio page |
| No sound at all | The volume is at 0 | Raise it on the audio page, or turn the volume wheel |
| No sound of one kind, such as the radio | Its sound level is at 0 | Raise it in the sound levels: DATA, SETTINGS, Audio |
| HOLD does nothing | You are on a top-level view, and HOLD never changes the tab | Move the mode selector |
| WHEEL does nothing and the low tone plays | The tab has one page, and the wheel never changes the tab | Move the mode selector |
| A fast turn stops acting | One of its detents opened or closed a view | Turn again |
| Holding the push does not repeat | No control repeats. A held push is one long push. | Push again for each step |
| The tab does not change on a board | Pip-OS reads the mode selector through the control expander at `0x20`. When no expander answers, the boot logs `expander=absent`. | Check the control expander, or type `1` to `5` on the serial console |
