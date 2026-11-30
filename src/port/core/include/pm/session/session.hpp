#pragma once
// Module `session` (proposal of Step 37, docs/architecture.md section 3): New game, round set-up, board change and high
// score (roots $8DBB, $8E07, $8E18, $8E34, $8A33, $8B23, $8B45, $8D2C). A module may include only itself and modules
// below it in the order of tools/architecture.py (checked by tools/check_layers.py). Step 43 translates the small
// routines of the game step: high score, tunnel wrap of the sprites, score cells and the player labels.
#include "pm/ram.hpp"

namespace pm::session {

// `$8B23` UpdateHighScore: compares the six score digits at `score_line[x ...]` with the high score at
// `score_line[0x39 ...]` and copies them when larger (`x` is the score's offset, `$2A` or `$47` plus nothing: the
// ROM passes the register X).
void update_high_score(Ram &ram, unsigned x);

// `$8B45`: every object in the tunnel row (Y `$74`) is clipped at the screen edge (`$8B54`: the sprite's 16 rows in the
// player/missile memory are masked, shifting out one bit per pixel past `$C0` or before `$39`) and wraps from X
// `$CA` to `$2A` going right, and from `$2A` to `$CA` going left.
void wrap_sprites_in_tunnel(Ram &ram);

// `$8D6A`: clears the 14 cells of the bonus score display (`screen_buf[0x1ED...]`).
void clear_bonus_cells(Ram &ram);

// `$8D75`: every 16th pass toggles `var_00d8` and shows or hides the label of the current player ("1UP" or "2UP") in
// the score line; `$8D93` and `$8DAB` show the labels of player 2 and player 1.
void blink_player_label(Ram &ram);
void show_player2_label(Ram &ram);
void show_player1_label(Ram &ram);

} // namespace pm::session
