// The round, board, death and screen routines of Step 44 against the ROM's own routines: the vectors of
// tools/oracle_vectors.py were produced by running the ROM routine in the simulator; the C++ translation must give the
// same whole RAM image and the same ordered hardware register writes.
#include "oracle.hpp"
#include "pm/common/lowlevel.hpp"
#include "pm/death/death.hpp"
#include "pm/ghosts/ghosts.hpp"
#include "pm/session/session.hpp"
#include "pm/sound/sound.hpp"

static const char *g_rom_path = nullptr;
static const char *g_vector_path = nullptr;

static oracle::Result handle(const oracle::Vector &v, pm::Ram &ram, const pm::Tables &tables, pm::Output &out) {
    using oracle::Result;
    if (v.name == "copy_master_to_screen") {
        pm::common::copy_master_to_screen(ram);
    } else if (v.name == "save_screen_to_backup_a") {
        pm::common::save_screen_to_backup_a(ram);
    } else if (v.name == "save_screen_to_backup_b") {
        pm::common::save_screen_to_backup_b(ram);
    } else if (v.name == "clear_sprite_memory") {
        pm::common::clear_sprite_memory(ram);
    } else if (v.name == "copy_palette") {
        pm::common::copy_palette(ram, tables);
    } else if (v.name == "clear_below_sprite") {
        pm::common::clear_below_sprite(ram);
    } else if (v.name == "init_player_board") {
        pm::session::init_player_board(ram, out, v.in_x);
    } else if (v.name == "load_house_waits") {
        const std::uint8_t last = pm::session::load_house_waits(ram, tables, v.in_y);
        return last == v.out_a ? Result::kEqual : Result::kDiffer;
    } else if (v.name == "set_level_class") {
        pm::session::set_level_class(ram);
    } else if (v.name == "new_game_setup") {
        pm::session::new_game_setup(ram, tables, out);
    } else if (v.name == "board_setup") {
        pm::session::board_setup(ram, tables, out);
    } else if (v.name == "round_setup") {
        pm::session::round_setup(ram, tables, out);
    } else if (v.name == "draw_level_marks") {
        pm::session::draw_level_marks(ram, tables);
    } else if (v.name == "show_start_sprites") {
        pm::session::show_start_sprites(ram, tables, out);
    } else if (v.name == "resume_game") {
        pm::session::resume_game(ram, tables, out);
    } else if (v.name == "siren_sound") {
        pm::sound::siren_sound(ram, out);
    } else if (v.name == "draw_pellets") {
        pm::ghosts::draw_pellets(ram);
    } else if (v.name == "update_frightened") {
        pm::ghosts::update_frightened(ram, tables, out);
    } else if (v.name == "death_animation_step") {
        pm::death::death_animation_step(ram, out);
    } else if (v.name == "draw_death") {
        pm::death::draw_death(ram, tables);
    } else {
        return Result::kUnknown;
    }
    return Result::kEqual;
}

PM_TEST(rom_round_and_death_routines_equal_the_cpp_translations) {
    bool found = false;
    const std::vector<oracle::Counts> counts = oracle::run_vectors(g_rom_path, g_vector_path, handle, found);
    if (!found) {
        PM_SKIP("ROM or vectors not found (run tools/oracle_vectors.py --write)");
    }
    for (const oracle::Counts &c : counts) {
        PM_CHECK(c.cases >= 100);
        PM_CHECK(c.bad == 0);
    }
    PM_CHECK(counts.size() == 20);
}

int main(int argc, char **argv) {
    if (argc > 2) {
        g_rom_path = argv[1];
        g_vector_path = argv[2];
    }
    return pmt::run_all();
}
