#include "pm/interrupts/interrupts.hpp"

#include "pm/hardware.hpp"
#include "pm/ram_access.hpp"
#include "pm/types.hpp"

namespace pm::interrupts {

namespace {

constexpr std::uint16_t kDliStep = 0x0020;
constexpr std::uint16_t kFrameWait = 0x004A;
constexpr std::uint16_t kVblCount = 0x004B;
constexpr std::uint16_t kDliColour2 = 0x0053;
constexpr std::uint16_t kDliColour1 = 0x0054;
constexpr std::uint16_t kScene = 0x04C0;
constexpr std::uint8_t kKeyDebounce = 10;

} // namespace

void vertical_blank(Ram &ram, Output &out) {
    ram_at(ram, kDliStep) = 0;
    ram_at(ram, kFrameWait) = 0;
    write_register(out, hw::kChbase, 0xF8);
    if ((ram_at(ram, kVblCount) & 0x80) == 0) {
        ++ram_at(ram, kVblCount);
    }
}

KeyAction key_event(Ram &ram, std::uint8_t key) {
    const std::uint8_t waited = ram_at(ram, kVblCount);
    ram_at(ram, kVblCount) = 0;
    if (waited < kKeyDebounce) {
        return KeyAction::kNone;
    }
    ++ram.key_events;
    ram.key_code = key;
    const bool menu = ram.title_state != 0 && (ram.title_state & 1) == 0; // the menu screens (states 2 and 4)
    switch (key) {
    case key::kOnePlayerTwoPlayer:
        if (menu) {
            ram.two_player_flag = static_cast<std::uint8_t>(ram.two_player_flag ^ 1);
        }
        return KeyAction::kNone;
    case key::kGameLevel:
        if (menu) {
            ++ram.game_level;
            if (ram.game_level >= 3) {
                if (ram.game_level == 0x0D) {
                    ram.game_level = 0;
                } else if ((ram.game_level & 1) != 0) {
                    ++ram.game_level;
                }
            }
        }
        return KeyAction::kNone;
    case key::kStart:
        ram.title_state = 0;
        return KeyAction::kStartGame;
    case key::kPause:
        if (ram.title_state == 0) {
            ram.pause_flag = static_cast<std::uint8_t>(ram.pause_flag ^ 0xFF);
        }
        return KeyAction::kNone;
    case key::kReset:
        return KeyAction::kReset;
    default:
        return KeyAction::kNone;
    }
}

void dli_game(Ram &ram, Output &out) {
    const std::uint8_t step = ram_at(ram, kDliStep);
    if (step == 0) {
        write_register(out, hw::kChbase, 0x30);
        write_register(out, hw::kWsync, 0x30);
        write_register(out, hw::kColpf1, ram.var_007e);
        write_register(out, hw::kColpf2, ram_at(ram, kDliColour2));
    } else if (step == 1) {
        const std::uint8_t colour = ram_at(ram, kDliColour1);
        write_register(out, hw::kWsync, colour);
        write_register(out, hw::kColpf1, colour);
    } else if (step == 2) {
        const std::uint8_t first = ram_at(ram, 0x55);
        const std::uint8_t second = ram_at(ram, 0x56);
        write_register(out, hw::kWsync, first);
        write_register(out, hw::kColpf0, second);
        write_register(out, hw::kColpf3, first);
    } else {
        for (unsigned x = step; x-- > 0;) {
            write_register(out, static_cast<std::uint16_t>(hw::kColpm0 + x), 0);
        }
        write_register(out, hw::kColpf3, 0);
    }
    ++ram_at(ram, kDliStep);
}

void dli_title(Ram &ram, const Tables &t, Output &out) {
    const std::uint8_t step = ram_at(ram, kDliStep);
    if (step == 0) {
        const std::uint8_t colour2 = ram_at(ram, kDliColour2);
        write_register(out, hw::kWsync, colour2);
        write_register(out, hw::kChbase, 0x18);
        write_register(out, hw::kColpf2, colour2);
        write_register(out, hw::kColpf1, ram_at(ram, kDliColour1));
    } else {
        const std::uint8_t base = t.at(static_cast<std::uint16_t>(table::kChBaseTable + step));
        write_register(out, hw::kWsync, base);
        write_register(out, hw::kChbase, base);
    }
    ++ram_at(ram, kDliStep);
}

void dli_intermission(Ram &ram, const Tables &t, Output &out) {
    const std::uint8_t scene = ram_at(ram, kScene);
    write_register(out, hw::kChbase, 0x7C);
    write_register(out, static_cast<std::uint16_t>(hw::kColpm0 + 1), 0x2A);
    write_register(out, static_cast<std::uint16_t>(hw::kColpm0 + 2), 0x2A);
    write_register(out, static_cast<std::uint16_t>(hw::kColpm0 + 3), 0x2A);
    for (unsigned column = 0; column < 4; ++column) {
        write_register(out, static_cast<std::uint16_t>(hw::kColpf0 + column),
                       t.at(static_cast<std::uint16_t>(table::kPlayfieldColours + column * 6 + scene)));
    }
}

} // namespace pm::interrupts
