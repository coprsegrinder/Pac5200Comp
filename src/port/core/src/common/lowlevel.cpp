#include "pm/common/lowlevel.hpp"

#include "pm/ram_access.hpp"
#include "pm/types.hpp"

namespace pm::common {

SpeedResult speed_accumulate(Ram &ram, const Tables &t, unsigned object, std::uint8_t magnitude,
                             std::uint8_t sign_byte) {
    const std::uint8_t step = speed_step_value(t, magnitude);
    const unsigned sum = static_cast<unsigned>(ram.speed_accum[object]) + step;
    ram.speed_accum[object] = static_cast<std::uint8_t>(sum);
    if (sum <= 0xFF) {
        return {0, false}; // no carry: one step
    }
    ram.speed_accum[object] = step; // a carry: the accumulator becomes the table value, not the remainder
    if ((sign_byte & 0x80) != 0) {
        return {magnitude, true}; // negative speed: skip this pass (N set; Y is left as the magnitude)
    }
    return {1, false}; // positive speed: one extra step
}

SpeedResult speed_step(Ram &ram, const Tables &t, unsigned object, unsigned param_index) {
    const std::uint8_t speed = ram_at(ram, static_cast<std::uint16_t>(0x57 + param_index)); // RoundParams,Y
    ram.var_00e4 = speed;
    std::uint8_t magnitude = speed;
    if ((speed & 0x80) != 0) {
        magnitude = static_cast<std::uint8_t>((speed ^ 0xFF) + 1);
    }
    return speed_accumulate(ram, t, object, magnitude, speed);
}

void step_object(Ram &ram, unsigned object) {
    if (object != kPlayerObject && ram.ghost_freeze != 0) {
        return;
    }
    switch (ram.actor_dir[object]) {
    case dir::kUp:
        ram.step_toggle[object] = 0;
        --ram.actor_y[object];
        break;
    case dir::kDown:
        ram.step_toggle[object] = 0;
        ++ram.actor_y[object];
        break;
    case dir::kLeft:
        ram.step_toggle[object] = static_cast<std::uint8_t>(ram.step_toggle[object] ^ 0xFF);
        if (ram.step_toggle[object] != 0) {
            --ram.actor_x[object];
        }
        break;
    case dir::kRight:
        ram.step_toggle[object] = static_cast<std::uint8_t>(ram.step_toggle[object] ^ 0xFF);
        if (ram.step_toggle[object] != 0) {
            ++ram.actor_x[object];
        }
        break;
    default:
        break;
    }
}

std::uint8_t junction_directions(Ram &ram, const Tables &t, unsigned object) {
    std::uint8_t result = 0;
    unsigned row = 10;
    for (unsigned i = 10; i-- > 0;) {
        if (grid_y(t, i) == ram.actor_y[object]) {
            row = i;
            break;
        }
    }
    if (row != 10) {
        ram.decode_temp =
            static_cast<std::uint8_t>(row << 4); // the routine leaves the row offset here until it is overwritten
        unsigned column = 10;
        for (unsigned i = 10; i-- > 0;) {
            if (grid_x(t, i) == ram.actor_x[object]) {
                column = i;
                break;
            }
        }
        if (column != 10) {
            result = junction_mask(t, static_cast<std::uint8_t>(column + ram.decode_temp));
            if ((result & 0x80) != 0) { // restricted for ghosts
                result &= 0x0F;
                if (object != kPlayerObject && ram.ghost_mode[object] == ghost_mode::kNormal) {
                    result &= 0x0E;
                }
            }
        }
    }
    ram.decode_temp = result;
    return result;
}

std::uint8_t steer_ghost(Ram &ram, const Tables &t, unsigned object) {
    const bool frightened = (ram.ghost_mode[object] & ghost_mode::kFrightenedBit) != 0;
    // the vertical and the horizontal side of the target (a frightened ghost wishes the opposite sides)
    std::uint8_t wish_v = 0;
    if (ram.actor_y[object] != ram.ghost_target_y[object]) {
        const bool below_target = ram.actor_y[object] > ram.ghost_target_y[object];
        wish_v = (below_target != frightened) ? dir::kUp : dir::kDown;
    }
    ram.ghost_wish_v[object] = wish_v;
    std::uint8_t wish_h = 0;
    if (ram.actor_x[object] != ram.ghost_target_x[object]) {
        const bool right_of_target = ram.actor_x[object] > ram.ghost_target_x[object];
        wish_h = (right_of_target != frightened) ? dir::kLeft : dir::kRight;
    }
    ram.ghost_wish_h[object] = wish_h;
    // the open directions without turning back
    ram.decode_temp = static_cast<std::uint8_t>(no_reverse_mask(t, ram.actor_dir[object]) & ram.decode_temp);
    const std::uint8_t open = ram.decode_temp;
    const std::uint8_t dy = static_cast<std::uint8_t>(ram.actor_y[object] >= ram.ghost_target_y[object]
                                                          ? ram.actor_y[object] - ram.ghost_target_y[object]
                                                          : ram.ghost_target_y[object] - ram.actor_y[object]);
    ram.var_00e4 = dy;
    const std::uint8_t dx = static_cast<std::uint8_t>(ram.actor_x[object] >= ram.ghost_target_x[object]
                                                          ? ram.actor_x[object] - ram.ghost_target_x[object]
                                                          : ram.ghost_target_x[object] - ram.actor_x[object]);
    // the axis with the larger distance first (the horizontal one on a tie), then the other
    const std::uint8_t first = dx >= dy ? wish_h : wish_v;
    const std::uint8_t second = dx >= dy ? wish_v : wish_h;
    std::uint8_t chosen;
    if ((first & open) != 0) {
        chosen = static_cast<std::uint8_t>(first & open);
    } else if ((second & open) != 0) {
        chosen = static_cast<std::uint8_t>(second & open);
    } else {
        // neither wish is open: the first open turn in the order up, down, left, right, else straight on
        std::uint8_t candidates = static_cast<std::uint8_t>(~ram.actor_dir[object] & open);
        if (candidates == 0) {
            candidates = open;
        }
        chosen = (candidates & 1) != 0 ? 1 : (candidates & 2) != 0 ? 2 : (candidates & 4) != 0 ? 4 : 8;
    }
    ram.actor_dir[object] = chosen;
    return chosen;
}

void update_ghost_stage(Ram &ram, const Tables &t) {
    const unsigned player = ram.current_player;
    std::uint8_t stage = 4;
    std::uint8_t code = 5;
    if (ram_at(ram, static_cast<std::uint16_t>(0x3E + player)) == 0) {                    // DotsEatenHi,Y
        const std::uint8_t dots = ram_at(ram, static_cast<std::uint16_t>(0x3C + player)); // DotsEatenLo,Y
        unsigned level = ram_at(ram, static_cast<std::uint16_t>(0x38 + player));          // LevelCount,Y
        if (level >= 0x0E) {
            level = 0x0E;
        }
        if (dots < stage_low(t, level)) {
            stage = 2;
            code = 2;
        } else if (dots < stage_high(t, level)) {
            stage = 3;
            code = 3;
        }
    }
    ram.ghost_speed_stage = stage;
    ram.var_007a = code;
}

bool add_score(Ram &ram) {
    std::uint8_t &carry_digit = ram.var_0078; // the carry between digits, 0 or 1
    carry_digit = 0;
    unsigned x = ram.current_player == 0 ? 0x2F : 0x4C; // the units digit in `score_line`
    for (unsigned y = 6; y-- > 0; --x) {
        // decimal add: digit + carry + the digit to add (the digits are 0-9, so the result is at most 19)
        const unsigned digit = static_cast<unsigned>(ram.score_line[x] & 0x0F) + carry_digit + ram.score_add[y];
        const unsigned tens = digit >= 10 ? 1 : 0;
        const std::uint8_t ones = static_cast<std::uint8_t>(digit % 10);
        carry_digit = static_cast<std::uint8_t>(tens);
        std::uint8_t code = static_cast<std::uint8_t>(0x10 | ones);
        if (code == 0x10) { // a zero digit
            if (y == 0) {
                code = 0; // the leftmost digit is blank
            } else if (ram.score_line[x - 1] == 0 && carry_digit == 0) {
                code = 0; // blank while the digits to the left are blank and nothing carries
            }
        }
        ram.score_line[x] = code;
    }
    for (unsigned i = 0; i < 6; ++i) {
        ram.score_add[i] = 0;
    }
    const unsigned player = ram.current_player;
    if (ram.extra_life_awarded[player] != 0) {
        return false;
    }
    const std::uint8_t digit = player == 0 ? ram.score_line[0x2B] : ram.score_line[0x48]; // the ten-thousands digit
    if (digit == 0) {
        return false;
    }
    ++ram.extra_life_awarded[player];
    ++ram.player_lives[player];
    ram.var_00e8 = 0x79;
    ram.var_00e9 = 0;
    return true;
}

void draw_lives(Ram &ram) {
    constexpr unsigned kFirst = 0x374, kSecond = 0x376, kThird = 0x378; // icon positions in `screen_buf`
    const std::uint8_t icon = kGlyphLife;
    const std::uint8_t lives = ram.player_lives[ram.current_player];
    if (lives == 3) {
        ram.screen_buf[kThird] = icon;
        ram.screen_buf[kSecond] = icon;
        ram.screen_buf[kFirst] = icon;
    } else if (lives == 2) {
        ram.screen_buf[kThird] = 0;
        ram.screen_buf[kSecond] = icon;
        ram.screen_buf[kFirst] = icon;
    } else if (lives == 1) {
        ram.screen_buf[kThird] = 0;
        ram.screen_buf[kSecond] = 0;
        ram.screen_buf[kFirst] = icon;
    } else {
        ram.screen_buf[kFirst] = 0;
        ram.screen_buf[kSecond] = 0;
        ram.screen_buf[kThird] = 0;
    }
}

void add_score_full(Ram &ram) {
    if (add_score(ram)) {
        draw_lives(ram);
    }
}

void clear_sprite_edges(Ram &ram) {
    std::uint8_t &low = ram_at(ram, 0x46);
    const std::uint8_t high = ram_at(ram, 0x47);
    const auto at = [&](unsigned offset) -> std::uint8_t & {
        return ram_at(ram, static_cast<std::uint16_t>((static_cast<unsigned>(high) << 8 | low) + offset));
    };
    at(0x11) = 0;
    at(0x10) = 0;
    clear_below_sprite(ram);
}

void clear_below_sprite(Ram &ram) {
    std::uint8_t &low = ram_at(ram, 0x46);
    const std::uint8_t high = ram_at(ram, 0x47);
    const auto at = [&]() -> std::uint8_t & {
        return ram_at(ram, static_cast<std::uint16_t>(static_cast<unsigned>(high) << 8 | low));
    };
    --low;
    at() = 0;
    --low;
    at() = 0;
}

void copy_master_to_screen(Ram &ram) {
    for (unsigned i = 0; i < sizeof ram.screen_buf; ++i) {
        ram.screen_buf[i] = ram.maze_master[i];
    }
}

void save_screen_to_backup_a(Ram &ram) {
    for (unsigned i = 0; i < sizeof ram.screen_buf; ++i) {
        ram.backup_a[i] = ram.screen_buf[i];
    }
}

void save_screen_to_backup_b(Ram &ram) {
    for (unsigned i = 0; i < sizeof ram.screen_buf; ++i) {
        ram.backup_b[i] = ram.screen_buf[i];
    }
}

void restore_screen_from_backup_a(Ram &ram) {
    for (unsigned i = 0; i < sizeof ram.screen_buf; ++i) {
        ram.screen_buf[i] = ram.backup_a[i];
    }
}

void restore_screen_from_backup_b(Ram &ram) {
    for (unsigned i = 0; i < sizeof ram.screen_buf; ++i) {
        ram.screen_buf[i] = ram.backup_b[i];
    }
}

void clear_sprite_memory(Ram &ram) {
    for (unsigned i = 0; i < 0x500; ++i) {
        ram_at(ram, static_cast<std::uint16_t>(0x2300 + i)) = 0;
    }
}

void copy_palette(Ram &ram, const Tables &t) {
    for (unsigned i = 8; i-- > 0;) {
        ram_at(ram, static_cast<std::uint16_t>(0x08 + i)) = palette_colour(t, i);
    }
}

void set_display_list_blank(Ram &ram, Output &out) {
    ram_at(ram, 0x05) = 0x5F; // SDLSTL
    write_register(out, 0xD402, 0x5F);
    ram_at(ram, 0x06) = 0x86; // SDLSTH
    write_register(out, 0xD403, 0x86);
}

} // namespace pm::common
