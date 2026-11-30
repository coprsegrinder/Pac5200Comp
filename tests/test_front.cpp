// The interrupt handlers, the main-loop pass, the title screens and the start of a game (Step 47) against the ROM:
// the vectors of tools/oracle_vectors.py were produced by running the ROM routine in the simulator. The handlers end
// where the ROM's interrupt exit begins (`$85CB`, `$859C`, `$754A`), the key handler also where it jumps to the start
// of a game (`$8497`) or the start-up (`$8391`), the main pass where it returns to `MainLoop` (`$850B`) or asks for the
// intermission (`$7200`).
#include "oracle.hpp"
#include "pm/boot/boot.hpp"
#include "pm/frontend/frontend.hpp"
#include "pm/interrupts/interrupts.hpp"
#include "pm/main_loop/main_loop.hpp"

static const char *g_rom_path = nullptr;
static const char *g_vector_path = nullptr;

static oracle::Result handle(const oracle::Vector &v, pm::Ram &ram, const pm::Tables &tables, pm::Output &out) {
    using oracle::Result;
    static pm::main_loop::StartResume start_resume;
    if (v.name == "vertical_blank") {
        pm::interrupts::vertical_blank(ram, out);
    } else if (v.name == "key_event") {
        const pm::interrupts::KeyAction action = pm::interrupts::key_event(ram, static_cast<std::uint8_t>(v.in_a));
        const pm::interrupts::KeyAction wants = v.stopped == 0x8391   ? pm::interrupts::KeyAction::kReset
                                                : v.stopped == 0x8497 ? pm::interrupts::KeyAction::kStartGame
                                                                      : pm::interrupts::KeyAction::kNone;
        return action == wants ? Result::kEqual : Result::kDiffer;
    } else if (v.name == "dli_game") {
        pm::interrupts::dli_game(ram, out);
    } else if (v.name == "dli_title") {
        pm::interrupts::dli_title(ram, tables, out);
    } else if (v.name == "dli_intermission") {
        pm::interrupts::dli_intermission(ram, tables, out);
    } else if (v.name == "main_pass") {
        unsigned m1 = 0, m2 = 0, pf = 0, rnd = 0;
        std::sscanf(v.extra.c_str(), "%x,%x,%x,%x", &m1, &m2, &pf, &rnd);
        pm::HardwareReads reads = {};
        reads.m1pl = static_cast<std::uint8_t>(m1);
        reads.m2pl = static_cast<std::uint8_t>(m2);
        reads.m2pf = static_cast<std::uint8_t>(pf);
        reads.random = static_cast<std::uint8_t>(rnd);
        const pm::main_loop::StepResult r = pm::main_loop::main_pass(ram, tables, reads, out);
        return (r == pm::main_loop::StepResult::kIntermission) == (v.stopped == 0x7200) ? Result::kEqual
                                                                                        : Result::kDiffer;
    } else if (v.name == "title_step") {
        pm::frontend::title_step(ram, tables, out);
    } else if (v.name == "title_setup") {
        pm::frontend::title_setup(ram, tables, out);
    } else if (v.name == "clear_scores_one_player") {
        pm::frontend::clear_scores_one_player(ram);
    } else if (v.name == "clear_scores_two_players") {
        pm::frontend::clear_scores_two_players(ram);
    } else if (v.name == "easter_egg") {
        pm::frontend::easter_egg(ram, tables);
    } else if (v.name == "boot_cold" || v.name == "boot_warm") {
        pm::boot::boot(ram, tables, out, v.name == "boot_cold");
    } else if (v.name == "start_game") {
        if (v.extra != "chain") {
            start_resume = pm::main_loop::StartResume();
        }
        if (start_resume.point != v.in_x) {
            return Result::kDiffer;
        }
        const pm::main_loop::StartStatus status = pm::main_loop::start_game(ram, tables, start_resume, out);
        const bool waits = v.stopped == 0x84CF;
        return (status == pm::main_loop::StartStatus::kWaiting) == waits ? Result::kEqual : Result::kDiffer;
    } else {
        return Result::kUnknown;
    }
    return Result::kEqual;
}

PM_TEST(rom_interrupts_front_end_and_main_pass_equal_the_cpp_translations) {
    bool found = false;
    const std::vector<oracle::Counts> counts = oracle::run_vectors(g_rom_path, g_vector_path, handle, found);
    if (!found) {
        PM_SKIP("ROM or vectors not found (run tools/oracle_vectors.py --write)");
    }
    for (const oracle::Counts &c : counts) {
        PM_CHECK(c.cases >= 100);
        PM_CHECK(c.bad == 0);
    }
    PM_CHECK(counts.size() == 14);
}

int main(int argc, char **argv) {
    if (argc > 2) {
        g_rom_path = argv[1];
        g_vector_path = argv[2];
    }
    return pmt::run_all();
}
