#include "pm/main_loop/main_loop.hpp"

#include "pm/common/lowlevel.hpp"
#include "pm/death/death.hpp"
#include "pm/frontend/frontend.hpp"
#include "pm/ghosts/ghosts.hpp"
#include "pm/hardware.hpp"
#include "pm/player/player.hpp"
#include "pm/ram_access.hpp"
#include "pm/session/session.hpp"
#include "pm/sound/sound.hpp"
#include "pm/types.hpp"

namespace pm::main_loop {

namespace {

constexpr std::uint8_t kTunnelRow = 0x74;
constexpr std::uint8_t kTouchDistance = 5; // pixels: closer than this counts as a touch
constexpr std::uint8_t kModeEaten = 0x42;
constexpr std::uint8_t kEatenColour = 0xDC;
constexpr unsigned kLastBonusLevel = 0x0C;

std::uint8_t distance(std::uint8_t a, std::uint8_t b) {
    return a >= b ? static_cast<std::uint8_t>(a - b) : static_cast<std::uint8_t>(b - a);
}

// `$8805`: the start jingle: every fourth pass the next of 64 frequency pairs; at the 41st the sprites appear. Returns
// true when the jingle has ended (`var_0081` is `$40`) and the pass goes on at `$8835`.
bool start_jingle(Ram &ram, const Tables &t, Output &out) {
    if ((ram.pass_counter & 3) != 0) {
        return false;
    }
    const unsigned index = ram.var_0081;
    if (index == 0x40) {
        ++ram.var_0029;
        session::clear_bonus_cells(ram);
        return true;
    }
    write_register(out, hw::kAudf1, t.at(static_cast<std::uint16_t>(table::kFrequencyA + index)));
    write_register(out, hw::kAudf2, t.at(static_cast<std::uint16_t>(table::kFrequencyB + index)));
    write_register(out, hw::kAudc1, 0xA8);
    write_register(out, hw::kAudc2, 0xA4);
    ++ram.var_0081;
    if (index == 0x28) {
        session::show_start_sprites(ram, t, out);
    }
    return false;
}

// `$8C3B`: the board-clear sequence by `clear_phase`: 0 silence and wait, 1 hide the sprites and start flashing, 2
// flash the walls, 3 the intermission, 4 the next board.
StepResult board_clear(Ram &ram, const Tables &t, Output &out) {
    switch (ram.clear_phase) {
    case 0:
        sound::silence_sound(out);
        ram.var_0030 = 0x40;
        ++ram.clear_phase;
        return StepResult::kDone;
    case 1:
        if (ram.var_0030 != 0) {
            --ram.var_0030;
            return StepResult::kDone;
        }
        for (unsigned object = kGhostCount; object-- > 0;) {
            write_register(out, static_cast<std::uint16_t>(hw::kHposp0 + object), 0);
        }
        ram.color0 = 0x0C;
        ram.var_0031 = 7;
        ram.var_0030 = 0x10;
        ++ram.clear_phase;
        return StepResult::kDone;
    case 2:
        if (ram.var_0030 != 0) {
            --ram.var_0030;
            return StepResult::kDone;
        }
        --ram.var_0031;
        if (ram.var_0031 == 0) {
            ++ram.clear_phase;
            return StepResult::kDone;
        }
        ram.color0 = (ram.var_0031 & 1) != 0 ? 0x0C : 0x86;
        ram.var_0030 = 0x10;
        return StepResult::kDone;
    case 3:
        return StepResult::kIntermission;
    default:
        session::board_setup(ram, t, out);
        ++ram.player_lives[ram.current_player];
        ++ram.level_count[ram.current_player];
        session::draw_level_marks(ram, t);
        session::show_start_sprites(ram, t, out);
        ram.board_cleared = 0;
        ram.clear_phase = 0;
        ram.var_002c = 2;
        ram.player_switch_delay = 0x40;
        return StepResult::kDone;
    }
}

// `$88C9`: the player touches ghost `object`: a frightened one is eaten, any other kills the player.
bool touch_ghost(Ram &ram, const Tables &t, Output &out, unsigned object) {
    if ((ram.ghost_mode[object] & ghost_mode::kFrightenedBit) == 0) {
        ram.var_0088 = static_cast<std::uint8_t>(ram.var_0088 | 0x80); // `$898B`: the death begins
        sound::silence_sound(out);
        ram.ghost_freeze = 1;
        ram.death_phase = 1;
        ram.death_delay = 0x60;
        return false;
    }
    ram.ghost_mode[object] = kModeEaten;
    ram.eaten_ghost = static_cast<std::uint8_t>(object);
    ++ram.eaten_count;
    // the missiles move beside the ghost: the score sprite
    unsigned value = static_cast<std::uint8_t>(ram.actor_x[kPlayerObject] - 4);
    write_register(out, hw::kHposm3, static_cast<std::uint8_t>(value));
    unsigned carry = 0;
    for (unsigned y = 3; y-- > 0;) {
        const unsigned sum = value + 2 + carry;
        value = sum & 0xFF;
        carry = sum >> 8;
        write_register(out, static_cast<std::uint16_t>(hw::kHposm0 + y), static_cast<std::uint8_t>(value));
    }
    write_register(out, static_cast<std::uint16_t>(hw::kHposp0 + object), static_cast<std::uint8_t>(value + 2 + carry));
    ram.color3 = kEatenColour;
    ram_at(ram, static_cast<std::uint16_t>(0x08 + object)) = kEatenColour;
    // the row of the score sprite: two beside the player's, towards the ghost
    const std::uint8_t py = ram.actor_y[kPlayerObject];
    std::uint8_t row = py;
    if (py != ram.actor_y[object]) {
        row = static_cast<std::uint8_t>(py + (py < ram.actor_y[object] ? 0x02 : 0xFE));
    }
    ram_at(ram, 0x46) = row;
    ram_at(ram, 0x40) = row;
    ram_at(ram, 0x42) = row;
    ram_at(ram, 0x41) = 0x23;
    ram_at(ram, 0x47) = 0x23;
    common::clear_sprite_edges(ram);
    const std::uint8_t page = static_cast<std::uint8_t>(object + 0x23 + 1);
    ram_at(ram, 0x43) = page;
    ram_at(ram, 0x47) = page;
    ram_at(ram, 0x46) = static_cast<std::uint8_t>(ram.actor_y[object] - 2);
    const unsigned below = static_cast<unsigned>(page) << 8 | static_cast<std::uint8_t>(ram.actor_y[object] - 2);
    for (unsigned y = 0x15; y-- > 0;) {
        ram_at(ram, static_cast<std::uint16_t>(below + y)) = 0;
    }
    const std::uint16_t source =
        table_word(t, static_cast<std::uint16_t>(0x9D03 + static_cast<std::uint8_t>(ram.eaten_count * 2u)));
    ram_at(ram, 0x44) = static_cast<std::uint8_t>(source);
    ram_at(ram, 0x45) = static_cast<std::uint8_t>(source >> 8);
    for (unsigned y = 16; y-- > 0;) {
        ram_at(ram, static_cast<std::uint16_t>((0x2300u | row) + y)) = t.at(static_cast<std::uint16_t>(source + y));
        ram_at(ram, static_cast<std::uint16_t>((static_cast<unsigned>(page) << 8 | row) + y)) =
            t.at(static_cast<std::uint16_t>(0x9C46 + y));
    }
    ram_at(ram, static_cast<std::uint16_t>((0x2300u | row) + 0x11)) = 0;
    ram_at(ram, static_cast<std::uint16_t>((0x2300u | row) + 0x10)) = 0;
    write_register(out, hw::kAudc2, 0);
    ++ram.var_00c3;
    ram.var_00c5 = 0x84;
    ram.var_00c4 = 2;
    write_register(out, hw::kPrior, 0x14);
    if (ram.eaten_count == 0) {
        ram.score_add[3] = 2;
    } else if (ram.eaten_count == 1) {
        ram.score_add[3] = 4;
    } else if (ram.eaten_count == 2) {
        ram.score_add[3] = 8;
    } else {
        ram.score_add[2] = 1;
        ram.score_add[3] = 6;
    }
    common::add_score_full(ram);
    return true;
}

// `$899E`: the bonus symbol touched (M2PF bit 1): shows its score and adds it.
void check_bonus(Ram &ram, const Tables &t, const HardwareReads &reads, Output &out) {
    if ((reads.m2pf & 0x02) != 0) {
        const unsigned level = ram.level_count[ram.current_player] >= kLastBonusLevel
                                   ? kLastBonusLevel
                                   : ram.level_count[ram.current_player];
        const unsigned start = t.at(static_cast<std::uint16_t>(0x9D68 + level));
        for (unsigned y = 0; y < 5; ++y) {
            ram.screen_buf[0x1F1 + y] = t.at(static_cast<std::uint16_t>(0x9D40 + start + y));
        }
        ram.var_007f = 1;
        ram.var_0080 = 0x40;
        ram.var_007d = 0;
        ram.var_007b = 0;
        ram.var_007c = 0;
        ram.var_00d5 = 1;
        ram.var_00d6 = 0x78;
        ram.score_add[2] = t.at(static_cast<std::uint16_t>(0x9EC5 + level * 2));
        ram.score_add[3] = t.at(static_cast<std::uint16_t>(0x9EC5 + level * 2 + 1));
        common::add_score_full(ram);
    }
    write_register(out, hw::kHitclr, 0); // a strobe: the value written does not matter
}

// `$89FC`: one pass of the movement when nobody is dying: the timers, the sounds, the drawing, the moves.
void play_pass(Ram &ram, const Tables &t, const HardwareReads &reads, Output &out) {
    ghosts::update_frightened(ram, t, out);
    ghosts::update_phase(ram, t);
    sound::extra_life_jingle(ram, t, out);
    if (ram.var_00c3 != 0) {
        return;
    }
    sound::eating_sound(ram, t, out);
    sound::bonus_sound(ram, out);
    ghosts::toggle_ghost_flash(ram);
    ghosts::draw_ghosts(ram, t, out);
    player::draw_player(ram, t, out);
    player::move_player(ram, t);
    common::update_ghost_stage(ram, t);
    if ((ram.pass_counter & 3) == 0) {
        ghosts::release_ghosts(ram, t);
    }
    ghosts::update_ghost_targets(ram, t, reads.random);
    for (unsigned object = kGhostCount; object-- > 0;) {
        ghosts::move_ghost(ram, t, object);
    }
}

// `$885C`: the game in play.
void play(Ram &ram, const Tables &t, const HardwareReads &reads, Output &out) {
    ghosts::blink_pellets(ram);
    if (ram.death_phase != 0) {
        death::death_animation_step(ram, out);
        death::draw_death(ram, t);
        return;
    }
    if (ram.var_00c3 != 0) {
        sound::ghost_eaten_sound(ram, out);
        return;
    }
    ghosts::update_ghost_states(ram, t, out);
    ghosts::update_bonus(ram, t);
    if (ram.board_cleared == 0) {
        std::uint8_t mask = 1;
        for (unsigned object = 0; object < kGhostCount; ++object, mask = static_cast<std::uint8_t>(mask << 1)) {
            if ((ram.ghost_mode[object] & 0x40) != 0) {
                continue; // the eyes do not touch
            }
            if (reads.ghosts_pass && (ram.ghost_mode[object] & ghost_mode::kFrightenedBit) == 0) {
                continue; // testing aid: only blue ghosts can be touched
            }
            bool touch = false;
            if (ram.actor_y[kPlayerObject] == kTunnelRow && ram.actor_y[object] == kTunnelRow) {
                touch = distance(ram.actor_x[kPlayerObject], ram.actor_x[object]) < kTouchDistance;
            }
            if (!touch && (reads.m1pl & mask) != 0 && (reads.m2pl & mask) != 0) {
                touch = distance(ram.actor_y[kPlayerObject], ram.actor_y[object]) < kTouchDistance;
            }
            if (touch) {
                if (touch_ghost(ram, t, out, object)) {
                    return; // a ghost eaten: the ROM ends the step with a tail call to AddScore
                }
                break;
            }
        }
    }
    check_bonus(ram, t, reads, out);
    if (ram.death_phase == 0) {
        play_pass(ram, t, reads, out);
    }
}

} // namespace

StepResult game_step(Ram &ram, const Tables &t, const HardwareReads &reads, Output &out) {
    session::blink_player_label(ram);
    if (ram.var_0024 == 2) {
        ++ram.var_002a;
        ram.var_0024 = 0;
        session::draw_level_marks(ram, t);
        return StepResult::kDone;
    }
    if (ram.var_0028 != 0) {
        if (ram.two_player_flag != 0) {
            session::show_player2_label(ram);
        }
        session::show_player1_label(ram);
        return StepResult::kDone;
    }
    if (ram.board_cleared != 0) {
        return board_clear(ram, t, out);
    }
    if (ram.var_0029 == 0) {
        if (ram.var_002a == 0 || !start_jingle(ram, t, out)) {
            return StepResult::kDone;
        }
    }
    if (ram.var_002c != 0) { // `$8835`: the player switch after a death or a cleared board
        if (ram.var_002c == 1) {
            session::resume_game(ram, t, out);
            if (ram.var_002b != 0 || ram.var_0028 != 0) {
                return StepResult::kDone;
            }
            ++ram.var_002c;
            ram.player_switch_delay = 0x40;
            return StepResult::kDone;
        }
        if (ram.player_switch_delay != 0) {
            --ram.player_switch_delay;
            return StepResult::kDone;
        }
        ram.var_002c = 0;
        session::clear_bonus_cells(ram);
    }
    play(ram, t, reads, out);
    return StepResult::kDone;
}

void finish_intermission(Ram &ram) { ++ram.clear_phase; }

StepResult main_pass(Ram &ram, const Tables &t, const HardwareReads &reads, Output &out) {
    ram_at(ram, 0x004A) = 0xFF; // FrameWait: re-armed for the next frame
    write_register(out, hw::kColpf1, 0xFF);
    write_register(out, hw::kChbase, 0xF8);
    if (ram.pause_flag != 0) {
        sound::silence_sound(out);
        return StepResult::kDone;
    }
    session::update_high_score(ram, 0x2A);
    const std::uint8_t x = session::update_high_score(ram, 0x47);
    if (ram.var_0028 == 0) {
        ram_at(ram, 0x04) = x; // ATRACT: the attract-mode counter is kept at the register X the ROM has here
    }
    ++ram.pass_counter;
    if (ram.title_state != 0) {
        frontend::title_step(ram, t, out);
        return StepResult::kDone;
    }
    if (game_step(ram, t, reads, out) == StepResult::kIntermission) {
        return StepResult::kIntermission;
    }
    finish_pass(ram);
    return StepResult::kDone;
}

void finish_pass(Ram &ram) {
    if (ram.var_00c3 == 0) {
        session::wrap_sprites_in_tunnel(ram);
    }
}

StartStatus start_game(Ram &ram, const Tables &t, StartResume &resume, Output &out) {
    if (resume.point == 0) {
        for (unsigned x = 0x28; x < 0x48; ++x) {
            ram_at(ram, static_cast<std::uint16_t>(x)) = 0;
        }
        sound::silence_sound(out);
        for (unsigned x = 0; x < 32; ++x) {
            ram.block0400[x] = 0;
        }
        ram.level_count[0] = ram.game_level;
        ram.level_count[1] = ram.game_level;
        common::copy_master_to_screen(ram);
        common::save_screen_to_backup_a(ram);
        common::save_screen_to_backup_b(ram);
        for (unsigned x = 4; x-- > 0;) {
            ram_at(ram, static_cast<std::uint16_t>(0x53 + x)) =
                t.at(static_cast<std::uint16_t>(table::kDliColours + x));
        }
        if (ram.title_state == 0) {
            ram_at(ram, 0x004A) = 0xFF; // FrameWait: wait for one vertical blank
            resume.point = 1;
            return StartStatus::kWaiting;
        }
    } else {
        resume.point = 0;         // `$84D3`: after the wait
        ram_at(ram, 0x05) = 0x01; // SDLSTL
        write_register(out, 0xD402, 0x01);
        ram_at(ram, 0x06) = 0x9F; // SDLSTH
        write_register(out, 0xD403, 0x9F);
        ram_at(ram, 0x0206) = 0x4F; // VDSLST -> DliHandler `$854F`
        ram_at(ram, 0x0207) = 0x85;
        write_register(out, hw::kPrior, 0x11);
        session::round_setup(ram, t, out);
        session::new_game_setup(ram, t, out);
        if (ram.two_player_flag != 0) {
            frontend::clear_scores_two_players(ram);
        } else {
            frontend::clear_scores_one_player(ram);
        }
        ram.var_0024 = 2;
    }
    ram_at(ram, 0x004A) = 0xFF; // `$8507`: FrameWait armed for the main loop
    return StartStatus::kDone;
}

} // namespace pm::main_loop
