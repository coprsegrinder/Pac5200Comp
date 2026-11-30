#pragma once
// Module `sound` (proposal of Step 37, docs/architecture.md section 3): Sound effects and the intermission music
// sequencer (roots $73E3, $8BB9, $8BEC, $8C28, $8F5F, $90C8). A module may include only itself and modules below it in
// the order of tools/architecture.py (checked by tools/check_layers.py). Step 42 translates the four effect routines
// that need no other module; they write the POKEY registers through the frame's register log (`write_register`), and
// the oracle tests compare that log with the ROM's writes (address and value, in order) as well as the RAM image.
#include "pm/core.hpp"
#include "pm/ram.hpp"
#include "pm/tables.hpp"

namespace pm::sound {

// `$8FEA` the power-pellet sound: a siren whose frequency `var_00bf` sweeps between `$40` and `$90` in steps of `$10`
// while its volume `var_00c1` counts down from 4 to 3, writing AUDF2 and AUDC2.
void power_pellet_sound(Ram &ram, Output &out);

// `$903F` the sound of the returning ghost eyes: AUDF2 counts from `$0D` to `$17` and starts again, AUDC2 = `$A4`.
void eyes_sound(Ram &ram, Output &out);

// `$90C8` the eating sound: while `var_00d2` is set, the next of seven frequencies of the falling or rising sweep
// (alternating, `var_00d4`) to AUDF1 and AUDC1 = `$A4`; after the seventh AUDC1 = 0 and the sound ends.
void eating_sound(Ram &ram, const Tables &t, Output &out);

// `$90F2` SilenceSound: zero to AUDF1..AUDC4 (eight registers, from AUDC4 down).
void silence_sound(Output &out);

// `$8BB9` the extra-life jingle: while `var_00e8` counts down from `$79`, 11 volumes in turn to AUDC4 (AUDF4 = `$18`);
// at 1 everything is silenced.
void extra_life_jingle(Ram &ram, const Tables &t, Output &out);

// `$8BEC` the bonus sound: `var_00d5` steps through the phases of a rising then falling tone (`var_00d6` is the
// frequency), written to AUDF1 and AUDC1.
void bonus_sound(Ram &ram, Output &out);

// `$905C` the ghost-eaten sound: a falling sweep on AUDF1, AUDF3, AUDF4 while `var_00c4`/`var_00c5` count; at the end
// it silences everything, clears the score sprite (16 bytes at the pointer `$42/$43`), restores the colours and the
// priority, and ends the pause (`var_00c3`).
void ghost_eaten_sound(Ram &ram, Output &out);

// `$94B0` the siren of the ordinary game: a tone AUDF2 that sweeps between `$28` and `$40` by `var_007a` per pass
// (up to `$40`, then down to below `$28`), AUDC2 = `$A3`; it also clears `var_00c2`, the power-pellet siren's start
// flag.
void siren_sound(Ram &ram, Output &out);

// `$73E3` SoundSequencerStep: counts calls in `pass_counter`; from the fifth call on writes the next 4-byte record of
// the sound sequence (AUDF1, AUDC1, AUDF2, AUDC2) from `var_231E`'s index and restarts the count.
void sound_sequencer_step(Ram &ram, const Tables &t, Output &out);

} // namespace pm::sound
