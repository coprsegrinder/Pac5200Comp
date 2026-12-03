#pragma once
// What the player does, as the game's input (Step 54): a stick of four directions on controller port 1 becomes the two
// pot values the firmware would read into `$11` (horizontal: low = left, high = right) and `$12` (vertical: low = up,
// high = down); the other six pots read as no controller. The values are those of `tools/system.py` (centred) and the
// game's thresholds (`$40` and `$A0`).
#include <cstdint>

#include "pm/core.hpp"

namespace pm::hw {

struct Stick {
    bool left = false;
    bool right = false;
    bool up = false;
    bool down = false;
};

constexpr std::uint8_t kPotCentre = 0x72;
constexpr std::uint8_t kPotLow = 0x10;
constexpr std::uint8_t kPotHigh = 0xD0;
constexpr std::uint8_t kPotNoController = 0xE4;

// `first` is the stick of player 1 (controller port 1: pots 0 and 1), `second` that of player 2 (controller port 2:
// pots 2 and 3). A game of two players takes turns, so with `share` the first stick moves player 2 as well (one stick
// serves both); without it each player has their own.
inline void stick_to_pots(const Stick &stick, std::uint8_t &horizontal, std::uint8_t &vertical) {
    horizontal = stick.left == stick.right ? kPotCentre : (stick.left ? kPotLow : kPotHigh);
    vertical = stick.up == stick.down ? kPotCentre : (stick.up ? kPotLow : kPotHigh);
}

// What controller port 2 is given.
inline Stick second_port(const Stick &first, const Stick *second, bool share) {
    Stick s = second != nullptr ? *second : Stick();
    if (share) {
        s.left = s.left || first.left;
        s.right = s.right || first.right;
        s.up = s.up || first.up;
        s.down = s.down || first.down;
    }
    return s;
}

inline Input make_input(const Stick &first, std::uint8_t key = 0xFF, const Stick *second = nullptr, bool share = true) {
    Input in = {};
    in.key = key;
    stick_to_pots(first, in.pots[0], in.pots[1]);
    stick_to_pots(second_port(first, second, share), in.pots[2], in.pots[3]);
    for (unsigned i = 4; i < 8; ++i) {
        in.pots[i] = kPotNoController;
    }
    return in;
}

} // namespace pm::hw
