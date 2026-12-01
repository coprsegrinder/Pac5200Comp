#include <cstring>

#include "pm/core.hpp"
#include "pm_test.hpp"

PM_TEST(skeleton_rejects_a_missing_rom) {
    static pm::Ram ram;
    static pm::Output out;
    std::memset(&ram, 0, sizeof ram);
    const pm::Input input = {0xFF, {0x72, 0x72, 0xE4, 0xE4, 0xE4, 0xE4, 0xE4, 0xE4}};
    const pm::HardwareReads reads = {0, 0, 0, 0, false};
    out.count = 7;
    const pm::Rom none = {nullptr, 0};
    PM_CHECK(pm::step_frame(ram, none, input, reads, out) == pm::Status::BadRom);
    PM_CHECK(out.count == 0);
}

PM_TEST(interface_sizes_are_fixed) {
    PM_CHECK(sizeof(pm::Ram) == 0x4000);
    PM_CHECK(sizeof(pm::HardwareReads) == 5); // with the testing aid flag `ghosts_pass`
    PM_CHECK(pm::kMaxRegisterWrites >= 33);   // the most the traced runs showed in one frame
}

int main() { return pmt::run_all(); }
