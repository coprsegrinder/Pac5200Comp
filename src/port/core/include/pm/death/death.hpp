#pragma once
// Module `death` (proposal of Step 37, docs/architecture.md section 3): The death sequence of the player. A module may
// include only itself and modules below it in the order of tools/architecture.py (checked by tools/check_layers.py).
// Step 44 translates the animation step and the dying sprite.
#include "pm/core.hpp"
#include "pm/ram.hpp"
#include "pm/tables.hpp"

namespace pm::death {

// `$8E56` DeathAnimationStep: one step of the death sequence by `death_phase`: 1 waits `death_delay` passes (the ghosts
// still flash), 2 hides the four ghosts and starts the sound, 3-5 step AUDF1/AUDC1 up and down three times, 6 waits
// `var_00cf` passes and then raises `var_002c`.
void death_animation_step(Ram &ram, Output &out);

// `$8F06` DrawDeath: the dying player's sprite: while `var_00c8` is set the image of frame `var_00c9` (0 the whole
// image, 1-14 one pixel row at a time, 15 the last image, then the sprite is cleared), `var_00ca` counting the passes
// of a frame.
void draw_death(Ram &ram, const Tables &t);

} // namespace pm::death
