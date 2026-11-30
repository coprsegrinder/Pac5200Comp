# Ghost movement and target routines of the port (Stage 77, first part)

Tools: `tools/oracle_vectors.py` (four new generators, 2,400 vectors), `tests/oracle.hpp` (the vector loop), `tests/test_ghosts.cpp`, `tools/build_port.py --mutations` (eight new faults). Findings F-324 to F-327, tests T-260 to T-265. Builds on `docs/data-and-lowlevel.md`.

## 1. What was translated (module `ghosts`)
| Function | ROM | What it does |
|---|---|---|
| `move_ghost` | `$9972` | for a ghost in mode `$02` or `$82`: speed index 0 in the tunnel (row `$74`, X below `$52` or from `$A7`), 1 when frightened, else the ghost stage; then one `speed_step`; a skip returns; else per step: steer at a junction, step |
| `move_ghost_to_target` | `$99B1` | at speed index 8, steps (steer at junctions) until the ghost stands on its target; the position is tested before every round, vertical first |
| `update_phase` | `$985B` | 60 passes make a second; at the table's seconds for the level class the phase flag becomes 0 (three groups) or 1 (four groups), and at each chase start the ghosts in mode `$02` reverse |
| `update_ghost_targets` | `$9A06` | every second pass, for ghost (`pass_counter` / 2) mod 4: mode `$82` aims at the player; mode `$02` in scatter aims at the ghost's corner; in chase: ghost 0 the player, ghost 1 24 pixels ahead of the player, ghost 2 the reflection of its position over the player (clamped), ghost 3 the player when `$50` or more away on either axis else a "random" position |

All four call only routines translated in Step 39 (`speed_step`, `speed_accumulate`, `junction_directions`, `steer_ghost`, `step_object`). The RANDOM value is a parameter: the platform layer supplies it (ADR-0006). The new table addresses (phase seconds, reverse direction, corners, the random-Y bytes) are in `pm/tables.hpp`; the first three are checked against the analysis database (`test_tables`).

## 2. How it is checked
The oracle method of Step 39, unchanged: the ROM routine runs in the simulator on 600 random inputs per routine (the generators favour grid positions, the tunnel edges, tie and limit distances, the second just before a schedule second); the translation must give the same whole 16 KB RAM image. `update_ghost_targets` gets the RANDOM value as register A of the vector and as the simulator's hardware value. All 2,400 vectors are equal; the 4,200 of Step 39 are unchanged (same hash).

**What the oracle found (F-326):** the "random" Y of the fourth ghost reads a table at `Start` = `$8386` (the bytes of the start-up code, not `$6000` as first assumed): 17 of 600 vectors differed until the address was corrected. A mutation that changes the distance limit `$50` to `$4F` escaped the first vectors; vectors at the limit were added and the mutation is now detected. 16 of 16 source mutations are detected.

## 3. Limits
- Random states, not live game states; `$99B1` is not executed in any recorded scenario (F-248), so the live-game equality of it is not shown at all.
- `EatDot` (`$9224`) is not translated: with a score that reaches 10,000 `AddScore` continues at `$8D36` (the extra-life sound and timer), which belongs to the bonus and sound code and has to be translated first. `MovePlayer` (`$7000`, 419 bytes) is the next largest routine whose callees are all translated.
- 96 of the 107 routines remain.
