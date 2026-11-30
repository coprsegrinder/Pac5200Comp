# Interrupts, main loop and title screens of the port (Stage 77, eighth part)

Tools: `tools/oracle_vectors.py` (12 new generators, 6,205 vectors), `tests/test_front.cpp`, `tests/oracle.hpp` (strobes), `tools/build_port.py --mutations` (22 new faults). Findings F-360 to F-364, tests T-301 to T-307. Builds on `docs/intermission-movie.md`.

## 1. What was translated
| Function | Module | ROM | What it does |
|---|---|---|---|
| `vertical_blank` | `interrupts` | `$85D1` | clears `DliStep` and `FrameWait`, font `$F8`, counts `VblCount` |
| `key_event` | `interrupts` | `$85E5` | the debounced key: menu keys, pause; returns `KeyAction` (F-361) |
| `dli_game`, `dli_title`, `dli_intermission` | `interrupts` | `$854F`, `$85A2`, `$751C` | the display-list interrupts of the game, the title screens and the intermission: fonts and colours after WSYNC |
| `main_pass`, `finish_pass` | `main_loop` | `$850F-$854C` | one pass of the main loop (F-362) |
| `start_game` | `main_loop` | `$8497` | a new game: variables, screens, backups, one wait for the vertical blank, `RoundSetup`, `NewGameSetup` |
| `title_step`, `title_setup`, `clear_scores_one_player`, `clear_scores_two_players`, `easter_egg` | `frontend` | `$8719`, `$8665`, `$8696`, `$86B2`, `$9786` | the title and menu screens, the score line of the game and the credit screen |

**The main program as a whole.** The ROM's main program is: the start-up (`$8386`), `$8497`, then `MainLoop` forever, with interrupts doing the rest. In the port: `start_game` (one wait point, as `intermission_step`), `main_pass` once per frame after the vertical blank, `intermission_step` frames in between when the game step asks for the intermission, and `key_event` returning what the frame driver must do: **START** abandons the main program and calls `start_game` again (the ROM jumps to `$8497` from the interrupt and resets the stack, abandoning an intermission too); **RESET** restarts the start-up. Assembling this into `step_frame` with the firmware's part of the interrupts is Stage 80.

## 2. How it is checked
The oracle method of Steps 39-46. Handlers run to where the ROM's interrupt exit begins (`stop_at`), the pass to `MainLoop` or to the intermission call, the start of a game as a chain with its wait at `$84CF`. The main-pass generator reuses the game-step state with a title state, the pause flag, the high-score digits and the score lines. WSYNC and HITCLR are strobes: the value written is not compared. All vectors are equal; 22 mutations are detected (142 of 142 in all, one needed a better vector, F-363).

## 3. Limits
- The start-up (`$8386/$8391`, module `boot`) is not translated: the oracle needs the decoder's end pointers in `InPtr`/`OutPtr` and the real machine runs vertical blanks during it (`VblCount`, `FrameWait`); both belong to the frame driver's replay of Stage 80.
- The firmware's part of the interrupts (the 5200 BIOS: saving registers, copying the shadows, calling `VVBLKD` and `VKEYPD`) and the assembly of `step_frame` are not translated.
- About 24 ROM entries remain, mostly entry points and tails of translated routines.
