#include "pm/player/player.hpp"

#include "pm/common/lowlevel.hpp"
#include "pm/hardware.hpp"
#include "pm/ram_access.hpp"
#include "pm/types.hpp"

namespace pm::player {

namespace {

// Screen position of the four power pellets (Y, X) and their bit in `pellet_mask`: bit 0 top left, 1 top right,
// 2 bottom left, 3 bottom right.
struct PelletSpot {
    std::uint8_t y, x;
};
constexpr PelletSpot kPelletSpots[4] = {{0x3C, 0x3A}, {0x3C, 0xBE}, {0xA4, 0x3A}, {0xA4, 0xBE}};

constexpr std::uint8_t kDotPoints = 1; // `score_add[4]` is the tens digit: a dot is 10 points, a pellet 50
constexpr std::uint8_t kPelletPoints = 5;
constexpr std::uint8_t kEatPauseDot = 1;
constexpr std::uint8_t kEatPausePellet = 3;
constexpr std::uint8_t kFrightenedTicks = 0x3C;
constexpr unsigned kLastFrightenedLevel = 0x12;
constexpr std::uint8_t kPlayerTilesOffsetX = 0x0B; // the player's X / 4 minus this is the column of the maze
constexpr std::uint8_t kPlayerTilesOffsetY = 4;    // the player's Y / 8 minus this is the row of the maze
constexpr std::uint8_t kLastDotCount = 4;          // low byte of the dots eaten when `dots_eaten_hi` is not zero (260)

// The pointer the ROM keeps in `$5E/$5F` and its offset: the address of the maze cell under the player.
struct CellRef {
    std::uint16_t base;
    std::uint8_t column;
};

std::uint8_t &cell(Ram &ram, const CellRef &c) { return ram_at(ram, static_cast<std::uint16_t>(c.base + c.column)); }

// `$9277`: counts the dot; the board is cleared with the 260th (`dots_eaten_hi` not zero and the low byte 4).
void count_dot(Ram &ram) {
    const unsigned player = ram.current_player;
    ++ram.dots_eaten_lo[player];
    if (ram.dots_eaten_lo[player] == 0) {
        ++ram.dots_eaten_hi[player];
    }
    if (ram.dots_eaten_hi[player] != 0 && ram.dots_eaten_lo[player] == kLastDotCount) {
        ram.board_cleared = 1;
    }
}

// `$933A`: frightens the ghosts that are not already (bit 6 of the mode set marks the ones that are skipped) and turns
// the ones in the maze around.
void frighten_ghosts(Ram &ram, const Tables &t) {
    for (unsigned object = kGhostCount; object-- > 0;) {
        if ((ram.ghost_mode[object] & 0x40) != 0) {
            continue;
        }
        ram.ghost_mode[object] = static_cast<std::uint8_t>(ram.ghost_mode[object] | ghost_mode::kFrightenedBit);
        const std::uint8_t shifted = static_cast<std::uint8_t>(ram.ghost_mode[object] >> 3);
        if ((ram.ghost_mode[object] & 0x04) != 0) {
            continue; // the carry of the third shift
        }
        // `and #$3B` of the shifted mode: always non-zero here, because the frightened bit shifts to bit 4
        if ((shifted & 0x3B) == 0) {
            continue;
        }
        ram.actor_dir[object] = reverse_direction(t, ram.actor_dir[object]);
    }
}

} // namespace

void eat_dot(Ram &ram, const Tables &t) {
    const std::uint8_t x = ram.actor_x[kPlayerObject];
    const std::uint8_t y = ram.actor_y[kPlayerObject];
    if ((x & 0x03) != 0x02 || (y & 0x07) != 0x04) {
        return;
    }
    const std::uint8_t row = static_cast<std::uint8_t>((y >> 3) - kPlayerTilesOffsetY);
    const std::uint8_t low = row_address_low(t, row);
    const std::uint8_t high = row_address_high(t, row);
    ram_at(ram, 0x5E) = low;
    ram_at(ram, 0x5F) = high;
    const CellRef ref = {static_cast<std::uint16_t>(high << 8 | low),
                         static_cast<std::uint8_t>((x >> 2) - kPlayerTilesOffsetX)};

    if (cell(ram, ref) == kGlyphDot) {
        ram.score_add[4] = kDotPoints;
        cell(ram, ref) = kGlyphEmpty;
        common::add_score_full(ram);
        ram.var_00d2 = 1;
        ram.eat_pause = kEatPauseDot;
        ram.var_00d3 = 0;
        ram.var_00d4 = ram.var_00d4 == 0 ? 1 : 0; // alternates: the two eating sounds
        count_dot(ram);
        return;
    }

    // not a dot: a power pellet when the player stands on a pellet position whose bit is still set
    ram.var_00e4 = ref.column;
    const unsigned player = ram.current_player;
    ram.decode_temp = ram.pellet_mask[player];
    std::uint8_t bit = 1;
    bool found = false;
    for (const PelletSpot &spot : kPelletSpots) {
        if ((ram.decode_temp & bit) != 0 && y == spot.y && x == spot.x) {
            found = true;
            break;
        }
        bit = static_cast<std::uint8_t>(bit << 1);
    }
    if (!found) {
        return;
    }
    ram.pellet_mask[player] = static_cast<std::uint8_t>((bit ^ 0x0F) & ram.decode_temp);
    ram.score_add[4] = kPelletPoints;
    cell(ram, {ref.base, ram.var_00e4}) = kGlyphEmpty;
    ram.eat_pause = kEatPausePellet;
    common::add_score_full(ram);
    ram.var_00da = 1;
    ram.eaten_count = 0xFF;
    const unsigned level = ram.level_count[player] >= 0x13 ? kLastFrightenedLevel : ram.level_count[player];
    ram.frightened_time = frightened_seconds(t, level);
    ram.frightened_tick = kFrightenedTicks;
    frighten_ghosts(ram, t);
    count_dot(ram);
}

namespace {

// A pot below this value is "left/up", from the upper limit "right/down" (`$7006`, `$701B`).
constexpr std::uint8_t kPotHigh = 0xA0;
constexpr std::uint8_t kPotLow = 0x40;
constexpr std::uint8_t kPotMargin = 5;
constexpr std::uint8_t kPotMirror = 0xC8;

// `$7000-$7067`: one pot pair axis into two flags (`high_flag` for the upper range, `low_flag` for the lower) and the
// bits of `var_00ef`.
void decode_pot(Ram &ram, std::uint8_t pot, unsigned high_flag, unsigned low_flag) {
    if (pot >= kPotHigh) {
        ram.stick_flags[high_flag] = 0xFF;
        ram.stick_flags[low_flag] = 0x00;
        ram.var_00ef = static_cast<std::uint8_t>(ram.var_00ef | 0xC0);
    } else if (pot < kPotLow) {
        ram.stick_flags[low_flag] = 0xFF;
        ram.stick_flags[high_flag] = 0x00;
        ram.var_00ef = static_cast<std::uint8_t>(ram.var_00ef | 0x30);
    } else {
        ram.stick_flags[high_flag] = 0x00;
        ram.stick_flags[low_flag] = 0x00;
    }
}

bool negative(std::uint8_t v) { return (v & 0x80) != 0; }

// The decision of `$7070-$7098`, `$7098-$70BD`, `$70C2-$70E7` and `$70EC-$7107`: `a` is compared with `b`.
// `a < b`: the value a+5 decides (below b: `less_result`, else the tie rule); `a >= b`: a-5 decides (at least b:
// `more_result`, else the tie rule).
std::uint8_t decide(std::uint8_t a, std::uint8_t b, std::uint8_t less_result, std::uint8_t more_result,
                    std::uint8_t tie_previous, std::uint8_t tie_yes, std::uint8_t tie_no, std::uint8_t previous) {
    if (a < b) {
        if (static_cast<std::uint8_t>(a + kPotMargin) < b) {
            return less_result;
        }
    } else if (static_cast<std::uint8_t>(a - kPotMargin) >= b) {
        return more_result;
    }
    return previous == tie_previous ? tie_yes : tie_no;
}

// `$7068-$712D`: the requested direction from the stick flags and the pots `p0` (`$11 + 2 x player`) and `p1`.
std::uint8_t choose_direction(const Ram &ram, std::uint8_t p0, std::uint8_t p1) {
    const std::uint8_t previous = ram.prev_request;
    const bool p1_low = negative(ram.stick_flags[0]);  // p1 < $40
    const bool p1_high = negative(ram.stick_flags[1]); // p1 >= $A0
    const bool p0_high = negative(ram.stick_flags[2]);
    const bool p0_low = negative(ram.stick_flags[3]);
    if (p1_low) {
        if (p0_low) {
            // both low: left (4) or up (1) by the larger pot; a tie inside the margin keeps up unless up was requested
            if (p1 < p0) {
                return static_cast<std::uint8_t>(p0 - kPotMargin) >= p1 ? 1 : (previous == 1 ? 4 : 1);
            }
            return static_cast<std::uint8_t>(p1 - kPotMargin) >= p0 ? 4 : (previous == 1 ? 4 : 1);
        }
        if (p0_high) {
            return decide(static_cast<std::uint8_t>(kPotMirror - p1), p0, 8, 1, 1, 8, 1, previous);
        }
        return 1;
    }
    if (p1_high) {
        if (p0_low) {
            return decide(static_cast<std::uint8_t>(kPotMirror - p0), p1, 2, 4, 2, 4, 2, previous);
        }
        if (p0_high) {
            return decide(p1, p0, 8, 2, 2, 8, 2, previous);
        }
        return 2;
    }
    if (p0_high) {
        return 8;
    }
    if (p0_low) {
        return 4;
    }
    return 0;
}

} // namespace

void move_player(Ram &ram, const Tables &t) {
    const unsigned pot = static_cast<unsigned>(ram.current_player) * 2;
    const std::uint8_t p0 = ram_at(ram, static_cast<std::uint16_t>(0x11 + pot));
    const std::uint8_t p1 = ram_at(ram, static_cast<std::uint16_t>(0x12 + pot));
    decode_pot(ram, p0, 2, 3);
    decode_pot(ram, p1, 1, 0);
    const std::uint8_t request = choose_direction(ram, p0, p1);
    ram.requested_dir = request;
    ram.prev_request = request;

    if (negative(ram.var_0088)) {
        return;
    }
    ram.var_00e3 = 1;
    if (ram.eat_pause != 0) {
        --ram.eat_pause;
        return;
    }
    const unsigned speed_index = ram.frightened_time != 0 ? 6 : 5; // `round_params`: the player's speeds
    const common::SpeedResult speed = common::speed_step(ram, t, kPlayerObject, speed_index);
    if (speed.negative) {
        return;
    }
    ram.steps_left = speed.y;
    do {
        std::uint8_t &direction = ram.actor_dir[kPlayerObject];
        if (common::junction_directions(ram, t, kPlayerObject) != 0) {
            // at a junction: turn to the requested direction when it is open, and keep a reversal quiet
            if (ram.requested_dir != 0 && ram.requested_dir != direction &&
                (ram.requested_dir & ram.decode_temp) != 0) {
                const std::uint8_t both = static_cast<std::uint8_t>(ram.requested_dir | direction);
                if (both != 0x0C && both != 0x03) {
                    ram_at(ram, 0x86) = 2; // a turn that is not a reversal
                }
                direction = ram.requested_dir;
            }
            if ((direction & ram.decode_temp) == 0) {
                ram.var_00e3 = 0; // blocked: the player stands still
                return;
            }
        } else {
            // between junctions: only a reversal is accepted
            const std::uint8_t both = static_cast<std::uint8_t>(ram.requested_dir | direction);
            if (both == 0x0C || both == 0x03) {
                direction = ram.requested_dir;
            }
        }
        common::step_object(ram, kPlayerObject);
        eat_dot(ram, t);
        --ram.steps_left;
    } while ((ram.steps_left & 0x80) == 0);
}

void draw_player(Ram &ram, const Tables &t, Output &out) {
    constexpr std::uint8_t kClosedOffset = 0;   // image 0 of the pointer: the mouth closed
    constexpr std::uint8_t kStillOffset = 0x0A; // the standing player's image
    unsigned pointer_index = 0;                 // index into the pointer table, 2 per direction
    unsigned image_offset = kClosedOffset;
    bool known_direction = true;
    switch (ram.actor_dir[kPlayerObject]) {
    case dir::kUp:
        pointer_index = 6;
        break;
    case dir::kDown:
        pointer_index = 8;
        break;
    case dir::kLeft:
        pointer_index = 4;
        break;
    case dir::kRight:
        pointer_index = 2;
        break;
    default:
        known_direction = false;
        break;
    }
    if (known_direction) {
        if (ram.var_00e3 == 0) {
            image_offset = kStillOffset;
        } else if (ram.var_0089 == 0) {
            ++ram.var_0089;
            pointer_index = 0;
        } else {
            const unsigned frame = static_cast<unsigned>(ram.var_0089) - 1;
            image_offset = mouth_offset(t, frame);
            if (frame == 2) {
                ram.var_0089 = 0xFF;
            }
            ++ram.var_0089;
        }
    } else {
        pointer_index = 0;
    }
    const std::uint16_t source = static_cast<std::uint16_t>(
        table_word(t, static_cast<std::uint16_t>(table::kPlayerImagePointers + pointer_index)) + image_offset);
    for (unsigned y = 10; y-- > 0;) {
        ram.block0400[3 + y] = t.at(static_cast<std::uint16_t>(source + y));
    }
    ram_at(ram, 0x44) = 0x00; // InPtr -> `$0400`
    ram_at(ram, 0x45) = 0x04;
    ram_at(ram, 0x47) = 0x23; // OutPtr -> page `$23`, row Y
    const unsigned x = ram.actor_x[kPlayerObject];
    write_register(out, hw::kHposm3, static_cast<std::uint8_t>(x));
    unsigned sum = x + 2;
    write_register(out, hw::kHposm2, static_cast<std::uint8_t>(sum));
    sum = sum % 256 + 2 + (sum >> 8);
    write_register(out, hw::kHposm1, static_cast<std::uint8_t>(sum));
    sum = sum % 256 + 2 + (sum >> 8);
    write_register(out, hw::kHposm0, static_cast<std::uint8_t>(sum));
    ram_at(ram, 0x46) = ram.actor_y[kPlayerObject];
    const std::uint16_t target = static_cast<std::uint16_t>(0x2300 | ram.actor_y[kPlayerObject]);
    for (unsigned y = 16; y-- > 0;) {
        ram_at(ram, static_cast<std::uint16_t>(target + y)) = ram.block0400[y];
    }
    common::clear_sprite_edges(ram);
}

} // namespace pm::player
