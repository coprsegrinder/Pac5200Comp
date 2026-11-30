#pragma once
// Module `player` (proposal of Step 37, docs/architecture.md section 3): Stick decode, player movement, eating and the
// player image (roots $7000, $9224, $917C, $8D75). A module may include only itself and modules below it in the order
// of tools/architecture.py (checked by tools/check_layers.py). Step 41 (Stage 77) translates the movement and the
// eating; each is checked against the ROM on random inputs (tests/test_player.cpp with the vectors of
// tools/oracle_vectors.py), the whole RAM image.
#include "pm/core.hpp"
#include "pm/ram.hpp"
#include "pm/tables.hpp"

namespace pm::player {

// `$9224` EatDot: when the player stands in the middle of a tile (X mod 4 = 2, Y mod 8 = 4) eats the dot (cell 1) or
// the power pellet (one of the four pellet positions whose bit is still set in `pellet_mask`): clears the cell, adds
// the score (1 for a dot, 5 for a pellet), counts the dot, sets `board_cleared` at the 244th and, for a pellet,
// starts the frightened time and frightens the ghosts.
void eat_dot(Ram &ram, const Tables &t);

// `$7000` MovePlayer: decodes the two pots of the current player (`$11-$18`) into `stick_flags`, chooses the
// requested direction (`requested_dir`, `prev_request`), and takes the player's steps of this pass: turns at
// junctions, steps, eats.
void move_player(Ram &ram, const Tables &t);

// `$917C` DrawPlayer: chooses the player's mouth image (closed, or the animation of 3 frames while he moves) for his
// direction, copies it through the buffer at `$0400` into the player/missile memory (page `$23`, row Y), positions the
// four missiles that make the player's collision sensor (HPOSM3..0 = X, X+2, X+4, X+6) and clears the edges.
void draw_player(Ram &ram, const Tables &t, Output &out);

} // namespace pm::player
