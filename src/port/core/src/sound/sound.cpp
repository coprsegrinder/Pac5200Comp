#include "pm/sound/sound.hpp"

#include "pm/hardware.hpp"
#include "pm/ram_access.hpp"
#include "pm/types.hpp"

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

void extra_life_jingle(Ram &ram, const Tables &t, Output &out) {
    if (ram.var_00e8 == 0) {
        return;
    }
    if (ram.var_00e8 == 1) {
        --ram.var_00e8;
        silence_sound(out);
        return;
    }
    if (ram.var_00e9 == 0x0B) {
        ram.var_00e9 = 0;
    }
    write_register(out, hw::kAudf4, 0x18);
    write_register(out, hw::kAudc4, jingle_volume(t, ram.var_00e9));
    ++ram.var_00e9;
    --ram.var_00e8;
}

void bonus_sound(Ram &ram, Output &out) {
    const std::uint8_t phase = ram.var_00d5;
    if (phase == 0) {
        return;
    }
    std::uint8_t frequency = ram.var_00d6;
    std::uint8_t volume = 0xA5;
    if (phase < 7) { // rising in steps of 5 up to `$B4`
        if (frequency == 0xB4) {
            ++ram.var_00d5;
            volume = 0xA3;
        } else {
            frequency = static_cast<std::uint8_t>(frequency + 5);
        }
    } else {
        if (phase == 9) {
            ++ram.var_00d5;
        } else {
            volume = 0xA3;
        }
        if (frequency == 0x78) { // the end: silence
            ram.var_00d5 = 0;
            frequency = 0;
            volume = 0;
        } else {
            // the ROM compares with `$78` before subtracting, so the carry is clear below it and 6 is taken off
            frequency = static_cast<std::uint8_t>(frequency - (frequency > 0x78 ? 5 : 6));
        }
    }
    ram.var_00d6 = frequency;
    write_register(out, hw::kAudf1, frequency);
    write_register(out, hw::kAudc1, volume);
}

void ghost_eaten_sound(Ram &ram, Output &out) {
    --ram.var_00c4;
    if (ram.var_00c4 == 0) {
        ram.var_00c4 = 2;
        ram.var_00c5 = static_cast<std::uint8_t>(ram.var_00c5 - 3);
        write_register(out, hw::kAudf1, ram.var_00c5);
        write_register(out, hw::kAudf3, ram.var_00c5);
        write_register(out, hw::kAudf4, ram.var_00c5);
        write_register(out, hw::kAudc3, 0xA8);
        write_register(out, hw::kAudc4, 0xA8);
        write_register(out, hw::kAudc1, 0xA8);
        return;
    }
    ram.var_00c5 = static_cast<std::uint8_t>(ram.var_00c5 - 4);
    if (ram.var_00c5 != 0x10) {
        write_register(out, hw::kAudf1, ram.var_00c5);
        write_register(out, hw::kAudf4, ram.var_00c5);
        write_register(out, hw::kAudctl, 0x84);
        write_register(out, hw::kAudc4, 0xA4);
        write_register(out, hw::kAudc1, 0xA4);
        return;
    }
    silence_sound(out); // the sweep is over
    write_register(out, hw::kAudctl, 0);
    ram.var_00c3 = 0;
    ram.var_0085 = 0;
    ram.eaten_ghost = 0xFF;
    for (unsigned y = 16; y-- > 0;) {
        ram_at(ram, static_cast<std::uint16_t>((static_cast<unsigned>(ram_at(ram, 0x43)) << 8 | ram.var_0042) + y)) = 0;
    }
    ram.color3 = 0x2A;
    write_register(out, hw::kPrior, 0x11);
    for (unsigned object = kGhostCount; object-- > 0;) {
        std::uint8_t &colour = ram_at(ram, static_cast<std::uint16_t>(0x08 + object));
        if (colour == 0xDC) {
            colour = 0x0C;
            write_register(out, hw::kHitclr, 0x0C);
            return;
        }
    }
}

void siren_sound(Ram &ram, Output &out) {
    constexpr std::uint8_t kLow = 0x28;
    constexpr std::uint8_t kHigh = 0x40;
    ram.var_00c2 = 0;
    if (ram.var_00be == 0) {
        ram.var_00bc = kLow;
        ram.var_00be = 1;
        ram.var_00bd = 1;
    }
    bool rising = ram.var_00bd == 1;
    if (rising) {
        if (ram.var_00bc >= kHigh) {
            ram.var_00bd = 2;
            rising = false;
        }
    } else if (ram.var_00bc < kLow) {
        ram.var_00bd = 1;
        rising = true;
    }
    std::uint8_t frequency;
    if (rising) {
        frequency = static_cast<std::uint8_t>(ram.var_007a + ram.var_00bc);
        if (frequency == 0) { // the ROM branches on a non-zero sum: a wrap to 0 falls into the subtraction
            frequency = static_cast<std::uint8_t>(ram.var_00bc - ram.var_007a);
        }
    } else {
        frequency = static_cast<std::uint8_t>(ram.var_00bc - ram.var_007a);
    }
    ram.var_00bc = frequency;
    write_register(out, hw::kAudf2, frequency);
    write_register(out, hw::kAudc2, 0xA3);
}

void sound_sequencer_step(Ram &ram, const Tables &t, Output &out) {
    if (ram.pass_counter >= 4) {
        const std::uint8_t index = static_cast<std::uint8_t>(ram_at(ram, 0x231E) << 2);
        write_register(out, hw::kAudf1, t.at(static_cast<std::uint16_t>(table::kSoundRecords + index)));
        write_register(out, hw::kAudc1, t.at(static_cast<std::uint16_t>(table::kSoundRecords + 1 + index)));
        write_register(out, hw::kAudf2, t.at(static_cast<std::uint16_t>(table::kSoundRecords + 2 + index)));
        write_register(out, hw::kAudc2, t.at(static_cast<std::uint16_t>(table::kSoundRecords + 3 + index)));
        ++ram_at(ram, 0x231E);
        ram.pass_counter = 0xFF;
    }
    ++ram.pass_counter;
}

} // namespace pm::sound
