# The Controls page (Step 64)

Pause menu (Escape; a pad's Back button): **Resume, Graphics Options, Sound, Controls, Help, Exit Game** (your decision: Controls is its own item; Help keeps the tips, one page).

## What it shows
The keys or buttons of the **device used last**, each with an icon the program draws itself (`src/port/app/controls.hpp`, with the font and canvas of `canvas.hpp`):
- the keyboard: key caps (ARROWS, W A S D, ENTER, P, BACKSPACE, `*`/F2/KEYPAD `*`, `#`/F3/KEYPAD `/`, I J K L, 0 to 9, ESC, F11);
- an Xbox pad: the D-pad, the stick, the round A/B/X/Y buttons in the pad's colours, the pills MENU and VIEW;
- a DualShock 4 and a DualSense: the PlayStation symbols (cross, circle), the pills OPTIONS and SHARE (DualShock 4) or CREATE (DualSense);
- another pad (SDL's other types): called GAMEPAD and shown with the Xbox layout.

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
- The pad in place 1 moves player 1, the pad in place 2 player 2. **A pad that is the only one connected is the first stick**, whichever place it has: the first stick serves both players, as the keyboard's arrows do. With two pads, player 2 can still be moved by pad 1 as well (the same rule).
- Both pads send the same keys and both drive the menu.
- Keyboard and pads work together: a direction held on either counts.
- When the menu closes, a pad's button or direction still held does nothing until it is let go. A keyboard key held across the menu likewise: key repeats are ignored in the game.
- Unplugging during play does not pause the game.

## How the device is found
Any key: the keyboard. A pad's button, or a stick pushed past the dead zone (12,000 of 32,767): the pad's kind from `SDL_GameControllerGetType` (Xbox 360 / One, PS4, PS5; any other type: GAMEPAD). With two pads, the page shows the one used last. For tests and pictures: `--device keyboard|xbox|ds4|dualsense|pad` names the device in use at the start; `--push PAD_BACK,PAD_DOWN,PAD_UP,PAD_A,PAD_B` feeds a pad's buttons; `--push VPAD_PLUG:xbox|ds4|dualsense, VPAD_UNPLUG:n, VPAD_DOWN:n:button, VPAD_UP:n:button, VPAD_AXIS:n:x|y:value, WAIT, SHOW` works SDL's virtual pads (real plug-in and input events); `--show-menu controls` draws the page.

## Checks
`test_menu`, `test_controls`, `test_pads`, the program tests `app_controls_*` and `app_pads_*` (virtual pads), hand mutations, pictures of the pages.

## Limits
**Not tried with a real pad by a program**: virtual pads carry the makers' identification numbers but are not the real devices (over USB or Bluetooth); that is the user's test. The icons are 11 pixels high in the 336 x 240 picture, drawn from rectangles and discs, not the makers' artwork.
