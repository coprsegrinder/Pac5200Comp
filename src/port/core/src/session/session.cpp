#include "pm/session/session.hpp"

#include "pm/ram_access.hpp"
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

void update_high_score(Ram &ram, unsigned x) {
    for (unsigned y = 0; y < kScoreDigits; ++y) {
        const std::uint8_t mine = ram_at(ram, static_cast<std::uint16_t>(0x2000 + x + y));
        const std::uint8_t high = ram.score_line[kHighScoreOffset + y];
        if (mine < high) {
            return;
        }
        if (mine > high) {
            for (unsigned k = y; k < kScoreDigits; ++k) {
                ram.score_line[kHighScoreOffset + k] = ram_at(ram, static_cast<std::uint16_t>(0x2000 + x + k));
            }
            return;
        }
    }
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

} // namespace pm::session
