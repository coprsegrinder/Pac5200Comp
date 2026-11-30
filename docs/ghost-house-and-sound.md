# Ghost house, eyes, bonus and sound effects of the port (Stage 77, third part)

Tools: `tools/oracle_vectors.py` (twelve new generators, 7,200 vectors; an optional eighth field with the ROM's register writes), `tests/oracle.hpp` (compares the register log), `tests/test_ghosts.cpp`, `tools/build_port.py --mutations` (sixteen new faults). Findings F-334 to F-338, tests T-272 to T-277. Builds on `docs/player-routines.md`.

## 1. What was translated
| Function | Module | ROM | What it does |
|---|---|---|---|
| `house_exit`, `house_exit_right`, `house_exit_left` | `ghosts` | `$9633`, `$9667`, `$9671` | a ghost leaves the house: up to the door row `$64`, there into the maze (mode `$02`, left, or right when frightened); ghosts 2 and 3 first walk to the door column `$7C` |
| `eyes_return` | `ghosts` | `$967B` | eaten ghosts (the eyes) go to row `$74`, ghost 2 to X `$70`, ghost 3 to `$88`; where they arrive the mode loses its high nibble and the colour is restored |
| `release_ghosts` | `ghosts` | `$96AB` | ghosts 1-3 in the house count down their wait, bouncing between rows `$70` and `$78`, then leave |
| `update_ghost_states` | `ghosts` | `$95A8` | sends the eyes to the door (mode `$44` on arrival), plays the eyes sound, moves house and eyes ghosts |
| `blink_pellets` | `ghosts` | `$94F7` | draws the pellets still in the mask on pass 0 of 16, clears the four spots on pass 8 |
| `update_bonus` | `ghosts` | `$9538` | the bonus symbol after 80 and 160 dots eaten, for 640 passes; the caught-bonus score display |
| `power_pellet_sound`, `eyes_sound`, `eating_sound`, `silence_sound` | `sound` | `$8FEA`, `$903F`, `$90C8`, `$90F2` | the POKEY effects that need no other module (F-336) |

**The register log.** The sound routines write POKEY registers. The core does not touch hardware: `write_register` (in `pm/core.hpp`, with the addresses in `pm/hardware.hpp`) appends (address, value, scan line) to the frame's `Output`, the contract already fixed in ADR-0006 and Stage 67; no new decision was needed (F-335). The scan line is stamped from `Output::scan_line`, which the frame driver will set (Stage 80).

## 2. How it is checked
The oracle method of Step 39. New: a vector may carry the ROM's hardware writes as an eighth field; `tests/oracle.hpp` requires the core's log to equal them in address, value and order. 333 of 600 `update_ghost_states` vectors write the sound registers; all 600 vectors of each sound routine except the eating sound (499) write. All 7,200 vectors are equal; one edge case was found by the oracle (a siren value of `$F0` wraps to 0 and the ROM then subtracts, F-336). 43 of 43 source mutations are detected.

## 3. Limits
- Random states only. The ghost-house vectors set the positions and modes to the values the rules test (door, rows `$70`, `$74`, `$78`, columns `$70`, `$7C`, `$88`) with some random ones.
- `$96FC` (draws the four ghost images into the player/missile memory and writes HPOSP0) and `$905C` (the ghost-eaten sound, which also clears player/missile memory through a pointer) are not translated; they need the player/missile memory model of the platform layer.
- The routines that read the collision registers (the `$87D3` family) are not translated; the interface decision for M1PL, M2PL and M2PF stays open.
- 79 of the 107 routines remain.
