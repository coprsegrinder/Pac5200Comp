#pragma once
// The part of ANTIC both the collision model and the video model need: the display list walk (Stage 78): for every
// display scan line (8-247) what the playfield shows there. Modes the game uses: 2 and 4 (maze, score line), 6 and 7
// (title screens); every other instruction only advances the scan line by its height.
#include <cstdint>

#include "pm/ram.hpp"
#include "pm/tables.hpp"

namespace pm::hw {

constexpr unsigned kFirstDisplayLine = 8;
constexpr unsigned kEndDisplayLine = 248;

struct LineInfo {
    std::uint8_t mode = 0;         // ANTIC mode of the line's instruction (0: blank or none)
    std::uint16_t row_address = 0; // the screen memory of the text row the line belongs to
    std::uint8_t glyph_line = 0;   // the line within the row (0 to the mode's height - 1)
    bool dli =
        false; // the last scan line of an instruction with the interrupt bit: the display-list interrupt starts here
    bool hscroll = false; // the instruction has the horizontal fine scrolling bit
};

// A byte of the 16-bit address space as the game sees it: RAM below `$4000`, the cartridge `$4000-$BFFF`, and, when
// given, the firmware ROM `$F800-$FFFF` (the console's character set `$F800` lives there). Other addresses read as 0.
struct Memory {
    const Ram *ram;
    const Tables *tables;
    const std::uint8_t *firmware = nullptr; // 2,048 bytes for `$F800-$FFFF`, or null
    std::uint8_t at(std::uint16_t address) const;
};

// `list` is the address of the display list (the hardware register DLIST); `width` the playfield width (DMACTL bits
// 1-0: 1 narrow, 2 normal, 3 wide): the rows of the lines with fine scrolling are fetched one width wider, so the
// screen memory advances by more.
void walk_display_list(const Memory &memory, std::uint16_t list, LineInfo (&lines)[kEndDisplayLine],
                       unsigned width = 2);

// Scan lines and bytes per row of a mode.
unsigned mode_height(unsigned mode);
unsigned mode_row_bytes(unsigned mode);

} // namespace pm::hw
