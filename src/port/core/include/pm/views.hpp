#pragma once
// Typed views over the RAM image (Stage 75): the data the game keeps as parallel arrays and screen-code digits, with
// the operations every module needs. No state of their own.
#include <cstdint>

#include "pm/ram.hpp"
#include "pm/types.hpp"

namespace pm {

// Dots eaten by a player: a 16-bit count in two parallel arrays (F-277).
inline std::uint16_t dots_eaten(const Ram &ram, unsigned player) {
    return static_cast<std::uint16_t>(ram.dots_eaten_lo[player] | ram.dots_eaten_hi[player] << 8);
}

// Number of power pellets still on the board for a player (bits 0-3 of the pellet mask, F-277).
inline unsigned pellets_left(const Ram &ram, unsigned player) {
    unsigned n = 0;
    for (unsigned bit = 0; bit < 4; ++bit) {
        n += (ram.pellet_mask[player] >> bit) & 1u;
    }
    return n;
}

// The score of a player from the screen-code digits of the score line; blank digits count as 0.
inline unsigned long score_value(const Ram &ram, unsigned player) {
    unsigned long v = 0;
    for (unsigned i = 0; i < kScoreDigits; ++i) {
        const std::uint8_t c = ram.score_line[kScoreLineOffset[player] + i];
        v = v * 10 + (c == 0 ? 0u : static_cast<unsigned>(c & 0x0Fu));
    }
    return v;
}

// A cell of the working maze screen (F-294).
inline std::uint8_t &maze_cell(Ram &ram, unsigned row, unsigned column) {
    return ram.screen_buf[row * kMazeColumns + column];
}
inline std::uint8_t maze_cell(const Ram &ram, unsigned row, unsigned column) {
    return ram.screen_buf[row * kMazeColumns + column];
}

// Pixel position of a tile (F-294).
constexpr std::uint8_t tile_y(unsigned row) { return static_cast<std::uint8_t>(kMazeTop + 8 * row); }
constexpr std::uint8_t tile_x(unsigned column) { return static_cast<std::uint8_t>(kMazeLeft + 4 * column); }

} // namespace pm
