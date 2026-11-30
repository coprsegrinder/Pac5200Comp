# Data structures and low-level operations of the port (Stages 75-76)

Tools: `tools/oracle_vectors.py` (the ROM's routines run in the simulator on random inputs: `--write` makes `analysis/step39/vectors.txt` and `tables.txt`, local only), `tools/build_port.py` (`--mutations` now includes eight faults in the translations), tests `test_lowlevel`, `test_tables`, `test_images`. Findings F-317 to F-323, tests T-250 to T-259. Builds on `docs/project-structure.md`.

## 1. Data structures (Stage 75)
The RAM image `pm::Ram` (Step 38) holds the state; Stage 75 adds the typed layer on top of it. All of it lies in shared headers, usable by every module.

| Header | Content | Evidence |
|---|---|---|
| `pm/types.hpp` | object counts (4 ghosts, the player as object 4), direction bits (up 1, down 2, left 4, right 8), ghost mode (`$02` ordinary, bit 7 frightened), the keypad keys the game acts on, maze size (23 x 40) and the tile-to-pixel rule (Y = `$24` + 8 x row, X = `$2E` + 4 x column), the glyph codes (empty, dot, pellet, life icon), the score-line layout | F-183, F-197, F-268, F-274, F-294 |
| `pm/views.hpp` | the 16-bit dots eaten (two parallel arrays), the pellets left (low four bits of the mask), the score as a number from the six screen-code digits (`$00` blank, `$10-$19`), maze cell access, tile positions | F-277, F-294 |
| `pm/ram_access.hpp` | byte access by original address, for the places where the program indexes past a named field (`RoundParams,Y`, `DotsEatenHi,Y`, `$1FFF,X`) | F-317 |
| `pm/tables.hpp` | the ROM tables as program addresses and typed accessors; the core reads the bytes from the user's ROM through `Tables::at` (ADR-0006 decision 6); the repository holds addresses only | F-318 |
| `pm/common/decode.hpp` | the two stream decoders of the start-up, reading the streams from the ROM | F-319 |

**Checks of the data layer** (`test_images`, `test_tables`):
- The score of player 1 read through the view is a multiple of ten in all 17 game images; the pellets of the maze master lie on the tiles whose pixel positions are those of the eating rule; the dots cleared in the working screen plus the pellets cleared equal `dots_eaten` in all 17 images (F-317).
- Each address in `tables.hpp` is the start of a table of the analysis database (`analysis/db/tables.csv`, dumped into `tables.txt`) and the accessors read the same bytes: 11 tables (F-318).
- The C++ decoders reproduce the three streams and the 32 raw bytes exactly: maze 920 bytes at `$0800`, font B 808 at `$3000`, font A 160 at `$1808` and 32 at `$18A8`, in all 34 recorded images taken after start-up; an output buffer that is too small is reported (F-319).

## 2. Low-level operations (Stage 76)
Seven routines are translated into `pm::common` (`pm/common/lowlevel.hpp`), each reproducing the ROM routine's registers **and every write to RAM, scratch variables included**:

| Function | ROM | What it does |
|---|---|---|
| `speed_accumulate`, `speed_step` | `$99E2`, `$99D6` | the speed accumulator: adds the table value, on a carry the accumulator becomes the table value; returns Y and N (a negative speed with a carry returns N set and Y = the magnitude, a quirk kept) |
| `step_object` | `$98E3` | one step; vertical every call, horizontal every second call; ghosts stand still while `ghost_freeze` is set, the player does not |
| `junction_directions` | `$93CF` | the open directions from the 10 x 10 junction grid; ghosts in mode 2 are restricted by the bit 7 of the cell |
| `steer_ghost` | `$97B4` | the ghost's direction at a junction: wishes for the vertical and horizontal side of the target (opposite sides when frightened), larger distance first (horizontal on a tie), no turning back, else the first open turn up, down, left, right |
| `update_ghost_stage` | `$9921` | speed stage 2, 3 or 4 from the dots eaten and the level (capped at 14) |
| `add_score` | `$935C` | decimal addition of six digits into the score line with leading zeros blanked, clears `score_add`, awards the extra life when the ten-thousands digit becomes non-zero (returns true where the ROM jumps to `$8D36`, not yet translated) |

**The oracle method.** `tools/oracle_vectors.py` runs each ROM routine in `tools/sim6502.py` on 600 random inputs (4,200 vectors; the generators favour the interesting cases: table values, grid positions, thresholds, ties, near-10,000 scores) and writes, per vector: the registers in, the RAM bytes poked, the registers out and every byte the routine wrote. `test_lowlevel` builds a RAM image from zeros plus the pokes, calls the translation, and requires the named registers and **the whole 16 KB image** (pokes overlaid with the routine's writes) to be equal. The vectors are derived from the ROM and stay local; the generator is committed and deterministic (the same seed gives the same file, hash-checked). This is the method for all function translations from Stage 77 on.

**Result:** all 4,200 vectors equal, registers and RAM (F-320). Findings from the translation itself (F-321):
- `AddScore` blanks a zero digit only when it is the leftmost digit (always) or the digit to its left is blank and nothing carries; its units digit of a zero score is therefore blank too (the player 2 score of a game that has not scored is six blanks in the recorded images). Digits are decimal 0-9; the vectors keep them valid, so the 6502's behaviour with invalid decimal digits is not covered.
- Every restricted cell of the junction grid is `$8D`, so for a ghost in mode 2 the mask is `$0C`; a mutation that changed the mask constant from `$0E` to `$0C` is therefore **equivalent** and not detectable, a useful reminder when reading the table (the mutation test uses the mode condition instead).
- `SteerGhost` and `JunctionDirections` use `decode_temp` (`$32`) as a parameter and result; `SteerGhost` also writes the two wish arrays and the scratch byte `$E4`: a caller that depends on them (the port's later `move_ghost`) must go through the same variables.

## 3. Mutation tests of the translations
`python -I tools/build_port.py --mutations` compiles a mutated copy of the core with one test and runs it. The eight source mutations (the carry test of the speed accumulator, the direction of a left step, the junction restriction, the tie rule of the steering, a stage threshold, the leading-zero rule of the score, the repeat count of decoder B, one table address) are each caught by the test that should catch them (F-322).

## 4. Limits
- The vectors are random states, not live game states; the live-game equality of the same rules was shown for the Python models in Step 34. A frame-level check comes with Stage 80.
- Seven of the 107 routines are translated; the tail of `AddScore` (`$8D36`, the extra-life sound and timer) is not.
- Decimal arithmetic is tested with valid digits only; the vectors use `RoundParams` indexes 0 to 6 and the objects 0 to 4 (0 to 3 for ghosts), the ranges the program uses.
