# Player movement and eating routines of the port (Stage 77, second part)

Tools: `tools/oracle_vectors.py` (four new generators, 2,400 vectors), `tests/oracle.hpp`, `tests/test_player.cpp`, `tests/test_lowlevel.cpp`, `tools/build_port.py --mutations` (eleven new faults). Findings F-328 to F-333, tests T-266 to T-271. Builds on `docs/ghost-routines.md`.

## 1. What was translated
| Function | Module | ROM | What it does |
|---|---|---|---|
| `draw_lives` | `common` | `$8D36` | the life icons of the current player: 3, 2 or 1 lives show 3, 2 or 1 icons at `ScreenBuf+$374/$376/$378`, any other count none (F-329) |
| `add_score_full` | `common` | `$935C` | `add_score` of Step 39 and, when the extra life was awarded, `draw_lives` (the ROM's jump to `$8D36`) |
| `eat_dot` | `player` | `$9224` | eats the dot or power pellet under the player (F-330) |
| `move_player` | `player` | `$7000` | pot decode, requested direction, the player's steps with turns, steps and eating (F-331) |

**Correction of Step 39.** The tail `$8D36` was described as the extra-life sound and timer. It is the life-icon display; the extra-life award itself only sets two scratch bytes (`$E8` = `$79`, `$E9` = 0) before the jump. No sound is requested, so the question of how the port represents sound requests is still open for the sound module (Stage 78 on).

## 2. How it is checked
The oracle method of Step 39: 600 random inputs per routine in the simulator; the translation must give the same whole RAM image. New in the generators: valid score lines for `add_score_full` and the eating routines; players in the middle of a tile with the maze cell set (dot, empty, pellet, anything), at the four pellet positions and on the junction grid; related pot pairs near the margins of the direction rule (`value`, `value +/- 5`, `$C8 - value +/- 5`). The pots need no hardware model: the firmware copies them into `$11-$18`, which the generators poke. All 2,400 vectors are equal at the first run; the 6,600 earlier vectors are unchanged (same hash).

Mutations: 11 new faults (dot score, the 244th dot, the frightened-time level cap, the frightened-again test, the stick threshold, the margin, a tie rule, the frightened speed index, the turn note in `$86`, the two-life icons, `add_score_full`) are each detected: 31 of 31 in all.

## 3. Limits
- Random states only. Of the 600 `move_player` vectors only 14 clear a cell and 8 eat a pellet (the player must stand in the middle of a tile after a step); `eat_dot` itself has 174 and 65.
- The ROM's `L9E9B` table also holds the text of the screen; only its first nine bytes are used as the reverse-direction table.
- 91 of the 107 routines remain.
