// The low-level operations of module `common` against the ROM's own routines: every vector of tools/oracle_vectors.py
// was produced by running the ROM routine in the simulator; the C++ translation must give the same registers and the
// same whole RAM image.
#include "oracle.hpp"
#include "pm/common/lowlevel.hpp"

static const char *g_rom_path = nullptr;
static const char *g_vector_path = nullptr;

static oracle::Result handle(const oracle::Vector &v, pm::Ram &ram, const pm::Tables &tables, pm::Output &) {
    using oracle::Result;
    bool ok = true;
    if (v.name == "speed_step") {
        const pm::common::SpeedResult r = pm::common::speed_step(ram, tables, v.in_x, v.in_y);
        ok = r.y == v.out_y && r.negative == (v.out_n != 0);
    } else if (v.name == "speed_accumulate") {
        const pm::common::SpeedResult r =
            pm::common::speed_accumulate(ram, tables, v.in_x, static_cast<std::uint8_t>(v.in_a), pm::ram_at(ram, 0xE4));
        ok = r.y == v.out_y && r.negative == (v.out_n != 0);
    } else if (v.name == "step_object") {
        pm::common::step_object(ram, v.in_x);
    } else if (v.name == "junction_directions") {
        const std::uint8_t r = pm::common::junction_directions(ram, tables, v.in_x);
        ok = r == v.out_a && (r == 0) == (v.out_z != 0);
    } else if (v.name == "steer_ghost") {
        ok = pm::common::steer_ghost(ram, tables, v.in_x) == v.out_a;
    } else if (v.name == "update_ghost_stage") {
        pm::common::update_ghost_stage(ram, tables);
    } else if (v.name == "draw_lives") {
        pm::common::draw_lives(ram);
    } else if (v.name == "add_score_full") {
        pm::common::add_score_full(ram);
    } else if (v.name == "add_score") {
        ok = pm::common::add_score(ram) == (v.stopped == 0x8D36);
    } else {
        return Result::kUnknown;
    }
    return ok ? Result::kEqual : Result::kDiffer;
}

PM_TEST(rom_routines_equal_the_cpp_translations) {
    bool found = false;
    const std::vector<oracle::Counts> counts = oracle::run_vectors(g_rom_path, g_vector_path, handle, found);
    if (!found) {
        PM_SKIP("ROM or vectors not found (run tools/oracle_vectors.py --write)");
    }
    for (const oracle::Counts &c : counts) {
        PM_CHECK(c.cases >= 100);
        PM_CHECK(c.bad == 0);
    }
    PM_CHECK(counts.size() == 9);
}

int main(int argc, char **argv) {
    if (argc > 2) {
        g_rom_path = argv[1];
        g_vector_path = argv[2];
    }
    return pmt::run_all();
}
