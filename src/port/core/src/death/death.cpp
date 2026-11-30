#include "pm/death/death.hpp"

#include "pm/common/lowlevel.hpp"
#include "pm/ghosts/ghosts.hpp"
#include "pm/hardware.hpp"
#include "pm/ram_access.hpp"
#include "pm/sound/sound.hpp"
#include "pm/types.hpp"

namespace pm::death {

namespace {

constexpr std::uint8_t kPhaseWait = 1;
constexpr std::uint8_t kPhaseStart = 2;
constexpr std::uint8_t kPhaseRise = 3;
constexpr std::uint8_t kPhaseFall = 4;
constexpr std::uint8_t kPhaseLow = 5;
constexpr std::uint8_t kPhaseEnd = 6;
constexpr std::uint8_t kLastFrame = 0x0F;

void tone(Ram &ram, Output &out, std::uint8_t frequency) {
    (void)ram;
    write_register(out, hw::kAudc1, 0xA8);
    write_register(out, hw::kAudf1, frequency);
}

} // namespace

void death_animation_step(Ram &ram, Output &out) {
    std::uint8_t phase = ram.death_phase;
    if (phase == kPhaseWait) {
        if (ram.death_delay != 0) {
            ghosts::toggle_ghost_flash(ram);
            --ram.death_delay;
            return;
        }
        phase = ++ram.death_phase;
    }
    if (phase == kPhaseStart) {
        for (unsigned object = kGhostCount; object-- > 0;) {
            write_register(out, static_cast<std::uint16_t>(hw::kHposp0 + object), 0);
        }
        ram.var_00ce = 0x35;
        ram.var_00cd = 0x35;
        sound::silence_sound(out);
        ram.var_00cf = 0;
        ram.var_00c9 = 0;
        ++ram.var_00c8;
        ram.var_00ca = 7;
        ram.death_phase = kPhaseRise;
        phase = kPhaseRise;
    }
    if (phase == kPhaseFall) {
        tone(ram, out, ram.var_00ce);
        ram.var_00ce = static_cast<std::uint8_t>(ram.var_00ce - 8);
        --ram.var_00cf;
        if (ram.var_00cf != 0) {
            return;
        }
        if (ram.var_00cd == 0x6D) {
            ++ram.death_phase;
            return;
        }
        ram.var_00cd = static_cast<std::uint8_t>(ram.var_00cd + 4);
        ram.var_00ce = ram.var_00cd;
        ram.death_phase = kPhaseRise;
        return;
    }
    if (phase == kPhaseLow) {
        tone(ram, out, ram.var_00cd);
        ram.var_00cd = static_cast<std::uint8_t>(ram.var_00cd - 8);
        if (ram.var_00cd != 0x25) {
            return;
        }
        sound::silence_sound(out);
        ram.var_00cf = 0x80;
        ++ram.death_phase;
        return;
    }
    if (phase == kPhaseEnd) {
        if (ram.var_00cf != 0) {
            --ram.var_00cf;
        } else {
            ++ram.var_002c;
        }
        return;
    }
    // phase 3, and any phase the ROM does not name (it falls into the same code): rise
    tone(ram, out, ram.var_00ce);
    ram.var_00ce = static_cast<std::uint8_t>(ram.var_00ce + 8);
    ++ram.var_00cf;
    if (ram.var_00cf == 4) {
        ram.death_phase = 4;
    }
}

void draw_death(Ram &ram, const Tables &t) {
    if (ram.var_00c8 == 0) {
        return;
    }
    ram_at(ram, 0x46) = ram.actor_y[kPlayerObject];
    ram_at(ram, 0x47) = 0x23;
    const std::uint16_t base = static_cast<std::uint16_t>(0x2300 | ram.actor_y[kPlayerObject]);
    bool frame_changes = true;
    if (ram.var_00ca != 0) {
        --ram.var_00ca;
        frame_changes = (ram.var_00ca & 0x80) != 0;
    }
    if (frame_changes) {
        if (ram.var_00c9 == kLastFrame) {
            for (unsigned y = 16; y-- > 0;) {
                ram_at(ram, static_cast<std::uint16_t>(base + y)) = 0;
            }
            ram.var_00c8 = 0;
            return;
        }
        ++ram.var_00c9;
        ram.var_00ca = 7;
    }
    const std::uint8_t frame = ram.var_00c9;
    if (frame == 0) {
        for (unsigned y = 16; y-- > 0;) {
            ram_at(ram, static_cast<std::uint16_t>(base + y)) =
                t.at(static_cast<std::uint16_t>(table::kDeathImage + y));
        }
        common::clear_below_sprite(ram);
    } else if (frame == kLastFrame) {
        for (unsigned y = 16; y-- > 0;) {
            ram_at(ram, static_cast<std::uint16_t>(base + y)) =
                t.at(static_cast<std::uint16_t>(table::kDeathLastImage + y));
        }
    } else {
        const unsigned index = frame - 1u;
        const unsigned row = static_cast<std::uint8_t>(t.at(static_cast<std::uint16_t>(table::kDeathRows + index)) - 1);
        ram_at(ram, static_cast<std::uint16_t>(base + row)) =
            t.at(static_cast<std::uint16_t>(table::kDeathPixels + index));
    }
}

} // namespace pm::death
