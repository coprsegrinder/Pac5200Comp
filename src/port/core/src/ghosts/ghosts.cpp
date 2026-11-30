#include "pm/ghosts/ghosts.hpp"

#include "pm/common/lowlevel.hpp"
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

} // namespace pm::ghosts
