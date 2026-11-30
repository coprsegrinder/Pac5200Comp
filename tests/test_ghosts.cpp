// The movement and target routines of module `ghosts` against the ROM's own routines (Step 40): the vectors of
// tools/oracle_vectors.py were produced by running the ROM routine in the simulator; the C++ translation must give the
// same whole RAM image.
#include "oracle.hpp"
#include "pm/ghosts/ghosts.hpp"

static const char *g_rom_path = nullptr;
static const char *g_vector_path = nullptr;

static oracle::Result handle(const oracle::Vector &v, pm::Ram &ram, const pm::Tables &tables) {
    using oracle::Result;
    if (v.name == "move_ghost") {
        pm::ghosts::move_ghost(ram, tables, v.in_x);
    } else if (v.name == "move_ghost_to_target") {
        pm::ghosts::move_ghost_to_target(ram, tables, v.in_x);
    } else if (v.name == "update_phase") {
        pm::ghosts::update_phase(ram, tables);
    } else if (v.name == "update_ghost_targets") {
        pm::ghosts::update_ghost_targets(ram, tables, static_cast<std::uint8_t>(v.in_a)); // A = the RANDOM value
    } else {
        return Result::kUnknown;
    }
    return Result::kEqual;
}

PM_TEST(rom_ghost_routines_equal_the_cpp_translations) {
    bool found = false;
    const std::vector<oracle::Counts> counts = oracle::run_vectors(g_rom_path, g_vector_path, handle, found);
    if (!found) {
        PM_SKIP("ROM or vectors not found (run tools/oracle_vectors.py --write)");
    }
    for (const oracle::Counts &c : counts) {
        PM_CHECK(c.cases >= 100);
        PM_CHECK(c.bad == 0);
    }
    PM_CHECK(counts.size() == 4);
}

int main(int argc, char **argv) {
    if (argc > 2) {
        g_rom_path = argv[1];
        g_vector_path = argv[2];
    }
    return pmt::run_all();
}
