#pragma once
// Module `ghosts` (proposal of Step 37, docs/architecture.md section 3): Ghost steering, schedule, speeds, images and
// collisions (roots $9972, $985B, $9921, $9A06, $96AB, $96FC, $9538, $95A8, $94F7). A module may include only itself
// and modules below it in the order of tools/architecture.py (checked by tools/check_layers.py). Step 40 (Stage 77)
// translates the movement and target routines; each is checked against the ROM on random inputs
// (tests/test_ghosts.cpp with the vectors of tools/oracle_vectors.py), registers and the whole RAM image.
#include <cstdint>

#include "pm/ram.hpp"
#include "pm/tables.hpp"

namespace pm::ghosts {

// `$9972` MoveGhost: moves ghost `object` for this pass when it is in mode `$02` or `$82` (in the maze, ordinary or
// frightened). Speed index: 0 in the tunnel (row `$74`, X outside `$52-$A6`), 1 when frightened, else the ghost stage.
// Per step: steer at a junction, then one step.
void move_ghost(Ram &ram, const Tables &t, unsigned object);

// `$99B1`: steps the ghost at speed index 8 until it stands on its target position. Called from the ghost-state code
// at `$95E6` and `$9658`.
void move_ghost_to_target(Ram &ram, const Tables &t, unsigned object);

// `$985B` UpdatePhase: the scatter/chase schedule. Counts 60 passes to a second, sets `phase_flag` at the table's
// seconds for the level class, and reverses the ghosts in mode `$02` at each chase start.
void update_phase(Ram &ram, const Tables &t);

// `$9A06` UpdateGhostTargets: on every second pass (`pass_counter` even) sets the target of ghost
// (`pass_counter` / 2) mod 4. `random` is the RANDOM register value the ROM reads at `$9A47`.
void update_ghost_targets(Ram &ram, const Tables &t, std::uint8_t random);

} // namespace pm::ghosts
