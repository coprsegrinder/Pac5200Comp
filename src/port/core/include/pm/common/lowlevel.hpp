#pragma once
// Module `common`, low-level operations (Stage 76): the small routines every game module uses, translated from the ROM
// and checked against it on random inputs (tests/test_lowlevel.cpp with the vectors of tools/oracle_vectors.py). Each
// function reproduces the routine's writes to RAM, including scratch variables, because the tests compare the whole RAM
// image.
#include <cstdint>

#include "pm/core.hpp"
#include "pm/ram.hpp"
#include "pm/tables.hpp"

namespace pm::common {

// What the routines at `$99D6` and `$99E2` return: Y and the N flag. N set means "skip this pass" (a negative speed
// with a carry); otherwise Y is the number of extra steps (0 or 1).
struct SpeedResult {
    std::uint8_t y;
    bool negative;
};

// `$99E2`: add the table value for `magnitude` to the object's accumulator; on a carry the accumulator becomes the
// table value, a positive speed gets one extra step, a negative speed none. `sign_byte` is `$E4` (bit 7 = negative
// speed).
SpeedResult speed_accumulate(Ram &ram, const Tables &t, unsigned object, std::uint8_t magnitude,
                             std::uint8_t sign_byte);

// `$99D6` SpeedStep: the speed value is `round_params[param_index]`.
SpeedResult speed_step(Ram &ram, const Tables &t, unsigned object, unsigned param_index);

// `$98E3` StepObject: one step in the object's direction; vertical every call, horizontal every second call; ghosts do
// not move while `ghost_freeze` is set.
void step_object(Ram &ram, unsigned object);

// `$93CF` JunctionDirections: the open directions at the object's position from the junction grid (0 off the grid);
// also stored in `decode_temp`. Ghosts in mode 2 are restricted by the grid's bit 7. Returns the mask.
std::uint8_t junction_directions(Ram &ram, const Tables &t, unsigned object);

// `$97B4` SteerGhost: chooses the ghost's new direction at a junction from the open directions in `decode_temp`;
// returns it.
std::uint8_t steer_ghost(Ram &ram, const Tables &t, unsigned object);

// `$9921` UpdateGhostStage: ghost speed stage 2, 3 or 4 from the dots eaten and the level.
void update_ghost_stage(Ram &ram, const Tables &t);

// `$935C` AddScore: adds the six digits of `score_add` to the current player's score line in decimal with leading zeros
// blanked, clears `score_add`, and awards the extra life when the score first reaches 10,000. Returns true when the
// extra life was awarded (the ROM then continues at `$8D36`: `draw_lives`, below).
bool add_score(Ram &ram);

// `$8D36` DrawLives: the life icons of the current player in the screen buffer: 3 lives show three icons (`$9B`, the
// glyph of `kGlyphLife`), 2 show two, 1 shows one, any other count shows none. Positions `$0F74`, `$0F76`, `$0F78`.
void draw_lives(Ram &ram);

// `$935C` AddScore as the game runs it: `add_score`, then `draw_lives` when the extra life was awarded (the ROM jumps
// to `$8D36`, which ends the routine).
void add_score_full(Ram &ram);

// `$920F` ClearSpriteEdges: after a sprite image has been copied to the player/missile memory at the pointer `OutPtr`
// (`$46/$47`), zeroes the two bytes above it (`+$10`, `+$11`) and the two below (`-1`, `-2`, the low pointer byte
// decremented within its page, and left decremented by two).
void clear_sprite_edges(Ram &ram);

// `$9218`: only the lower half of `clear_sprite_edges`: the two bytes below the pointer `OutPtr`.
void clear_below_sprite(Ram &ram);

// `$9122` CopyMasterToScreen, `$9140` SaveScreenToBackupA, `$915E` SaveScreenToBackupB: the 1 KB copies between the
// maze master (`$0800`), the screen buffer (`$0C00`) and the two backups (`$1000`, `$1400`). `restore_*` is the ROM's
// copy inline in `$8A33`.
void copy_master_to_screen(Ram &ram);
void save_screen_to_backup_a(Ram &ram);
void save_screen_to_backup_b(Ram &ram);
void restore_screen_from_backup_a(Ram &ram);
void restore_screen_from_backup_b(Ram &ram);

// `$90FD` ClearSpriteMemory: zero to the five player/missile pages `$2300-$27FF`.
void clear_sprite_memory(Ram &ram);

// `$9117`: the eight start colours (`palette`) into the colour shadows `$08-$0F`.
void copy_palette(Ram &ram, const Tables &t);

// `$8650` SetDisplayListBlank: the display-list registers (shadows and hardware) point at the blank list `$865F`.
void set_display_list_blank(Ram &ram, Output &out);

} // namespace pm::common
