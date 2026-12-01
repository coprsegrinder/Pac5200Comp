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

inline Input make_input(const Stick &stick, std::uint8_t key = 0xFF) {
    Input in = {};
    in.key = key;
    in.pots[0] = stick.left == stick.right ? kPotCentre : (stick.left ? kPotLow : kPotHigh);
    in.pots[1] = stick.up == stick.down ? kPotCentre : (stick.up ? kPotLow : kPotHigh);
    for (unsigned i = 2; i < 8; ++i) {
        in.pots[i] = kPotNoController;
    }
    return in;
}

} // namespace pm::hw
