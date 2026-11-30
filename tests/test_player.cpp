// The eating and movement routines of module `player` against the ROM's own routines (Step 41): the vectors of
// tools/oracle_vectors.py were produced by running the ROM routine in the simulator; the C++ translation must give the
// same whole RAM image.
#include "oracle.hpp"
#include "pm/player/player.hpp"

static const char *g_rom_path = nullptr;
static const char *g_vector_path = nullptr;

static oracle::Result handle(const oracle::Vector &v, pm::Ram &ram, const pm::Tables &tables, pm::Output &) {
    using oracle::Result;
    if (v.name == "eat_dot") {
        pm::player::eat_dot(ram, tables);
    } else if (v.name == "move_player") {
        pm::player::move_player(ram, tables);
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
    PM_CHECK(counts.size() == 2);
}

int main(int argc, char **argv) {
    if (argc > 2) {
        g_rom_path = argv[1];
        g_vector_path = argv[2];
    }
    return pmt::run_all();
}
