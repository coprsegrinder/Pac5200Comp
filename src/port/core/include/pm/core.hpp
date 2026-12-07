#pragma once
// The interface of the core (ADR-0006, docs/architecture.md section 2): what it is given and what it gives back in a
// frame. The frame itself is run by `pm::hw::Machine` (`pm/hw/machine.hpp`), which calls the modules' functions.
#include <cstddef>
#include <cstdint>

#include "pm/ram.hpp"
#include "pm/rom.hpp"

namespace pm {

// Most register writes seen from the cartridge in one traced frame: 33 (Step 38, analysis of the Step 28-33 logs).
constexpr std::size_t kMaxRegisterWrites = 256;

// What the platform layer gives the core in one frame.
struct Input {
    std::uint8_t key;     // translated key of the keypad ($00-$0F) or 0xFF for none (Stage 67)
    std::uint8_t pots[8]; // values the firmware puts in $11-$18 (analogue stick positions)
};

// The hardware registers the game reads (F-269): the collision registers and RANDOM.
struct HardwareReads {
    std::uint8_t m1pl;
    std::uint8_t m2pl;
    std::uint8_t m2pf;
    std::uint8_t random;
};

// One hardware register write of the frame, with the scan line it happens on (F-262).
struct RegisterWrite {
    std::uint16_t address;
    std::uint8_t value;
    std::uint16_t scan_line;
};

struct Output {
    RegisterWrite writes[kMaxRegisterWrites];
    std::uint16_t count;
    std::uint16_t scan_line; // the scan line the next write is stamped with (set by the frame driver, Stage 80)
};

// Appends one register write to the frame's log; a write beyond the log's capacity is dropped (the capacity is the
// most seen in a traced frame, F-262 and `kMaxRegisterWrites`).
inline void write_register(Output &out, std::uint16_t address, std::uint8_t value) {
    if (out.count < kMaxRegisterWrites) {
        out.writes[out.count] = {address, value, out.scan_line};
        ++out.count;
    }
}

enum class Status : std::uint8_t {
    Ok,
    NotImplemented, // what `step_frame` returns
    BadRom,
};

// The skeleton of Step 38, not used by the program: it checks the ROM and does nothing else (`test_core` holds it to
// that). `pm::hw::Machine::run_frame` does the work of a frame.
Status step_frame(Ram &ram, const Rom &rom, const Input &input, const HardwareReads &reads, Output &out);

} // namespace pm
