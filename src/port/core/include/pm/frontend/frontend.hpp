#pragma once
// Module `frontend` (proposal of Step 37, docs/architecture.md section 3): the title and menu screens (roots $8719,
// $8665, $8696, $86B2, $9786). A module may include only itself and modules below it in the order of
// tools/architecture.py (checked by tools/check_layers.py).
#include "pm/core.hpp"
#include "pm/ram.hpp"
#include "pm/tables.hpp"

namespace pm::frontend {

// `$8665`: the title display list (`$9EDF`, the title display-list interrupt), the sprites and the sound registers
// cleared, the four title colours into `COLOR0-3`.
void title_setup(Ram &ram, const Tables &t, Output &out);

// `$8696`, `$86B2`: the score line of a one-player or a two-player game: the scores cleared, the label of the current
// players shown and the "00" of the score digits.
void clear_scores_one_player(Ram &ram);
void clear_scores_two_players(Ram &ram);

// `$8719` TitleStep: one pass while the title state is not 0: 1 and 3 build the screen (3 after a wait counter `$26`),
// 2 and 4 draw the menu text from the ROM's strings, the player count and the game level, and the credit screen
// sequence (`easter_egg`).
void title_step(Ram &ram, const Tables &t, Output &out);

// `$9786`: the credit screen: after the key sequence of the table the two lines of credit replace the start text.
void easter_egg(Ram &ram, const Tables &t);

} // namespace pm::frontend
