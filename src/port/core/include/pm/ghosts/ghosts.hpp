#pragma once
// Module `ghosts` (proposal of Step 37, docs/architecture.md section 3): Ghost steering, schedule, speeds, images and
// collisions (roots $9972, $985B, $9921, $9A06, $96AB, $96FC, $9538, $95A8, $94F7). A module may include only itself
// and modules below it in the order of tools/architecture.py (checked by tools/check_layers.py). Step 40 (Stage 77)
// translates the movement and target routines; each is checked against the ROM on random inputs
// (tests/test_ghosts.cpp with the vectors of tools/oracle_vectors.py), registers and the whole RAM image.
#include <cstdint>

#include "pm/core.hpp"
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

// `$9633` HouseExit: a ghost in the house. At row `$64` (the door) it enters the maze: mode `$02` keeping bit 7,
// direction left (right when frightened); else it moves up (direction 1). `$9667` and `$9671` first walk the ghost
// sideways to the door column `$7C` (ghost 2 right, ghost 3 left). A ghost with the "eyes" bit 6 set is moved to its
// target, else stepped.
void house_exit(Ram &ram, const Tables &t, unsigned object);
void house_exit_right(Ram &ram, const Tables &t, unsigned object);
void house_exit_left(Ram &ram, const Tables &t, unsigned object);

// `$967B`: a ghost with the "eyes" bit 6 returns to its house: to row `$74`, then ghost 2 to X `$70`, ghost 3 to `$88`,
// the others stay; where it arrives its mode loses the high nibble and its colour is restored (`$965B`).
void eyes_return(Ram &ram, const Tables &t, unsigned object);

// `$96AB`: ghosts 1-3 in mode 0 (or `$80`) in the house: those with a wait counter (`$A8 + n`) count it down and
// bounce up and down (`$96DC`: two steps, turning at rows `$70` and `$78`), the others leave.
void release_ghosts(Ram &ram, const Tables &t);

// `$95A8`: the ghost states of a pass: sends the eyes (mode bit 6, not the one just eaten) to the house door at
// (`$7C`, `$64`) where the mode becomes `$44`, plays the eyes sound while any is on the way and no other sound claims
// the channel (`var_00c3`), and moves the ghosts whose mode bit 2 is set: eyes home, others out of the house every
// fourth pass.
void update_ghost_states(Ram &ram, const Tables &t, Output &out);

// `$94F7`: the power pellets blink: on pass 0 of 16 the pellets still in `pellet_mask` are drawn (glyph 2), on pass 8
// all four spots are cleared.
void blink_pellets(Ram &ram);

// `$9538`: the bonus symbol: after 80 and 160 dots eaten it is shown (glyphs of the level) for 640 passes, then
// removed; `var_007f` counts a second display (the score of a caught bonus) and clears it.
void update_bonus(Ram &ram, const Tables &t);

// `$96FC` DrawGhosts: for each ghost the image of its direction (frightened or eyes images by mode; the body pattern
// flashes with `var_008d`), through the buffer at `$0400` into the player/missile memory (page `$24 + n`, row Y),
// HPOSP0+n = X, then the edges are cleared. A ghost without a direction is skipped.
void draw_ghosts(Ram &ram, const Tables &t, Output &out);

// `$8C28`: every 16th pass toggles `var_008d`, the flash phase of the frightened ghosts.
void toggle_ghost_flash(Ram &ram);

// `$9502`: draws the power pellets still in the current player's mask (glyph 2) at the four spots.
void draw_pellets(Ram &ram);

// `$8F5F`: the frightened time. While a power pellet is active (`var_00da` set) it plays the power-pellet siren (unless
// ghosts' eyes are about, `var_00d0`), counts `frightened_tick` and `frightened_time`, flashes the frightened ghosts
// (colours `$84` and `$0C` alternately) in the last phases, and at the end gives them back their colours and modes.
// Without a power pellet it plays the ordinary siren.
void update_frightened(Ram &ram, const Tables &t, Output &out);

} // namespace pm::ghosts
