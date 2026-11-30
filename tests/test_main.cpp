// The game step `$87D3` of module `main_loop` against the ROM (Step 45): the vectors of tools/oracle_vectors.py were
// produced by running the ROM's GameStep in the simulator on random states of every scenario (title, labels, board
// clear, jingle, player switch, play with a ghost on the player). The vector's "cmp" field carries the four hardware
// reads (M1PL, M2PL, M2PF, RANDOM). The C++ step must give the same whole RAM image and register writes; where the
// ROM would call IntermissionSetup (`$7200`) the vector stops there and the step must report kIntermission.
#include "oracle.hpp"
#include "pm/main_loop/main_loop.hpp"

static const char *g_rom_path = nullptr;
static const char *g_vector_path = nullptr;

static oracle::Result handle(const oracle::Vector &v, pm::Ram &ram, const pm::Tables &tables, pm::Output &out) {
    using oracle::Result;
    if (v.name != "game_step") {
        return Result::kUnknown;
    }
    unsigned m1 = 0, m2 = 0, pf = 0, rnd = 0;
    std::sscanf(v.extra.c_str(), "%x,%x,%x,%x", &m1, &m2, &pf, &rnd);
    pm::HardwareReads reads = {};
    reads.m1pl = static_cast<std::uint8_t>(m1);
    reads.m2pl = static_cast<std::uint8_t>(m2);
    reads.m2pf = static_cast<std::uint8_t>(pf);
    reads.random = static_cast<std::uint8_t>(rnd);
    const pm::main_loop::StepResult r = pm::main_loop::game_step(ram, tables, reads, out);
    const bool wants_intermission = v.stopped == 0x7200;
    return (r == pm::main_loop::StepResult::kIntermission) == wants_intermission ? Result::kEqual : Result::kDiffer;
}

PM_TEST(rom_game_step_equals_the_cpp_translation) {
    bool found = false;
    const std::vector<oracle::Counts> counts = oracle::run_vectors(g_rom_path, g_vector_path, handle, found);
    if (!found) {
        PM_SKIP("ROM or vectors not found (run tools/oracle_vectors.py --write)");
    }
    for (const oracle::Counts &c : counts) {
        PM_CHECK(c.cases >= 100);
        PM_CHECK(c.bad == 0);
    }
    PM_CHECK(counts.size() == 1);
}

int main(int argc, char **argv) {
    if (argc > 2) {
        g_rom_path = argv[1];
        g_vector_path = argv[2];
    }
    return pmt::run_all();
}
