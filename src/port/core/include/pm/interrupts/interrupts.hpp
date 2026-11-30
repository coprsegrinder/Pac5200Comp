#pragma once
// Module `interrupts` (proposal of Step 37, docs/architecture.md section 3): the game's vertical-blank, keyboard and
// display-list handlers (roots $85D1, $85E5, $854F, $85A2, $751C). A module may include only itself and modules below
// it in the order of tools/architecture.py (checked by tools/check_layers.py). The firmware's own part of each
// interrupt (saving registers, the shadow registers, calling these) belongs to the frame driver (Stage 80).
#include <cstdint>

#include "pm/core.hpp"
#include "pm/ram.hpp"
#include "pm/tables.hpp"

namespace pm::interrupts {

// `$85D1` the deferred vertical-blank handler: clears `DliStep` (`$20`) and `FrameWait` (`$4A`), selects the firmware
// font (CHBASE `$F8`) and counts frames in `VblCount` (`$4B`, saturating at `$80`).
void vertical_blank(Ram &ram, Output &out);

// What a key event asks of the frame driver.
enum class KeyAction : std::uint8_t {
    kNone,
    kStartGame, // the START key (`$0C`): the ROM sets the title state to 0, enables interrupts and jumps to `$8497`
    kReset,     // the RESET key (`$0E`): the ROM jumps to `$8391`, the start-up
};

// `$85E5` the keyboard handler: `key` is the key code (`$00-$0F`). A key counts only when 10 frames have passed since
// the previous one (`VblCount`); `*` (`$0A`) and `#` (`$0B`) change the player count and the level on the title
// screens, PAUSE (`$0D`) toggles the pause in play.
KeyAction key_event(Ram &ram, std::uint8_t key);

// `$854F` the display-list interrupt of the game screen: by `DliStep` the font `$30` with the colours of `$7E` and
// `DliColour2`, then `DliColour1`, then `$55/$56`, then the player colours cleared; each call writes after WSYNC.
void dli_game(Ram &ram, Output &out);

// `$85A2` the display-list interrupt of the title screens: font `$18` with the colours, later calls take the font from
// the table of five.
void dli_title(Ram &ram, const Tables &t, Output &out);

// `$751C` the display-list interrupt of the intermission: font `$7C`, the player colours and the four playfield colours
// of the scene (`$04C0`).
void dli_intermission(Ram &ram, const Tables &t, Output &out);

} // namespace pm::interrupts
