#pragma once
#include <cstddef>
#include <cstdint>

namespace pm {

// SHA-256 of a byte range (FIPS 180-4). No allocation, no state outside the call.
void sha256(const std::uint8_t *data, std::size_t size, std::uint8_t out[32]);

} // namespace pm
