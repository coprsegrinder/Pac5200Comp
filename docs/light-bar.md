# Light bar (Step 67)

**Asked for:** Modernization plan, Step 67 (after the reference's `docs/71`). The light bar of a DualShock 4 or DualSense follows the game.

## The setting
Controls page, under Vibration: **Light Bar: Off / On**. The default is **On** (the full brightness); Off keeps the light dark. (Earlier versions had Off / Light / Heavy; an old settings file still loads: light and heavy mean On.) It is greyed when no connected pad has a light bar (an Xbox pad has none). A change is seen on the pad at once. Kept in `save/settings.ini` (`light_bar=off|on`).

## The colours (red, green, blue at Heavy)
| When | Colour |
|---|---|
| Title and game-over screens, ordinary play | Pac-Man yellow (255, 190, 0) |
| While a ghost is blue | blue (20, 50, 255) |
| A ghost eaten | white for 12 frames |
| Pac-Man caught | red for 50 frames, then fading back to yellow over 30 |
| The pause menu, or the game paused with P | dim yellow (70, 55, 0) |
| After the program ends | dim blue (0, 0, 64) |

The red of a death comes before the white flash, the flash before the blue. Colours and lengths are the reference's, except that the red of a death is held before it fades (after your test: on a DualSense the fade from the first frame was not seen as red).

## Two pads
In a running game only the pad of the player whose turn it is is lit; the waiting one is **dark** (your decision), also while the game is paused with P. In a one-player game pad 2 is therefore dark. In the menu both are dim yellow, on the title screen both yellow. The places are those of the Controls page, so swapping the pads moves the light.

## How it is built
`haptics.hpp` (no SDL) computes the colour with the rumble from the same snapshot (now also: is a ghost blue) and `pad_colour` decides what each place shows. `main.cpp` sends it with `SDL_GameControllerSetLED` when it changes. The game is only read.

## Checks
`test_haptics`, `test_menu`, `test_settings`, `ctest app_pads_light` (two virtual PlayStation pads, the real orders to their lights), `ctest app_settings`, hand mutations, pictures of the page.

## Limits
Tested with a real pad by the user and approved (2026-12-04). The program test meets a death in a real game; blue and white are checked on made-up snapshots. The gold flash for an achievement comes with Step 71.

An achievement earned flashes gold for 1.5 s, after a death's red and before the other colours (Step 71, `docs/achievements.md` section 6).
