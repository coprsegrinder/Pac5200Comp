# The intermission movie of the port (Stage 77, seventh part)

Tools: `tools/oracle_vectors.py` (a chain generator, 15 runs, 6,562 frames), `tests/test_intermission.cpp`, `tests/oracle.hpp` (chain vectors), `tools/build_port.py --mutations` (20 new faults). Findings F-355 to F-359, tests T-295 to T-300, decision ADR-0009. Builds on `docs/game-step.md`.

## 1. What was translated
`pm::intermission::intermission_step(ram, tables, resume, out)` runs the ROM routine `IntermissionSetup` (`$7200`) from its start or from `resume` to the next wait point and returns `kWaiting`, or `kDone` where the ROM returns. The caller keeps `Resume` (point 0 to 4) outside the RAM image (ADR-0009, F-357).

| Part | ROM | What it does |
|---|---|---|
| start | `$7200` | the scene by level (1 gives scene 0, 4 gives 2, 8, 12 and 16 give 4); any other level goes to the round set-up |
| set-up | `$722C`, `$7257` | the display list copied to RAM, the display-list interrupt, the scene record (22 bytes) into the work area `$2300` |
| frame | `$72AD` | one pass of the movie: the sound sequencer, the scroll, the animation of the two sprites, the end of a scene |
| end | `$73AA`, `$73B8` | `SetDisplayListBlank`, `RoundSetup`, then the playfield display list, the interrupt and NMI/IRQ enabled |
| sound | `$73E3` | the sound sequencer: every fifth call the next 4-byte record to AUDF1, AUDC1, AUDF2, AUDC2 (module `sound`) |
| helpers | `$7411`, `$741D`, `$744B`, `$746A`, `$7470`, `$74AD`, `$74F7` | scroll step, scroll, animation, row drawing, image drawing, player positions |
| display list | `$8650` | `set_display_list_blank` (module `common`) |

The movie keeps its variables in the page `$2300` (the sprite memory, which it does not use for sprites during the movie; `RoundSetup` clears it afterwards) and in `$04C0`/`$04C1` (F-356).

## 2. How it is checked
The oracle runs the ROM routine in the simulator to each of the four `FrameWait` polls (`stop_at`) and resumes it just after the poll with the RAM it had; each frame is one vector (the register-write log, the RAM writes and the wait head reached). The C++ test replays a chain: a chain's first vector has random start RAM (the board state, random bytes in the sprite memory and colours), each next vector continues from the ROM's own RAM so that an early difference cannot be hidden or cascade. 15 chains (the five movie levels twice and five levels with no movie) give 6,562 frames, all equal at the first run; 20 mutations are detected (124 of 124 in all).

## 3. Limits
- The ROM runs without the vertical-blank handler between frames in the oracle, and so does the C++; the effect of the real handler on the movie's RAM (it only clears `FrameWait` and updates registers from the shadows) is part of the frame driver and its test in Stage 80.
- The generator uses 15 chains; the routine's state at a wait point is determined by the chain, so random states at an arbitrary wait point are not tried.
- About 36 of the 107 routines remain: the main loop `$8497`, the interrupt handlers, the key handler, the boot and the front end.
