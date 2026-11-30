#pragma once
// Module `intermission` (proposal of Step 37, docs/architecture.md section 3): The intermission movie between boards
// (roots $7200, $73E3, $7411, $741D, $744B, $746A, $7470, $74F7). A module may include only itself and modules below it
// in the order of tools/architecture.py (checked by tools/check_layers.py).
//
// The ROM routine `$7200` IntermissionSetup is not a step but the whole movie: it waits for the vertical blank
// (`FrameWait`) at four places inside one call. ADR-0009 (user decision): the core runs it as resumable frame steps;
// `intermission_step` runs the routine up to its next wait point and returns, the position being kept in `Resume`
// (outside the 16 KB RAM image). The platform layer calls it once per frame until it returns `kDone`, with the
// vertical-blank handler of the game in between (which clears `FrameWait`).
#include <cstdint>

#include "pm/core.hpp"
#include "pm/ram.hpp"
#include "pm/tables.hpp"

namespace pm::intermission {

// Where a running intermission continues. `point` 0: not running (the next call starts at `$7200`).
struct Resume {
    std::uint8_t point = 0; // 1: after the wait at `$7228`, 2: `$72A9`, 3: `$73A6`, 4: `$73B4`
};

enum class Status : std::uint8_t {
    kWaiting, // a wait point was reached: call again after the next vertical blank
    kDone,    // the routine returned (`rts`)
};

// Runs `IntermissionSetup` from its start or from `resume` to the next wait point or the end.
//
// The levels 1, 4, 8, 12 and 16 show a movie (scene 0 after level 1, 2 after level 4, 4 after levels 8, 12 and 16:
// a scene is a pair of scenes; the second of the pair has the odd number); any other level goes straight to the
// round set-up and the playfield display list. In both cases the routine ends with `RoundSetup` and the display list
// of the playfield.
Status intermission_step(Ram &ram, const Tables &t, Resume &resume, Output &out);

} // namespace pm::intermission
