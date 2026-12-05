# Vibration (Step 66)

**Asked for:** Modernization plan, Step 66 (after the reference's `docs/71`). The pads' two rumble motors follow what happens in the game.

## The setting
Controls page (Escape, Controls), under the control list: **Vibration: Off / Light / Heavy** (Up or Down to it, Left / Right or Enter to change it). The default is **Heavy**; Light is 40 % of Heavy. It is greyed when no connected pad can rumble. It is kept in `save/settings.ini` (`vibration=off|light|heavy`).

## What rumbles
| Event | Found in the game's state | Big / small motor (of 255) | Frames (59.92 a second) |
|---|---|---|---|
| Power pellet | a bit of `pellet_mask` of the player in turn goes out | 140 / 230 | 22 |
| Ghost eaten | a ghost's mode becomes `$42` (eyes) | 230 / 255 | 28 |
| Pac-Man caught | `death_phase` starts | 255 / 255 | 80 |
| Extra life | `extra_life_awarded` of that player | 180 / 230 | 36 |
| Board cleared | `board_cleared` | 220 / 220 | 44 |

An effect is full, then falls over its last quarter; of effects that run together each motor takes the stronger. A change of turn is not an event. The strengths and lengths are the reference's; how they feel is the user's judgement.

## When the motors are at rest
On the title and game-over screens, while the game is paused (P) and while the pause menu is open: running effects are dropped, not resumed. SDL's orders to a pad run out after 300 ms (they are renewed every 100 ms while a motor runs), so a motor cannot stay on if the program stops answering; a DualSense is the exception (below).

## Two pads
Only the pad of the player whose turn it is rumbles (your decision after testing; at first both did). In a one-player game that is pad 1. A single pad serves both players and always rumbles. A change of turn stops what was still running. The pads' places are those of the Controls page, so swapping them moves the rumble too.

## How it is built
`src/port/app/haptics.hpp` (no SDL): a snapshot of the game in, the two strengths out. `main.cpp` takes the snapshot after each frame, **reads only**, and sends the result with `SDL_GameControllerRumble`, except to a DualSense, which is sent the program's own report (see below). Test runs (`--headless`) open only SDL's virtual pads, so a real pad that is plugged in is neither used nor buzzed.

## DualSense (changed at Step 67)
SDL's order to a DualSense with current firmware uses the newer rumble mode, which is much lighter than a DualShock 4. The program therefore sends its own report (`ds5_rumble_report`: the older mode at full strength) with `SDL_GameControllerSendEffect`, and uses SDL's order only if that is refused. Such an order does **not** run out after 300 ms: the program stops the motors at rest and at exit, but if it stops answering or is killed, a DualSense's motor may stay on until the pad is given another order or switched off.

## Checks
`test_haptics`, `test_menu`, `test_settings`, `ctest app_pads_rumble` (real orders to two virtual pads: player 1's pad only when Pac-Man is caught), `ctest app_pads_rumble_turns` (a two-player game: pad 2 on player 2's turn), `ctest app_settings`, hand mutations, pictures of the page.

## Limits
Tested with real pads by the user and approved (2026-12-04). Of the five events the program test meets only the death in a real game; the other four are checked on made-up snapshots.

An achievement earned adds one short pulse (Step 71, `docs/achievements.md` section 6).
