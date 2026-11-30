#pragma once
// The interface of the core (ADR-0006, docs/architecture.md section 2). Provisional: the shapes are fixed by Stage
// 76-80.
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
};

enum class Status : std::uint8_t {
    Ok,
    NotImplemented, // the skeleton of Step 38
    BadRom,
};

// One video frame: the firmware's vertical-blank contract, the game's handlers and one main-loop pass.
Status step_frame(Ram &ram, const Rom &rom, const Input &input, const HardwareReads &reads, Output &out);

} // namespace pm
