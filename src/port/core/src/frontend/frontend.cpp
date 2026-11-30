#include "pm/frontend/frontend.hpp"

#include "pm/hardware.hpp"
#include "pm/ram_access.hpp"
#include "pm/session/session.hpp"

namespace pm::frontend {

namespace {

constexpr std::uint16_t kGameScreen = 0x1C00; // the 20-column text screen of the title display list

std::uint8_t &screen(Ram &ram, unsigned offset) {
    return ram_at(ram, static_cast<std::uint16_t>(kGameScreen + offset));
}

void copy_text(Ram &ram, const Tables &t, std::uint16_t source, unsigned length, unsigned target,
               std::uint8_t flags = 0) {
    for (unsigned i = length; i-- > 0;) {
        screen(ram, target + i) = static_cast<std::uint8_t>(t.at(static_cast<std::uint16_t>(source + i)) | flags);
    }
}

} // namespace

void title_setup(Ram &ram, const Tables &t, Output &out) {
    for (unsigned x = 8; x-- > 0;) {
        write_register(out, static_cast<std::uint16_t>(hw::kHposp0 + x), 0);
        write_register(out, static_cast<std::uint16_t>(hw::kAudf1 + x), 0);
    }
    ram_at(ram, 0x05) = 0xDF; // SDLSTL
    write_register(out, 0xD402, 0xDF);
    ram_at(ram, 0x06) = 0x9E; // SDLSTH
    write_register(out, 0xD403, 0x9E);
    ram_at(ram, 0x0206) = 0xA2; // VDSLST -> DliFontSwitch `$85A2`
    ram_at(ram, 0x0207) = 0x85;
    for (unsigned y = 4; y-- > 0;) {
        ram_at(ram, static_cast<std::uint16_t>(0x0C + y)) = t.at(static_cast<std::uint16_t>(table::kPaletteFour + y));
    }
}

void clear_scores_one_player(Ram &ram) {
    for (unsigned x = 7; x-- > 0;) {
        ram.score_line[0x20 + x] = 0;
        ram.score_line[0x47 + x] = 0;
        ram.score_line[0x2A + x] = 0;
    }
    session::show_player1_label(ram);
    ram.score_line[0x2E] = 0x10;
    ram.score_line[0x2F] = 0x10;
}

void clear_scores_two_players(Ram &ram) {
    for (unsigned x = 7; x-- > 0;) {
        ram.score_line[0x2A + x] = 0;
        ram.score_line[0x47 + x] = 0;
    }
    session::show_player2_label(ram);
    ram.score_line[0x4B] = 0x10;
    ram.score_line[0x4C] = 0x10;
    session::show_player1_label(ram); // `bne $86A6`: the tail of the one-player routine
    ram.score_line[0x2E] = 0x10;
    ram.score_line[0x2F] = 0x10;
}

void easter_egg(Ram &ram, const Tables &t) {
    const unsigned events = ram.key_events;
    if (events >= 7) {
        return;
    }
    if (t.at(static_cast<std::uint16_t>(table::kSecretKeys + events)) != ram.key_code) {
        ram.key_events = 0;
    }
    if (events == 6) {
        copy_text(ram, t, table::kTextCredit1, 16, 0x156);
        copy_text(ram, t, table::kTextCredit2, 16, 0x16D);
    }
}

void title_step(Ram &ram, const Tables &t, Output &out) {
    const std::uint8_t state = ram.title_state;
    bool build = false;
    if (state == 1) {
        build = true;
    } else if (state == 3) {
        if (ram.var_0026 != 0) {
            --ram.var_0026;
            return;
        }
        build = true;
    } else if (state != 2 && state != 4) {
        return;
    }
    if (build) { // `$8731`
        title_setup(ram, t, out);
        for (unsigned x = 0; x < 0x100; ++x) {
            screen(ram, x) = 0;
            screen(ram, 0x100 + x) = 0;
            ram.screen_buf[0x300 + x] = 0;
        }
        ram.color1 = 0;
        for (unsigned x = 0; x < 12; ++x) {
            screen(ram, 0x18 + x) = static_cast<std::uint8_t>(x + 0xC1);
            screen(ram, 0x2C + x) = static_cast<std::uint8_t>(x + 0xCD);
        }
        ++ram.title_state;
    }
    // `$8759`: the menu
    screen(ram, 0x54) = static_cast<std::uint8_t>((ram.two_player_flag + 1) | 0x50);
    if (ram.two_player_flag == 0) {
        clear_scores_one_player(ram);
        screen(ram, 0x91) = 0x12;
    } else {
        clear_scores_two_players(ram);
        screen(ram, 0x91) = 0x11;
    }
    for (unsigned x = 0x0B; x-- > 0;) {
        const std::uint8_t c = t.at(static_cast<std::uint16_t>(table::kTextPlayers + x));
        screen(ram, 0x93 + x) = c;
        screen(ram, 0x56 + x) = static_cast<std::uint8_t>(c | 0x40);
    }
    copy_text(ram, t, table::kTextPress12, 16, 0x7A);
    copy_text(ram, t, table::kTextPressGameLevel, 16, 0xF2);
    copy_text(ram, t, table::kTextPressStart, 16, 0x156);
    const std::uint8_t level_glyph = t.at(static_cast<std::uint16_t>(table::kLevelGlyphs + ram.game_level));
    screen(ram, 0xC6) = level_glyph;
    screen(ram, 0xC7) = static_cast<std::uint8_t>(level_glyph + 1);
    copy_text(ram, t, table::kTextChangeDifficulty, 20, 0x104);
    copy_text(ram, t, table::kTextPlayGame, 9, 0x16D);
    screen(ram, 0x8D) = 0x26;
    screen(ram, 0x8E) = 0x2F;
    screen(ram, 0x8F) = 0x32;
    easter_egg(ram, t);
}

} // namespace pm::frontend
