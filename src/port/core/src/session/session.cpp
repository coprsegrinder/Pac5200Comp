#include "pm/session/session.hpp"

#include "pm/common/lowlevel.hpp"
#include "pm/ghosts/ghosts.hpp"
#include "pm/hardware.hpp"
#include "pm/player/player.hpp"
#include "pm/ram_access.hpp"
#include "pm/sound/sound.hpp"
#include "pm/types.hpp"

namespace pm::session {

namespace {

constexpr unsigned kHighScoreOffset = 0x39; // the high score's six digits in `score_line`
constexpr std::uint8_t kTunnelRow = 0x74;
constexpr std::uint8_t kRightEdge = 0xC0; // sprites are clipped from X `$C0` on ...
constexpr std::uint8_t kLeftEdge = 0x38;  // ... and up to X `$38`
constexpr std::uint8_t kWrapRight = 0xCA;
constexpr std::uint8_t kWrapLeft = 0x2A;

// `$8D99`, `$8DB1`: three screen codes into the score line at `at`.
void put_label(Ram &ram, unsigned at, std::uint8_t a, std::uint8_t b, std::uint8_t c) {
    ram.score_line[at] = a;
    ram.score_line[at + 1] = b;
    ram.score_line[at + 2] = c;
}

// `$8B54`: the sprite of `object` in the tunnel row.
void clip_sprite(Ram &ram, unsigned object) {
    ram.var_004c = kTunnelRow;
    ram.var_004d = static_cast<std::uint8_t>((object == kPlayerObject ? 0xFF : object) + 0x24);
    ram.var_00dc = 0xFF;
    ram.var_00dd = ram.actor_x[object];
    if (ram.var_00dd >= kRightEdge) {
        bool carry = true;
        while (carry) {
            if (ram.var_00dd == kRightEdge) {
                break;
            }
            --ram.var_00dd;
            carry = (ram.var_00dc & 0x80) != 0;
            ram.var_00dc = static_cast<std::uint8_t>(ram.var_00dc << 1);
            if (!carry) {
                if (ram.actor_x[object] >= kWrapRight && ram.actor_dir[object] == dir::kRight) {
                    ram.actor_x[object] = kWrapLeft;
                }
            }
        }
    } else {
        if (ram.var_00dd >= kLeftEdge + 1) {
            return;
        }
        bool carry = true;
        while (carry) {
            if (ram.var_00dd == kLeftEdge) {
                break;
            }
            ++ram.var_00dd;
            carry = (ram.var_00dc & 0x01) != 0;
            ram.var_00dc = static_cast<std::uint8_t>(ram.var_00dc >> 1);
            if (!carry) {
                if (ram.actor_x[object] == kWrapLeft && ram.actor_dir[object] == dir::kLeft) {
                    ram.actor_x[object] = kWrapRight;
                }
            }
        }
    }
    const std::uint16_t base = static_cast<std::uint16_t>(ram.var_004d << 8 | ram.var_004c);
    for (unsigned y = 16; y-- > 0;) {
        ram_at(ram, static_cast<std::uint16_t>(base + y)) &= ram.var_00dc;
    }
}

} // namespace

std::uint8_t update_high_score(Ram &ram, unsigned x) {
    for (unsigned y = 0; y < kScoreDigits; ++y) {
        const std::uint8_t mine = ram_at(ram, static_cast<std::uint16_t>(0x2000 + x + y));
        const std::uint8_t high = ram.score_line[kHighScoreOffset + y];
        if (mine < high) {
            return static_cast<std::uint8_t>(x + y);
        }
        if (mine > high) {
            for (unsigned k = y; k < kScoreDigits; ++k) {
                ram.score_line[kHighScoreOffset + k] = ram_at(ram, static_cast<std::uint16_t>(0x2000 + x + k));
            }
            return static_cast<std::uint8_t>(x + kScoreDigits);
        }
    }
    return static_cast<std::uint8_t>(x + kScoreDigits);
}

void wrap_sprites_in_tunnel(Ram &ram) {
    for (unsigned object = kObjectCount; object-- > 0;) {
        if (ram.actor_y[object] == kTunnelRow) {
            clip_sprite(ram, object);
        }
    }
}

void clear_bonus_cells(Ram &ram) {
    for (unsigned i = 0; i < 14; ++i) {
        ram.screen_buf[0x1ED + i] = 0;
    }
}

void show_player2_label(Ram &ram) { put_label(ram, 0x21, 0x12, 0x35, 0x30); }
void show_player1_label(Ram &ram) { put_label(ram, 0x04, 0x11, 0x35, 0x30); }

void blink_player_label(Ram &ram) {
    if ((ram.pass_counter & 0x0F) != 0) {
        return;
    }
    ram.var_00d8 = ram.var_00d8 == 0 ? 1 : 0;
    const bool shown = ram.var_00d8 != 0;
    if (ram.current_player != 0) {
        if (shown) {
            show_player2_label(ram);
        } else {
            put_label(ram, 0x21, 0, 0, 0);
        }
    } else if (shown) {
        show_player1_label(ram);
    } else {
        put_label(ram, 0x04, 0, 0, 0);
    }
}

void init_player_board(Ram &ram, Output &out, unsigned player) {
    ram.pellet_mask[player] = 0x0F;
    ram_at(ram, static_cast<std::uint16_t>(0x48 + player)) = 0;
    ram.dots_eaten_lo[player] = 0;
    ram.dots_eaten_hi[player] = 0;
    sound::silence_sound(out);
}

std::uint8_t load_house_waits(Ram &ram, const Tables &t, unsigned y) {
    if (static_cast<std::uint8_t>(y) >= 3) {
        y = 3;
    }
    std::uint8_t last = 0;
    for (unsigned x = 3; x-- > 0;) {
        last = house_wait(t, y++);
        ram_at(ram, static_cast<std::uint16_t>(0xA9 + x)) = last;
    }
    return last;
}

void board_setup(Ram &ram, const Tables &t, Output &out) {
    common::copy_master_to_screen(ram);
    common::draw_lives(ram);
    const unsigned player = ram.current_player;
    const std::uint8_t level = ram.level_count[player];
    const std::uint8_t y = (level == 0 && (ram.pass_counter & 0x80) != 0) ? 0 : static_cast<std::uint8_t>(level + 1);
    if (level == 0 || y != 0) { // the ROM skips the table when `level + 1` wraps to 0
        load_house_waits(ram, t, y);
    }
    init_player_board(ram, out, ram.current_player);
}

void new_game_setup(Ram &ram, const Tables &t, Output &out) {
    ram.player_lives[0] = 3;
    ram.player_lives[1] = 3;
    ram.level_count[0] = ram.game_level;
    ram.level_count[1] = ram.game_level;
    init_player_board(ram, out, 1);
    board_setup(ram, t, out);
}

void set_level_class(Ram &ram) {
    const std::uint8_t level = ram.level_count[ram.current_player];
    std::uint8_t level_class = 0;
    if (level != 0) {
        level_class = level < 4 ? 1 : (level < 0x15 ? 2 : 3);
    }
    ram.level_class = level_class;
}

void round_setup(Ram &ram, const Tables &t, Output &out) {
    common::clear_sprite_memory(ram);
    for (unsigned x = 0x5E; x < 0x100; ++x) {
        ram_at(ram, static_cast<std::uint16_t>(x)) = 0;
    }
    common::copy_palette(ram, t);
    set_level_class(ram);
    for (unsigned column = 0; column < 7; ++column) {
        ram_at(ram, static_cast<std::uint16_t>(0x57 + column)) = round_param(t, column, ram.level_class);
    }
    ram.ghost_mode[0] = ghost_mode::kNormal;
    for (unsigned x = 0x14; x-- > 0;) {
        ram_at(ram, static_cast<std::uint16_t>(0x5E + x)) =
            t.at(static_cast<std::uint16_t>(table::kRoundVariables + x));
    }
    const std::uint8_t last = load_house_waits(ram, t, 0);
    write_register(out, hw::kHitclr, last);
}

void draw_level_marks(Ram &ram, const Tables &t) {
    for (unsigned x = 0; x < 10; ++x) {
        ram.screen_buf[0x1EF + x] = static_cast<std::uint8_t>(0xA2 + x);
    }
    const std::uint8_t level = ram.level_count[ram.current_player];
    ram.var_007e = (level >= 6 && level < 10) ? 0xDA : 0x44;
    if (level < 6) {
        ram.decode_temp = level;
        std::uint8_t low = 0x92;
        ram_at(ram, 0x47) = 0x0F;
        for (unsigned x = 0;; ++x) {
            const std::uint8_t glyph = bonus_glyph(t, x);
            ram_at(ram, static_cast<std::uint16_t>(0x0F00 | low)) = glyph;
            ++low;
            ram_at(ram, static_cast<std::uint16_t>(0x0F00 | low)) = static_cast<std::uint8_t>(glyph + 1);
            ram_at(ram, 0x46) = low;
            if (x == ram.decode_temp) {
                return;
            }
            low = static_cast<std::uint8_t>(low - 3);
            ram_at(ram, 0x46) = low;
        }
    }
    const std::uint8_t capped = level >= 0x12 ? 0x12 : level;
    ram.decode_temp = static_cast<std::uint8_t>(capped - 6);
    const std::uint16_t source = static_cast<std::uint16_t>(0x9D39 - ram.decode_temp);
    ram_at(ram, 0x44) = static_cast<std::uint8_t>(source);
    ram_at(ram, 0x45) = static_cast<std::uint8_t>(source >> 8);
    for (unsigned y = 0; y < 7; ++y) {
        const std::uint8_t glyph = t.at(static_cast<std::uint16_t>(source + y));
        ram.screen_buf[0x386 + 2 * y] = glyph;
        ram.screen_buf[0x387 + 2 * y] = static_cast<std::uint8_t>(glyph + 1);
    }
}

void show_start_sprites(Ram &ram, const Tables &t, Output &out) {
    player::draw_player(ram, t, out);
    ghosts::draw_ghosts(ram, t, out);
    --ram.player_lives[ram.current_player];
    common::draw_lives(ram);
}

void resume_game(Ram &ram, const Tables &t, Output &out) {
    constexpr std::uint8_t kSwitchWait = 0x30;
    ghosts::draw_pellets(ram);
    const std::uint8_t state = ram.var_002b;
    bool game_over_message = false;
    bool start_round = false;
    if (state != 0) {
        if (ram.player_switch_delay != 0) {
            --ram.player_switch_delay;
            return;
        }
        if (state == 1) {
            common::restore_screen_from_backup_a(ram);
            show_player2_label(ram);
            ram.current_player = 0;
            ram.var_002b = 3;
            return;
        }
        if (state == 2) {
            common::restore_screen_from_backup_b(ram);
            show_player1_label(ram);
            ram.current_player = 1;
            ram.var_002b = 3;
            return;
        }
        ghosts::draw_pellets(ram);
        ram.var_002b = 0;
        start_round = true;
    } else if (ram.two_player_flag == 0) {
        start_round = true;
    } else if (ram.current_player == 0) {
        if (ram.player_lives[1] == 0) {
            start_round = true;
        } else if (ram.player_lives[0] != 0) {
            common::save_screen_to_backup_a(ram);
            ram.player_switch_delay = kSwitchWait;
            ram.var_002b = 2;
            return;
        } else {
            ram.var_002b = 2;
            ram.player_switch_delay = kSwitchWait;
            game_over_message = true;
        }
    } else if (ram.player_lives[0] == 0) {
        start_round = true;
    } else if (ram.player_lives[1] != 0) {
        common::save_screen_to_backup_b(ram);
        ram.player_switch_delay = kSwitchWait;
        ram.var_002b = 1;
        return;
    } else {
        ram.var_002b = 1;
        ram.player_switch_delay = kSwitchWait;
        game_over_message = true;
    }
    if (start_round) {
        if (ram.player_lives[ram.current_player] != 0) {
            round_setup(ram, t, out);
            draw_level_marks(ram, t);
            show_start_sprites(ram, t, out);
            return;
        }
        game_over_message = true;
    }
    if (game_over_message) {
        for (unsigned x = 0; x < 14; ++x) { // the "GAME OVER" glyphs
            ram.screen_buf[0x1ED + x] = static_cast<std::uint8_t>(0xAC + x);
        }
        ram.color3 = 0x44;
        write_register(out, hw::kColpf3, 0x44);
        if (ram.var_002b != 0) {
            return;
        }
        ram.var_0026 = 0xFF;
        ram.var_002c = 0;
        ram.var_0028 = 1;
        ram.title_state = 3;
        show_player1_label(ram);
        ghosts::draw_pellets(ram);
    }
}

} // namespace pm::session
