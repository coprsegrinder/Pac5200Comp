#pragma once
// Module `boot` (proposal of Step 37, docs/architecture.md section 3): the start-up of the cartridge (roots $8386,
// $8391; decoder A at `$842A` and decoder B at `$86CC` are `common::decode_a` and `decode_b`). A module may include
// only itself and modules below it in the order of tools/architecture.py (checked by tools/check_layers.py).
#include "pm/core.hpp"
#include "pm/ram.hpp"
#include "pm/tables.hpp"

namespace pm::boot {

// `$8386` (`cold`) or `$8391` (the RESET key and the start of the program after the power on, `cold` false): clears the
// high score (cold only), points the display list at the blank list, installs the vertical-blank and keyboard handlers,
// sets the video, player/missile and keyboard registers and enables the interrupts, clears the score line (except the
// high score), the two RAM fonts and the zero page from `$20`, writes the high-score label, sets the title state to 1
// and unpacks the maze (decoder A to `$0800`), font B (to `$3000`) and font A (to `$1808`) with the 32 raw glyph bytes
// to
// `$18A8`. Where the ROM falls into `$8497` the function returns: the caller continues with `main_loop::start_game`.
//
// The real machine runs vertical blanks during the unpacking (the interrupts are enabled before it): the frame driver
// accounts for them (Stage 80); this function leaves `VblCount` and `FrameWait` as the ROM's own code does.
void boot(Ram &ram, const Tables &t, Output &out, bool cold);

} // namespace pm::boot
