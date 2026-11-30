# Hardware subsystems of the port: collisions and RANDOM (Stage 78, first part)

Tools: `tools/capture_hw.py` (records Altirra's reads), `tests/test_hw.cpp`, `tools/build_port.py --mutations` (14 new faults). Library `src/port/hw` (`pm_hw`). Findings F-370 to F-375, tests T-315 to T-320. Builds on `docs/architecture.md` (risks 1 and 2) and `docs/game-step.md`.

## 1. What is built
The core reads four hardware registers: M1PL, M2PL and M2PF (collisions) and RANDOM (F-269). The platform layer supplies them (ADR-0006). `pm::hw::Hardware` does this from the core's own outputs:
- `Hardware::reads()` gives the `HardwareReads` for the next pass;
- `Hardware::end_pass(out, ram, tables)` takes the pass's register log and the RAM it left: the writes are applied in order (HPOSP0-3, HPOSM0-3, HITCLR, PMBASE), then the frame is shown to the collision model, and the frame counter advances.

| Class | What it models | Evidence |
|---|---|---|
| `Gtia` | for every display scan line (8-247): the pixels of missiles 1 and 2 and the four players from the player/missile memory and the HPOS registers; the playfield from the display list `SDLST` points at (a small ANTIC walk: blank lines, jumps, LMS, the heights of the modes) and the character set at CHBASE `$30`; ORs the overlaps into M1PL, M2PL, M2PF; HITCLR clears | F-370 to F-372 |
| `Pokey` | the 17-bit counter (feedback bits 0 and 5, shift right, one step per cycle), RANDOM = bits 9-16; `random_for_frame` advances it by frames of 29,868 cycles and the modelled read cycle | F-373 |

## 2. How it was checked
`tools/capture_hw.py` runs Altirra (the 5200 firmware, the cartridge) with START at frame 700 and no pot input and, at every vertical blank, dumps the player/missile memory, the screen and the HPOS values, and logs the collision registers the next pass read (`db($C009)` and the others, at `$88A1`) with `@frame`, `@vpos` and `@hpos`. The collision model reproduces all 1,198 recorded passes, among them 12 with a ghost touching Pac-Man and 8 with a playfield collision. A second run samples RANDOM at every vertical blank for 3,000 frames: the counter reproduces all 2,938 values from one phase. Pixel values, HITCLR and the clocks of a missile that the traces do not exercise are covered by synthetic tests (F-374).

## 3. The user decision: RANDOM (F-373)
RANDOM cannot be bit-exact with a real console from the translated core, because the cycle of the game's read depends on the 6502 cycles of every routine before it. You chose the exact generator with a modelled read cycle (a fixed cycle of the frame, measured in the trace), over a cycle-exact counter (a cycle count for every path of 79 routines) and over injected values. Tests that replay a trace inject the recorded values.

## 4. Limits
- No trace shows M2PF bit 1 (the bonus symbol) or PF3: the attempt to move Pac-Man over the bonus by poking disturbed the game (F-375); the rules are checked by synthetic tests and by the font analysis only.
- A slow pass updates the sprites while the first rows are displayed (F-371); the model shows the new state for the whole frame.
- RANDOM's 9-bit mode (AUDCTL bit 7, set by the ghost-eaten sound) and the counter's start phase on the console are not modelled.
- The title and the intermission displays are not checked (no sprites collide there).
