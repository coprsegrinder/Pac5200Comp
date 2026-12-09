# The Controls page (Step 64)

Pause menu (Escape; a pad's Back button): **Resume, Graphics Options, Sound, Controls, Achievements (Step 70), Help, Exit Game** (your decision: Controls is its own item; Help keeps the tips, one page).

## What it shows
The keys or buttons of the **device used last**, each with an icon the program draws itself (`src/port/app/controls.hpp`, with the font and canvas of `canvas.hpp`):
- the keyboard: key caps for the keys the player chose (the usual ones: UP DOWN LEFT RIGHT and W S A D, ENTER, P, BACKSPACE, F2/KEYPAD `*`, F3/KEYPAD `/`, then 0 to 9, ESC, F11); the last row of the page, **Change keys** (C3), opens a page where each of the nine actions (the four directions, START, PAUSE, RESET, 1 OR 2 PLAYERS, GAME LEVEL) has two places for a key: Left/Right choose the place, Enter waits for a key, Delete empties the place, Esc cancels; a key another action has changes places with it; Esc, F11 and Delete keep their jobs; Reset the keys puts the usual ones back. Restore Defaults leaves the keys alone. Player 2 has no keys of its own (the I J K L keys are gone): the same keys move whoever's turn it is, and a second pad is still player 2's;
- an Xbox pad: the D-pad, the stick, the round A/B/X/Y buttons in the pad's colours, the pills MENU and VIEW;
- a DualShock 4 and a DualSense: the PlayStation symbols (cross, circle), the pills OPTIONS and SHARE (DualShock 4) or CREATE (DualSense);
- another pad (SDL's other types): called GAMEPAD and shown with the Xbox layout.

**Vibration** (under the rows, Step 66, `docs/vibration.md`): Off, Light or Heavy, greyed when no pad can rumble. **Light Bar** under it (Step 67, `docs/light-bar.md`): Off, Light or Heavy, greyed without a DualShock 4 or DualSense.

**Swap player 1 and 2 pads** (under it; your decision after testing Step 65): with two pads, Up or Down chooses the line and Enter (A, Cross) exchanges the pads' places, until the program is closed or a pad is unplugged and another takes its place. With fewer than two pads the line is greyed. With two pads, the line under the title says which player the pad pressed last is, which also tells two pads of one kind apart.

Left and Right show the other devices, round and round; a line under the title says whether the page shows the device in use. Looking does not change the device in use; pressing a key or button on a device does.

## What a pad does (Step 65)
| | Xbox | DualShock 4 | DualSense |
|---|---|---|---|
| Move | D-pad or left stick | same | same |
| START | Menu | Options | Options |
| PAUSE | X | Square | Square |
| RESET (held 1 second) | Y | Triangle | Triangle |
| `*`: 1 or 2 players | LB | L1 | L1 |
| `#`: game level | RB | R1 | R1 |
| Open this menu | View | Share | Create |
| In the menu: choose | D-pad | D-pad | D-pad |
| In the menu: select | A or Menu | Cross or Options | Cross or Options |
| In the menu: back | B or View | Circle or Share | Circle or Share |

Your decisions at Step 65: this layout; the keypad digits are not on the pad (the game acts only on `*`, `#`, START, PAUSE and RESET, F-268).

## Two pads, plugging in and out, held buttons (`src/port/app/pads.hpp`)
- The first pad plugged in takes place 1, the next place 2; a third waits and takes a place that comes free. Pads may be plugged in or out at any time. Unplugging lets go of everything that pad held; the other pad keeps its place.
- The pad in place 1 moves player 1, the pad in place 2 player 2. **With two pads, player 2 is moved only by the second pad and the keys I, J, K, L**; pad 1, the arrows and W A S D move player 1 alone (your decision after testing Step 65). **A pad that is the only one connected is the first stick**, whichever place it has: the first stick serves both players, as the keyboard's arrows do.
- Both pads send the same keys and both drive the menu.
- Keyboard and pads work together: a direction held on either counts.
- When the menu closes, a pad's button or direction still held does nothing until it is let go. A keyboard key held across the menu likewise: key repeats are ignored in the game.
- **Whoever starts the game is player 1** (your decision, Step 67): when the second pad's START is pressed, the two pads change places before the game begins. A game started from the keyboard leaves the places as they are; if it is a two-player game and a pad is connected, the pads do not move player 1: every pad (and the keys) moves player 2. With a single pad that started a two-player game, the keys do not move player 1.
- **Which pad is which until then:** connection order. Pads already connected at the start come in the order Windows and SDL report them, which the program does not control; the swap above corrects it.
- Unplugging a pad while a game is running (from START to its game over) opens the pause menu.

## How the device is found
Any key: the keyboard. A pad's button, or a stick pushed past the dead zone (12,000 of 32,767): the pad's kind from `SDL_GameControllerGetType` (Xbox 360 / One, PS4, PS5; any other type: GAMEPAD). With two pads, the page shows the one used last. For tests and pictures: `--device keyboard|xbox|ds4|dualsense|pad` names the device in use at the start; `--push PAD_BACK,PAD_DOWN,PAD_UP,PAD_A,PAD_B` feeds a pad's buttons; `--push VPAD_PLUG:xbox|ds4|dualsense, VPAD_UNPLUG:n, VPAD_DOWN:n:button, VPAD_UP:n:button, VPAD_AXIS:n:x|y:value, WAIT, SHOW` works SDL's virtual pads (real plug-in and input events); `--show-menu controls` draws the page.

## Checks
`test_menu`, `test_controls`, `test_pads`, the program tests `app_controls_*` and `app_pads_*` (virtual pads), hand mutations, pictures of the pages.

## Limits
The automatic tests use SDL's virtual pads, which carry the makers' identification numbers but are not the real devices; the user's test with their pads passed (2026-12-03, before the swap and the pause on unplugging). The icons are 11 pixels high in the 336 x 240 picture, drawn from rectangles and discs, not the makers' artwork.

## Standard layout (2026-12-09, the same in all five ports)

Top to bottom: the device row (Left/Right browse Keyboard, Xbox, PlayStation), the bindings of that device, CHANGE BINDINGS directly under them, then Vibration, Light bar and (two pads) Swap pads, and Back last. While a pad is shown CHANGE BINDINGS is greyed with "KEYBOARD ONLY" (a pad's buttons are fixed here); the selection skips it.

Menu standard (2026-12-09): the main menu reads Resume, Graphics Options, Sound, Controls, Achievements, Help, Restore Defaults, Quit Game; the Controls page ends with a BACK row; the Graphics rows read DISPLAY MODE, FRAME RATE, CRT FILTER, PAUSE WHEN LEFT; the question pages are NO then YES.

## The mouse in the menu (C7)
Moving the pointer over an item marks it; the left button does what Enter does (on a row that holds a value, such as the display mode, the volume or the Device row, the left half of the row is Left and the right half is Right); the right button goes back, as Esc; the wheel moves the mark. On the Change bindings page the column that is clicked chooses which of the two keys is meant. A click while the program waits for a key cancels the wait; on the Help page it goes back. The pointer is shown over the full screen while the menu is open. `Menu::item_at` holds the rows' places (the same numbers as `Menu::draw`); `window_to_picture` in `picture_fit.hpp` finds the picture's pixel under the pointer, also on a scaled screen.

New Game (2026-12-10): the second row of the main menu in every port, labelled NEW GAME. It asks first (NO is chosen); YES starts the machine again at the title screen (the console's Reset). Achievements and settings stay.
