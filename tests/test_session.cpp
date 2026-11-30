// The sprite, tunnel, label and sound routines of Step 43 against the ROM's own routines: the vectors of
// tools/oracle_vectors.py were produced by running the ROM routine in the simulator; the C++ translation must give the
// same whole RAM image and the same ordered hardware register writes.
#include "oracle.hpp"
#include "pm/common/lowlevel.hpp"
#include "pm/ghosts/ghosts.hpp"
#include "pm/player/player.hpp"
#include "pm/session/session.hpp"
#include "pm/sound/sound.hpp"

static const char *g_rom_path = nullptr;
static const char *g_vector_path = nullptr;

static oracle::Result handle(const oracle::Vector &v, pm::Ram &ram, const pm::Tables &tables, pm::Output &out) {
    using oracle::Result;
    if (v.name == "clear_sprite_edges") {
        pm::common::clear_sprite_edges(ram);
    } else if (v.name == "draw_player") {
        pm::player::draw_player(ram, tables, out);
    } else if (v.name == "draw_ghosts") {
        pm::ghosts::draw_ghosts(ram, tables, out);
    } else if (v.name == "toggle_ghost_flash") {
        pm::ghosts::toggle_ghost_flash(ram);
    } else if (v.name == "clear_bonus_cells") {
        pm::session::clear_bonus_cells(ram);
    } else if (v.name == "blink_player_label") {
        pm::session::blink_player_label(ram);
    } else if (v.name == "show_player2_label") {
        pm::session::show_player2_label(ram);
    } else if (v.name == "show_player1_label") {
        pm::session::show_player1_label(ram);
    } else if (v.name == "update_high_score") {
        return pm::session::update_high_score(ram, v.in_x) == v.out_x ? Result::kEqual : Result::kDiffer;
    } else if (v.name == "wrap_sprites_in_tunnel") {
        pm::session::wrap_sprites_in_tunnel(ram);
    } else if (v.name == "extra_life_jingle") {
        pm::sound::extra_life_jingle(ram, tables, out);
    } else if (v.name == "bonus_sound") {
        pm::sound::bonus_sound(ram, out);
    } else if (v.name == "ghost_eaten_sound") {
        pm::sound::ghost_eaten_sound(ram, out);
    } else {
        return Result::kUnknown;
    }
    return Result::kEqual;
}

PM_TEST(rom_sprite_and_state_routines_equal_the_cpp_translations) {
    bool found = false;
    const std::vector<oracle::Counts> counts = oracle::run_vectors(g_rom_path, g_vector_path, handle, found);
    if (!found) {
        PM_SKIP("ROM or vectors not found (run tools/oracle_vectors.py --write)");
    }
    for (const oracle::Counts &c : counts) {
        PM_CHECK(c.cases >= 100);
        PM_CHECK(c.bad == 0);
    }
    PM_CHECK(counts.size() == 13);
}

int main(int argc, char **argv) {
    if (argc > 2) {
        g_rom_path = argv[1];
        g_vector_path = argv[2];
    }
    return pmt::run_all();
}
