#pragma once
// The user's own ROM images, given as data (ADR-0006 decision 6, ADR-0013): neither the repository nor the program
// holds a byte of them.
#include <cstddef>
#include <cstdint>

namespace pm {

constexpr std::size_t kRomSize = 16384;

// SHA-256 of the supported image (F-002), as 32 bytes.
extern const std::uint8_t kRomSha256[32];

constexpr std::size_t kFirmwareSize = 2048;

// SHA-256 of the supported console firmware, `5200.rom` (F-019), as 32 bytes.
extern const std::uint8_t kFirmwareSha256[32];

struct Rom {
    const std::uint8_t *data;
    std::size_t size;
};

// True when the image has the size and the SHA-256 of the supported ROM.
bool rom_is_valid(const Rom &rom);

// True when the image has the size and the SHA-256 of the supported console firmware.
bool firmware_is_valid(const Rom &firmware);

} // namespace pm
