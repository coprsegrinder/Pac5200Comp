#include "pm/ghosts/ghosts.hpp"

#include "pm/common/lowlevel.hpp"
#include "pm/hardware.hpp"
#include "pm/ram_access.hpp"
#include "pm/sound/sound.hpp"
#include "pm/types.hpp"

namespace pm::ghosts {

namespace {

constexpr std::uint8_t kModeFrightenedNormal = ghost_mode::kFrightenedBit | ghost_mode::kNormal; // `$82`
constexpr std::uint8_t kTunnelRow = 0x74;
constexpr std::uint8_t kTunnelLeft = 0x52; // the tunnel is the part of the row with X below this or at kTunnelRight+
constexpr std::uint8_t kTunnelRight = 0xA7;
constexpr unsigned kSpeedTunnel = 0;     // index into `round_params`: the slow tunnel speed
constexpr unsigned kSpeedFrightened = 1; // the frightened speed
constexpr std::uint8_t kReturnSpeed = 8; // `$99B1`: the fastest table value
constexpr std::uint8_t kPassesPerSecond = 0x3C;
constexpr std::uint8_t kFarDistance = 0x50; // the fourth ghost chases the player only when farther than this

// The loop of `$9972`: `steps_left` holds the extra steps; each round steers at a junction and steps. The ROM
// decrements `steps_left` and loops while it is not negative.
void steer_and_step(Ram &ram, const Tables &t, unsigned object) {
    do {
        if (common::junction_directions(ram, t, object) != 0) {
            common::steer_ghost(ram, t, object);
        }
        common::step_object(ram, object);
        --ram.steps_left;
    } while ((ram.steps_left & 0x80) == 0);
}

std::uint8_t abs_difference(std::uint8_t a, std::uint8_t b) {
    return a >= b ? static_cast<std::uint8_t>(a - b) : static_cast<std::uint8_t>(b - a);
}

// `$9ABC`: the ghost's target is the player's position.
void target_player(Ram &ram, unsigned object) {
    ram.ghost_target_x[object] = ram.actor_x[kPlayerObject];
    ram.ghost_target_y[object] = ram.actor_y[kPlayerObject];
}

// The reflection of the ghost's position over the player, clamped to the screen (`$9A57-$9A83`): the ROM computes
// 2 x player - ghost with the carry as an overflow test and substitutes `low` or `high`.
std::uint8_t reflect(std::uint8_t player, std::uint8_t ghost, std::uint8_t low, std::uint8_t high) {
    const unsigned sum =
        static_cast<unsigned>(static_cast<std::uint8_t>(player - ghost)) + player + (player >= ghost ? 1u : 0u);
    if (sum <= 0xFF) {
        return static_cast<std::uint8_t>(sum);
    }
    return player < ghost ? low : high;
}

} // namespace

void move_ghost(Ram &ram, const Tables &t, unsigned object) {
    const std::uint8_t mode = ram.ghost_mode[object];
    if (mode != ghost_mode::kNormal && mode != kModeFrightenedNormal) {
        return;
    }
    unsigned speed_index = 0;
    const bool in_tunnel =
        ram.actor_y[object] == kTunnelRow && (ram.actor_x[object] >= kTunnelRight || ram.actor_x[object] < kTunnelLeft);
    if (in_tunnel) {
        speed_index = kSpeedTunnel;
    } else if ((mode & ghost_mode::kFrightenedBit) != 0) {
        speed_index = kSpeedFrightened;
    } else {
        speed_index = ram.ghost_speed_stage;
    }
    const common::SpeedResult speed = common::speed_step(ram, t, object, speed_index);
    if (speed.negative) {
        return; // a negative speed with a carry: skip this pass
    }
    ram.steps_left = speed.y;
    steer_and_step(ram, t, object);
}

void move_ghost_to_target(Ram &ram, const Tables &t, unsigned object) {
    ram.var_00e4 = kReturnSpeed;
    const common::SpeedResult speed = common::speed_accumulate(ram, t, object, kReturnSpeed, ram.var_00e4);
    ram.steps_left = speed.y;
    // the ROM tests the position before every round, the vertical coordinate first
    while (ram.actor_y[object] != ram.ghost_target_y[object] || ram.actor_x[object] != ram.ghost_target_x[object]) {
        if (common::junction_directions(ram, t, object) != 0) {
            common::steer_ghost(ram, t, object);
        }
        common::step_object(ram, object);
        --ram.steps_left;
        if ((ram.steps_left & 0x80) != 0) {
            break;
        }
    }
}

void update_phase(Ram &ram, const Tables &t) {
    if ((ram.schedule_second & 0x80) != 0) {
        return;
    }
    ++ram.schedule_tick;
    if (ram.schedule_tick != kPassesPerSecond) {
        return;
    }
    ram.schedule_tick = 0;
    ++ram.schedule_second;
    const std::uint8_t second = ram.schedule_second;
    const unsigned level_class = ram.level_class;
    // groups 0-2 of the table: a scatter phase starts; groups 3-6: a chase phase starts
    for (unsigned group = 0; group < 3; ++group) {
        if (second == phase_second(t, group, level_class)) {
            ram.phase_flag = 0;
            return;
        }
    }
    for (unsigned group = 3; group < 7; ++group) {
        if (second == phase_second(t, group, level_class)) {
            ram.phase_flag = 1;
            for (unsigned object = kGhostCount; object-- > 0;) {
                if (ram.ghost_mode[object] == ghost_mode::kNormal) {
                    ram.actor_dir[object] = reverse_direction(t, ram.actor_dir[object]);
                }
            }
            return;
        }
    }
}

void update_ghost_targets(Ram &ram, const Tables &t, std::uint8_t random) {
    if ((ram.pass_counter & 1) != 0) {
        return;
    }
    const unsigned object = (ram.pass_counter & 7u) >> 1;
    const std::uint8_t mode = ram.ghost_mode[object];
    if (mode == kModeFrightenedNormal) {
        target_player(ram, object); // `$9A14`
        return;
    }
    if (mode != ghost_mode::kNormal) {
        return;
    }
    if (ram.phase_flag == 0) { // scatter: the ghost's own corner
        ram.ghost_target_x[object] = ghost_corner(t, object * 2);
        ram.ghost_target_y[object] = ghost_corner(t, object * 2 + 1);
        return;
    }
    const std::uint8_t player_x = ram.actor_x[kPlayerObject];
    const std::uint8_t player_y = ram.actor_y[kPlayerObject];
    if (object == 3) { // chases when far from the player, else a random position
        if (abs_difference(ram.actor_y[3], player_y) >= kFarDistance ||
            abs_difference(ram.actor_x[3], player_x) >= kFarDistance) {
            target_player(ram, 3);
            return;
        }
        ram.ghost_target_x[3] = random;
        ram.ghost_target_y[3] = random_target_y(t, random);
    } else if (object == 2) { // the reflection of its own position over the player's
        ram.ghost_target_x[2] = reflect(player_x, ram.actor_x[2], 0x2A, 0xBE);
        ram.ghost_target_y[2] = reflect(player_y, ram.actor_y[2], 0x3C, 0xC0);
    } else if (object == 1) { // 24 pixels ahead of the player in his direction
        const std::uint8_t direction = ram.actor_dir[kPlayerObject];
        constexpr std::uint8_t kAhead = 0x18;
        if ((direction & dir::kUp) != 0) {
            ram.ghost_target_y[1] = static_cast<std::uint8_t>(player_y - kAhead);
            ram.ghost_target_x[1] = player_x;
        } else if ((direction & dir::kDown) != 0) {
            ram.ghost_target_y[1] = static_cast<std::uint8_t>(player_y + kAhead);
            ram.ghost_target_x[1] = player_x;
        } else if ((direction & dir::kLeft) != 0) {
            ram.ghost_target_x[1] = static_cast<std::uint8_t>(player_x - kAhead);
            ram.ghost_target_y[1] = player_y;
        } else if ((direction & dir::kRight) != 0) {
            ram.ghost_target_x[1] = static_cast<std::uint8_t>(player_x + kAhead);
            ram.ghost_target_y[1] = player_y;
        }
    } else { // the first ghost always chases the player
        target_player(ram, 0);
    }
}

namespace {

constexpr std::uint8_t kEyesBit = 0x40;      // `ghost_mode` bit 6: the eyes, a ghost that was eaten
constexpr std::uint8_t kDoorColumn = 0x7C;   // X of the house door
constexpr std::uint8_t kDoorRow = 0x64;      // Y of the door; ghosts leave the house upward to it
constexpr std::uint8_t kHouseRow = 0x74;     // Y of the house's middle row
constexpr std::uint8_t kModeEyesHome = 0x44; // the eyes have arrived at the door
constexpr std::uint8_t kPaletteShadow = 0x08;

// `$964E`: sets the direction; the eyes are moved to their target, the others stepped.
void house_move(Ram &ram, const Tables &t, unsigned object, std::uint8_t direction) {
    ram.actor_dir[object] = direction;
    if ((ram.ghost_mode[object] & kEyesBit) != 0) {
        move_ghost_to_target(ram, t, object);
    } else {
        common::step_object(ram, object);
    }
}

// `$965B`: the ghost is home: its mode keeps the low nibble and its colour is restored.
void restore_ghost(Ram &ram, const Tables &t, unsigned object) {
    ram.ghost_mode[object] = static_cast<std::uint8_t>(ram.ghost_mode[object] & 0x0F);
    ram_at(ram, static_cast<std::uint16_t>(kPaletteShadow + object)) = palette_colour(t, object);
}

// `$96DC`: a ghost waiting in the house bounces between rows `$70` and `$78`, two steps a pass.
void bounce_in_house(Ram &ram, unsigned object) {
    if (ram.actor_dir[object] == dir::kUp) {
        if (ram.actor_y[object] == 0x70) {
            ram.actor_dir[object] = dir::kDown;
        }
    } else if (ram.actor_y[object] == 0x78) {
        ram.actor_dir[object] = dir::kUp;
    }
    common::step_object(ram, object);
    common::step_object(ram, object);
}

// The three ways out of the house, by ghost: ghost 3 walks left to the door, ghost 2 right, the others are there.
void leave_house(Ram &ram, const Tables &t, unsigned object) {
    if (object == 3) {
        house_exit_left(ram, t, 3);
    } else if (object == 2) {
        house_exit_right(ram, t, 2);
    } else {
        house_exit(ram, t, object);
    }
}

} // namespace

void house_exit(Ram &ram, const Tables &t, unsigned object) {
    if (ram.actor_y[object] == kDoorRow) {
        const std::uint8_t mode =
            static_cast<std::uint8_t>((ram.ghost_mode[object] & ghost_mode::kFrightenedBit) | ghost_mode::kNormal);
        ram.actor_dir[object] = (mode & ghost_mode::kFrightenedBit) != 0 ? dir::kRight : dir::kLeft;
        ram.ghost_mode[object] = mode;
        return;
    }
    house_move(ram, t, object, dir::kUp);
}

void house_exit_right(Ram &ram, const Tables &t, unsigned object) {
    if (ram.actor_x[object] == kDoorColumn) {
        house_exit(ram, t, object);
    } else {
        house_move(ram, t, object, dir::kRight);
    }
}

void house_exit_left(Ram &ram, const Tables &t, unsigned object) {
    if (ram.actor_x[object] == kDoorColumn) {
        house_exit(ram, t, object);
    } else {
        house_move(ram, t, object, dir::kLeft);
    }
}

void eyes_return(Ram &ram, const Tables &t, unsigned object) {
    if (ram.actor_y[object] != kHouseRow) {
        ram.ghost_target_y[object] = kHouseRow;
        house_move(ram, t, object, dir::kDown);
        return;
    }
    if (object == 2) {
        ram.ghost_target_x[2] = 0x70;
        if (ram.actor_x[2] != 0x70) {
            house_move(ram, t, 2, dir::kLeft);
            return;
        }
    } else if (object == 3) {
        ram.ghost_target_x[3] = 0x88;
        if (ram.actor_x[3] != 0x88) {
            house_move(ram, t, 3, dir::kRight);
            return;
        }
    }
    restore_ghost(ram, t, object);
}

void release_ghosts(Ram &ram, const Tables &t) {
    for (unsigned object = 1; object < kGhostCount; ++object) {
        if ((ram.ghost_mode[object] & 0x7F) != 0) {
            continue;
        }
        std::uint8_t &wait = ram_at(ram, static_cast<std::uint16_t>(0xA8 + object));
        if (wait != 0) {
            --wait;
            bounce_in_house(ram, object);
        } else {
            leave_house(ram, t, object);
        }
    }
}

void update_ghost_states(Ram &ram, const Tables &t, Output &out) {
    ram.var_00d0 = 0;
    for (unsigned object = kGhostCount; object-- > 0;) {
        const std::uint8_t mode = ram.ghost_mode[object];
        if (mode == kModeEyesHome || (mode & kEyesBit) == 0 || object == ram.eaten_ghost) {
            continue;
        }
        ++ram.var_00d0;
        if (ram.actor_x[object] == kDoorColumn && ram.actor_y[object] == kDoorRow) {
            if (ram.actor_dir[object] != dir::kUp) {
                ram.ghost_mode[object] = kModeEyesHome; // arrived (an upward ghost first turns left and goes on)
                continue;
            }
            ram.actor_dir[object] = dir::kLeft;
        }
        ram.ghost_target_x[object] = kDoorColumn;
        ram.ghost_target_y[object] = kDoorRow;
        move_ghost_to_target(ram, t, object);
    }
    if (ram.var_00d0 == 0) {
        ram.var_00d1 = 0;
    } else if (ram.var_00c3 == 0) {
        sound::eyes_sound(ram, out);
    }
    for (unsigned object = kGhostCount; object-- > 0;) {
        if ((ram.ghost_mode[object] & 0x04) == 0) {
            continue;
        }
        if ((ram.ghost_mode[object] & kEyesBit) != 0) {
            eyes_return(ram, t, object);
        } else if ((ram.pass_counter & 3) == 0) {
            leave_house(ram, t, object);
        }
    }
}

void blink_pellets(Ram &ram) {
    constexpr std::uint16_t kSpot[4] = {0x7B, 0x9C, 0x283, 0x2A4}; // `screen_buf` offsets of the four pellets
    const unsigned phase = ram.pass_counter & 0x0F;
    if (phase == 0) {
        draw_pellets(ram);
    } else if (phase == 8) {
        for (const std::uint16_t spot : kSpot) {
            ram.screen_buf[spot] = kGlyphEmpty;
        }
    }
}

void update_bonus(Ram &ram, const Tables &t) {
    constexpr unsigned kShown = 0x1F3; // `screen_buf` offsets of the two bonus glyphs, and of the five score cells
    constexpr unsigned kScoreCells = 0x1F1;
    if (ram.var_007f != 0) { // the score of a caught bonus is displayed
        if (ram.var_0080 != 0) {
            --ram.var_0080;
            return;
        }
        ram.var_007f = 0;
        for (unsigned i = 0; i < 5; ++i) {
            ram.screen_buf[kScoreCells + i] = 0;
        }
        return;
    }
    if (ram.var_007d == 0) { // not shown: appears after 80 and 160 dots
        const unsigned player = ram.current_player;
        const std::uint8_t dots = ram.dots_eaten_lo[player];
        std::uint8_t &appeared = ram_at(ram, static_cast<std::uint16_t>(0x48 + player));
        if (appeared == 0) {
            if (dots != 80 && dots != 160) {
                return;
            }
        } else if (appeared == 1) {
            if (dots != 160) {
                return;
            }
        } else {
            return;
        }
        ++appeared;
        const unsigned level = ram.level_count[player] >= 0x0C ? 0x0C : ram.level_count[player];
        ram.screen_buf[kShown] = bonus_glyph(t, level);
        ram.screen_buf[kShown + 1] = static_cast<std::uint8_t>(bonus_glyph(t, level) + 1);
        ram.var_007d = 1;
        ram.var_007b = 0xC0;
        ram.var_007c = 2;
        return;
    }
    if (ram.var_007c == 0 && ram.var_007b == 0) { // shown long enough
        ram.screen_buf[kShown] = 0;
        ram.screen_buf[kShown + 1] = 0;
        ram.var_007d = 0;
        return;
    }
    --ram.var_007b;
    if (ram.var_007b == 0) {
        --ram.var_007c;
    }
}

void draw_ghosts(Ram &ram, const Tables &t, Output &out) {
    constexpr std::uint8_t kFrightenedImage = 0x28;
    constexpr std::uint8_t kEyesImage = 0x32;
    for (unsigned object = kGhostCount; object-- > 0;) {
        std::uint8_t image = 0;
        switch (ram.actor_dir[object]) {
        case dir::kUp:
            image = 0x00;
            break;
        case dir::kDown:
            image = 0x0A;
            break;
        case dir::kLeft:
            image = 0x14;
            break;
        case dir::kRight:
            image = 0x1E;
            break;
        default:
            continue;
        }
        const std::uint8_t mode = ram.ghost_mode[object];
        if ((mode & ghost_mode::kFrightenedBit) != 0) {
            image = kFrightenedImage;
        }
        std::uint8_t pattern = 0;
        if ((mode & kEyesBit) != 0) {
            image = kEyesImage;
        } else {
            pattern = ram.var_008d != 0 ? 0xAA : 0x54;
        }
        ram.block0400[0x1C] = pattern;
        const std::uint16_t source = static_cast<std::uint16_t>(table::kGhostImages + image);
        for (unsigned y = 10; y-- > 0;) {
            ram.block0400[0x12 + y] = t.at(static_cast<std::uint16_t>(source + y));
        }
        ram_at(ram, 0x44) = 0x10; // InPtr -> `$0410`
        ram_at(ram, 0x45) = 0x04;
        write_register(out, static_cast<std::uint16_t>(hw::kHposp0 + object), ram.actor_x[object]);
        const std::uint8_t page = static_cast<std::uint8_t>(0x24 + object);
        ram_at(ram, 0x47) = page;
        ram_at(ram, 0x46) = ram.actor_y[object];
        const std::uint16_t target = static_cast<std::uint16_t>(page << 8 | ram.actor_y[object]);
        for (unsigned y = 16; y-- > 0;) {
            ram_at(ram, static_cast<std::uint16_t>(target + y)) = ram.block0400[0x10 + y];
        }
        common::clear_sprite_edges(ram);
    }
}

void toggle_ghost_flash(Ram &ram) {
    if ((ram.pass_counter & 0x0F) == 0) {
        ram.var_008d = ram.var_008d != 0 ? 0 : 1;
    }
}

void draw_pellets(Ram &ram) {
    constexpr std::uint16_t kSpot[4] = {0x7B, 0x9C, 0x283, 0x2A4};
    ram.decode_temp = ram.pellet_mask[ram.current_player];
    for (unsigned i = 0; i < 4; ++i) {
        if ((ram.decode_temp & (1u << i)) != 0) {
            ram.screen_buf[kSpot[i]] = kGlyphPellet;
        }
    }
}

namespace {

// `$8FD2`: the frightened ghosts (mode bit 7) show colour `$84` on odd and `$0C` on even phases.
void flash_frightened(Ram &ram) {
    const std::uint8_t colour = (ram.var_00da & 1) != 0 ? 0x84 : 0x0C;
    for (unsigned object = kGhostCount; object-- > 0;) {
        if ((ram.ghost_mode[object] & ghost_mode::kFrightenedBit) != 0) {
            ram_at(ram, static_cast<std::uint16_t>(kPaletteShadow + object)) = colour;
        }
    }
}

} // namespace

void update_frightened(Ram &ram, const Tables &t, Output &out) {
    constexpr unsigned kLastLevel = 0x12;
    if (ram.var_00da == 0) { // no power pellet: the ordinary siren
        if (ram.var_00d0 == 0) {
            sound::siren_sound(ram, out);
        }
        return;
    }
    if (ram.var_00d0 == 0) {
        sound::power_pellet_sound(ram, out);
    }
    if (ram.frightened_time != 0) {
        --ram.frightened_tick;
        if (ram.frightened_tick == 0) {
            ram.frightened_tick = 0x3C;
            --ram.frightened_time;
        }
        flash_frightened(ram);
        return;
    }
    const unsigned level =
        ram.level_count[ram.current_player] >= 0x13 ? kLastLevel : ram.level_count[ram.current_player];
    if (t.at(static_cast<std::uint16_t>(table::kFlashPhases + level)) != ram.var_00da) {
        if (ram.var_00d9 == 0) {
            ++ram.var_00da;
            ram.var_00d9 = 0x18;
        }
        --ram.var_00d9;
        flash_frightened(ram);
        return;
    }
    // the end of the frightened time: colours back, modes back
    for (unsigned object = kGhostCount; object-- > 0;) {
        if ((ram.ghost_mode[object] & ghost_mode::kFrightenedBit) != 0) {
            ram_at(ram, static_cast<std::uint16_t>(kPaletteShadow + object)) = palette_colour(t, object);
        }
    }
    for (unsigned object = kGhostCount; object-- > 0;) {
        const std::uint8_t mode = ram.ghost_mode[object];
        if ((mode & ghost_mode::kFrightenedBit) == 0) {
            continue;
        }
        if (mode == 0x80) {
            ram.ghost_mode[object] = 0;
        } else if ((mode & 0xBB) != 0) {
            ram.ghost_mode[object] = ghost_mode::kNormal;
        }
    }
    ram.var_00da = 0;
    ram.var_00d9 = 0;
    ram.var_00c2 = 0;
}

} // namespace pm::ghosts
