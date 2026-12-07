#include "pm/core.hpp"

namespace pm {

Status step_frame(Ram &, const Rom &rom, const Input &, const HardwareReads &, Output &out) {
    out.count = 0;
    if (!rom_is_valid(rom)) {
        return Status::BadRom;
    }
    return Status::NotImplemented; // see the header: the frame is run by pm::hw::Machine
}

} // namespace pm
