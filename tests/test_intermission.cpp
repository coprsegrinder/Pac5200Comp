// The intermission movie (`$7200`) as resumable frame steps against the ROM (Step 46, ADR-0009): the vectors of
// tools/oracle_vectors.py are chains of frames, one vector per wait point of the ROM routine (`$7228`, `$72A9`,
// `$73A6`,
// `$73B4`). A chain starts from random RAM; each next vector continues from the ROM's RAM at the previous wait. The C++
// step must reach the same wait point with the same whole RAM image and register writes, or finish where the ROM
// returns.
#include "oracle.hpp"
#include "pm/intermission/intermission.hpp"

static const char *g_rom_path = nullptr;
static const char *g_vector_path = nullptr;

static oracle::Result handle(const oracle::Vector &v, pm::Ram &ram, const pm::Tables &tables, pm::Output &out) {
    using oracle::Result;
    static pm::intermission::Resume resume;
    if (v.name != "intermission_frame") {
        return Result::kUnknown;
    }
    if (v.extra != "chain") {
        resume = pm::intermission::Resume();
    }
    if (resume.point != v.in_x) {
        return Result::kDiffer; // the chain is out of step
    }
    const pm::intermission::Status status = pm::intermission::intermission_step(ram, tables, resume, out);
    unsigned wants = 0; // the resume point the ROM's wait head stands for
    switch (v.stopped) {
    case 0x7228:
        wants = 1;
        break;
    case 0x72A9:
        wants = 2;
        break;
    case 0x73A6:
        wants = 3;
        break;
    case 0x73B4:
        wants = 4;
        break;
    default:
        break;
    }
    const bool ended = v.stopped == 0;
    const bool same = ended ? status == pm::intermission::Status::kDone
                            : (status == pm::intermission::Status::kWaiting && resume.point == wants);
    return same ? Result::kEqual : Result::kDiffer;
}

PM_TEST(rom_intermission_frames_equal_the_cpp_translation) {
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
