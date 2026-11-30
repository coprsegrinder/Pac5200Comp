#include "pm/sound/sound.hpp"

#include "pm/hardware.hpp"

namespace pm::sound {

void power_pellet_sound(Ram &ram, Output &out) {
    constexpr std::uint8_t kLowest = 0x40;
    constexpr std::uint8_t kHighest = 0x90;
    constexpr std::uint8_t kStep = 0x10;
    constexpr std::uint8_t kRising = 1; // `var_00c0`: the sweep direction (1 up, 2 down)
    constexpr std::uint8_t kFalling = 2;
    if (ram.var_00c2 == 0) { // first call: start the siren
        ram.var_00c1 = 5;
        ram.var_00c0 = kFalling;
        ++ram.var_00c2;
        ram.var_00bf = kHighest;
    }
    std::uint8_t frequency;
    if (ram.var_00c0 == kRising) {
        if (ram.var_00bf == kHighest) { // the top: the volume steps down and the sweep turns
            if (ram.var_00c1 == 3) {
                ram.var_00c1 = 5;
            }
            --ram.var_00c1;
            ram.var_00c0 = kFalling;
            frequency = static_cast<std::uint8_t>(ram.var_00bf - kStep);
        } else {
            frequency = static_cast<std::uint8_t>(ram.var_00bf + kStep);
            if (frequency == 0) { // the ROM branches on the sum being non-zero: a wrap to 0 falls into the subtraction
                frequency = static_cast<std::uint8_t>(ram.var_00bf - kStep);
            }
        }
    } else if (ram.var_00bf == kLowest) { // the bottom: the sweep turns
        ram.var_00c0 = kRising;
        frequency = static_cast<std::uint8_t>(ram.var_00bf + kStep);
    } else {
        frequency = static_cast<std::uint8_t>(ram.var_00bf - kStep);
    }
    ram.var_00bf = frequency;
    write_register(out, hw::kAudf2, frequency);
    write_register(out, hw::kAudc2, static_cast<std::uint8_t>(ram.var_00c1 | 0xA0));
}

void eyes_sound(Ram &ram, Output &out) {
    constexpr std::uint8_t kFirst = 0x0C; // the counter is incremented before it is written
    constexpr std::uint8_t kLast = 0x17;
    if (ram.var_00d1 == 0 || ram.var_00d1 == kLast) {
        ram.var_00d1 = kFirst;
    }
    ++ram.var_00d1;
    write_register(out, hw::kAudf2, ram.var_00d1);
    write_register(out, hw::kAudc2, 0xA4);
}

void eating_sound(Ram &ram, const Tables &t, Output &out) {
    constexpr std::uint8_t kSweepLength = 6; // `var_00d3` counts 0-5 and ends the sound at 6
    if (ram.var_00d2 == 0) {
        return;
    }
    if (ram.var_00d3 == kSweepLength) {
        ram.var_00d2 = 0;
        ram.var_00d3 = 0;
        write_register(out, hw::kAudc1, 0);
        return;
    }
    const std::uint8_t frequency = eat_sweep(t, ram.var_00d4 != 0, ram.var_00d3);
    ++ram.var_00d3;
    write_register(out, hw::kAudf1, frequency);
    write_register(out, hw::kAudc1, 0xA4);
}

void silence_sound(Output &out) {
    for (unsigned i = 8; i-- > 0;) {
        write_register(out, static_cast<std::uint16_t>(hw::kAudf1 + i), 0);
    }
}

} // namespace pm::sound
