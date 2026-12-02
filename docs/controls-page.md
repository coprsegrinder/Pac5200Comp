# The Controls page (Step 64)

Pause menu (Escape; a pad's Back button): **Resume, Graphics Options, Sound, Controls, Help, Exit Game** (your decision: Controls is its own item; Help keeps the tips, one page).

## What it shows
The keys or buttons of the **device used last**, each with an icon the program draws itself (`src/port/app/controls.hpp`, with the font and canvas of `canvas.hpp`):
- the keyboard: key caps (ARROWS, W A S D, ENTER, P, BACKSPACE, `*`/F2/KEYPAD `*`, `#`/F3/KEYPAD `/`, I J K L, 0 to 9, ESC, F11);
- an Xbox pad: the D-pad, the stick, the round A/B/X/Y buttons in the pad's colours, the pills MENU and VIEW;
- a DualShock 4 and a DualSense: the PlayStation symbols (cross, circle), the pills OPTIONS and SHARE (DualShock 4) or CREATE (DualSense);
- another pad (SDL's other types): called GAMEPAD and shown with the Xbox layout.

Left and Right show the other devices, round and round; a line under the title says whether the page shows the device in use. Looking does not change the device in use; pressing a key or button on a device does.

## What the page says a pad does (today)
| | Xbox | DualShock 4 | DualSense |
|---|---|---|---|
| Move | D-pad or left stick | same | same |
| START the game | Menu | Options | Options |
| Open this menu | View | Share | Create |
| In the menu: choose | D-pad | D-pad | D-pad |
| In the menu: select | A or Menu | Cross or Options | Cross or Options |
| In the menu: back | B or View | Circle or Share | Circle or Share |

The pad has no keypad yet (pause, reset, one or two players, level, digits); the page lists only what works. Step 65 adds those to the same tables (`controls::rows_for`).

## How the device is found
Any key: the keyboard. A pad's button, or a stick pushed past the dead zone (12,000 of 32,767): the pad's kind from `SDL_GameControllerGetType` (Xbox 360 / One, PS4, PS5; any other type: GAMEPAD). Only the first pad is opened (a second pad and plugging in or out are Step 65). For tests and pictures: `--device keyboard|xbox|ds4|dualsense|pad` names the device in use at the start; `--push PAD_BACK,PAD_DOWN,PAD_UP,PAD_A,PAD_B` feeds a pad's buttons; `--show-menu controls` draws the page.

## Checks
`test_menu`, `test_controls` (tables, widths, twelve icons, colours), four program tests (`app_controls_*`), nine hand mutations (all detected), pictures of the four pages.

## Limits
**Not tried with a real pad**: the classification of a pad's type (`SDL_GameControllerGetType`) is the user's test (and Step 65's). The icons are 11 pixels high in the 336 x 240 picture, drawn from rectangles and discs, not the makers' artwork.
