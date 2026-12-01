# Culvert

Culvert is a pipe-turning puzzle. It ships on the Deitrix card as the holotape `/PIPBOY/HOLO/CULVERT.HTP`.

## Start it

In Deitrix, go to DATA, then TAPES. Pick "Culvert" and push the list knob. Deitrix stops the radio and writes its saves first. When you quit, Deitrix shows TAPES again with "Tape ended, status 0." under the list.

The title screen offers "New game" and "Quit". After you solve a level, it also offers "Continue (level N)", where N is the next level you have not solved.

## The goal

The grid holds square tiles. Each tile holds a pipe piece: an end cap, a straight, an elbow, a tee or a cross. The tile with the ring is the source. Water flows from the source through the pipes that meet.

Pipes the water reaches are bright. The others are dim. You solve the level when every tile is bright and no pipe opens into a wall or into a side with no pipe. Every level has a solution with no loops.

Levels are not stored. The level number alone sets the puzzle, so level 12 is the same on every device. The grid starts at 5 by 4 tiles and grows every three levels, up to 10 by 7 from level 25 on. There is no last level.

## Controls

Culvert takes the controls of the device. Its hints name them: `TURN` is a turn of the list knob, `PUSH` a push and `HOLD` a long push.

| Control | Key on the serial console | Play | Menus |
|---|---|---|---|
| List knob, a turn | Up, Down | Move the cursor up or down, one tile per detent. It stops at the edges. | Move the bar |
| Submenu wheel | Left, Right | Move the cursor left or right, one tile per detent. It stops at the edges. | Nothing |
| Radio tuner | `[`, `]` | Turn the tile one quarter per detent, in the tuner's direction | Move the bar |
| List knob, a push | Enter | Turn the tile a quarter turn clockwise | Choose |
| List knob, a long push | Backspace, or Escape alone | Open the pause menu | Title: quit. Pause menu: resume. |
| Mode selector | `1` to `5` | Write the save and leave | Write the save and leave |

No control repeats. Culvert takes at most eight detents of the list knob or the wheel from one turn.

Each quarter turn counts as one move. A tuner turn of several detents turns the tile one quarter at a time. If a quarter solves the level, the turn stops there and the other detents are dropped. Four quarters bring a tile back, so a fast spin applies only its detent count modulo 4, in the tuner's direction. A spin of 5 detents turns one quarter and counts one move. A spin of 8 detents does nothing. In the menus, the tuner moves the bar one item per detent. Like the list knob, it stops at the first and last item and does not wrap. A turn of 2 detents from the first item reaches the third.

A move of the mode selector ends Culvert at once, on every screen. It writes its save and leaves with status 0, and Deitrix shows the tab at the selector's position. A level that was not solved is not saved. Pip-OS gives a tape one second to leave after the move. If the save takes longer, Pip-OS ends the tape, and TAPES shows "Tape ended by the mode selector." when you come back to DATA. The status row shows the level, the moves and the time as `m:ss`. The clock stops while the pause menu is open.

When the level is solved, the network flashes and a short tune plays. Then the screen shows "Level N done in M moves". A push starts the next level, and a long push opens the pause menu.

## The pause menu

A turn of the list knob or the tuner moves the bar. A push chooses. A long push resumes.

- Resume: back to the level.
- Restart level: the same level from the start, with no moves and the clock at 0:00.
- Quit: leave the tape. You go back to TAPES in Deitrix.

## What is saved

Culvert keeps one save, `CULVERT.SAV`, in `/PIPBOY/SAVE`. It holds the highest level you reached and, for each grid size, the fewest moves you solved a level of that size in. It is written each time you solve a level, and when the mode selector ends Culvert. A missing or damaged save starts fresh, with no message.

## Sound

A turn plays a short tick. A turn that brings water to new tiles plays two rising notes instead. A solved level plays a short tune. The game plays the same with the volume at 0.
