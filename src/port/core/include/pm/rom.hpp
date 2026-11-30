#pragma once
// The user's own ROM image, given to the core as data (ADR-0006 decision 6): the repository contains no byte of it.
#include <cstddef>
#include <cstdint>

namespace pm {

constexpr std::size_t kRomSize = 16384;

// SHA-256 of the supported image (F-002), as 32 bytes.
extern const std::uint8_t kRomSha256[32];

struct Rom {
    const std::uint8_t *data;
    std::size_t size;
};

// True when the image has the size and the SHA-256 of the supported ROM.
bool rom_is_valid(const Rom &rom);

} // namespace pm
