#include "pm/hw/hardware.hpp"

namespace pm::hw {

HardwareReads Hardware::reads() const {
    HardwareReads r = {};
    r.m1pl = gtia_.m1pl();
    r.m2pl = gtia_.m2pl();
    r.m2pf = gtia_.m2pf();
    r.random = random_given_ ? random_ : random_for_frame(start_, frame_, kReadCycle);
    r.ghosts_pass = ghosts_pass_;
    return r;
}

void Hardware::end_pass(const Output &out, const Ram &ram, const Tables &t) {
    gtia_.apply(out);
    gtia_.display(ram, t);
    ++frame_;
    random_given_ = false;
}

} // namespace pm::hw
