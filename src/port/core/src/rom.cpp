#include "pm/rom.hpp"

#include "pm/sha256.hpp"

namespace pm {

// 5097B4763EEFD8650781698E36B68BC0C9AE0863916312E6FA4364E4DA104080 (F-002): the SHA-256 of the supported ROM image, as
// bytes.
const std::uint8_t kRomSha256[32] = {0x50, 0x97, 0xB4, 0x76, 0x3E, 0xEF, 0xD8, 0x65, 0x07, 0x81, 0x69,
                                     0x8E, 0x36, 0xB6, 0x8B, 0xC0, 0xC9, 0xAE, 0x08, 0x63, 0x91, 0x63,
                                     0x12, 0xE6, 0xFA, 0x43, 0x64, 0xE4, 0xDA, 0x10, 0x40, 0x80};

// 06B250F18983D058C0F156CE7EE88AE48B6EAF11E6F10F21DCCF6AC7FFB6A6AF (F-019): the SHA-256 of the 4-port console firmware.
const std::uint8_t kFirmwareSha256[32] = {0x06, 0xB2, 0x50, 0xF1, 0x89, 0x83, 0xD0, 0x58, 0xC0, 0xF1, 0x56,
                                          0xCE, 0x7E, 0xE8, 0x8A, 0xE4, 0x8B, 0x6E, 0xAF, 0x11, 0xE6, 0xF1,
                                          0x0F, 0x21, 0xDC, 0xCF, 0x6A, 0xC7, 0xFF, 0xB6, 0xA6, 0xAF};

namespace {

bool matches(const Rom &image, std::size_t size, const std::uint8_t (&expected)[32]) {
    if (image.data == nullptr || image.size != size) {
        return false;
    }
    std::uint8_t digest[32];
    sha256(image.data, image.size, digest);
    for (unsigned i = 0; i < 32; ++i) {
        if (digest[i] != expected[i]) {
            return false;
        }
    }
    return true;
}

} // namespace

bool rom_is_valid(const Rom &rom) { return matches(rom, kRomSize, kRomSha256); }

bool firmware_is_valid(const Rom &firmware) { return matches(firmware, kFirmwareSize, kFirmwareSha256); }

} // namespace pm
