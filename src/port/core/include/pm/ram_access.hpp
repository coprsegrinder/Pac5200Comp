#pragma once
// Byte access to the RAM image by original address, for the places where the program indexes past a named field
// (for example `$1FFF,X` in the score routine or `RoundParams,Y` with a Y outside the table).
#include <cstddef>
#include <cstdint>

#include "pm/ram.hpp"

namespace pm {

inline std::uint8_t &ram_at(Ram &ram, std::uint16_t address) {
    return reinterpret_cast<std::uint8_t *>(&ram)[address & 0x3FFF];
}

inline std::uint8_t ram_at(const Ram &ram, std::uint16_t address) {
    return reinterpret_cast<const std::uint8_t *>(&ram)[address & 0x3FFF];
}

} // namespace pm
