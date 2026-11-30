#pragma once
// Module `session` (proposal of Step 37, docs/architecture.md section 3): New game, round set-up, board change and high
// score (roots $8DBB, $8E07, $8E18, $8E34, $8A33, $8B23, $8B45, $8D2C). A module may include only itself and modules
// below it in the order of tools/architecture.py (checked by tools/check_layers.py). Step 43 translates the small
// routines of the game step: high score, tunnel wrap of the sprites, score cells and the player labels.
#include "pm/core.hpp"
#include <cstdint>

#include "pm/ram.hpp"
#include "pm/tables.hpp"

namespace pm::session {

// `$8B23` UpdateHighScore: compares the six score digits at `score_line[x ...]` with the high score at
// `score_line[0x39 ...]` and copies them when larger (`x` is the score's offset, `$2A` or `$47` plus nothing: the
// ROM passes the register X). Returns the X the ROM leaves: `x` plus the digits it went through.
std::uint8_t update_high_score(Ram &ram, unsigned x);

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

// `$8E34` InitPlayerBoard: the board counters of `player` (pellet mask `$0F`, bonus count 0, dots eaten 0) and a
// silence.
void init_player_board(Ram &ram, Output &out, unsigned player);

// `$8E44`: loads the three house waits of ghosts 1-3 (`$A9-$AB`) from the table at index `y` (at most 3); returns the
// last value loaded (the ROM leaves it in A).
std::uint8_t load_house_waits(Ram &ram, const Tables &t, unsigned y);

// `$8E07` NewGameSetup: three lives and the chosen level for both players, then `board_setup`.
void new_game_setup(Ram &ram, const Tables &t, Output &out);

// `$8E18` BoardSetup: the maze master to the screen, the lives, the house waits for the level, the board counters.
void board_setup(Ram &ram, const Tables &t, Output &out);

// `$98CD`: the level class (0-3) of the current player's level: 0 for level 0, 1 below 4, 2 below 21, else 3.
void set_level_class(Ram &ram);

// `$8DBB` RoundSetup: clears the sprite memory and `$5E-$FF`, the colours, the level class, the round parameters from
// the table by class, ghost 0 in mode 2, the 20 round variables, the house waits; clears the collisions (HITCLR).
void round_setup(Ram &ram, const Tables &t, Output &out);

// `$8CB1`: the level marks at the bottom right: the ten cells of the level counter and the bonus symbols of the last
// levels (up to 7).
void draw_level_marks(Ram &ram, const Tables &t);

// `$8D2C`: draws the player and the ghosts at their start positions and takes one life off the display.
void show_start_sprites(Ram &ram, const Tables &t, Output &out);

// `$8A33`: resumes play after a death or a change of player: the player-switch states `var_002b` (1: show player 1's
// saved screen, 2: player 2's, 3: wait), the two-player rules about who plays next, the round start or the game over
// message.
void resume_game(Ram &ram, const Tables &t, Output &out);

} // namespace pm::session
