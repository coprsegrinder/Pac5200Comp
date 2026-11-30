#include "pm/rom.hpp"

#include "pm/sha256.hpp"

namespace pm {

// 5097B4763EEFD8650781698E36B68BC0C9AE0863916312E6FA4364E4DA104080 (F-002): the SHA-256 of the supported ROM image, as
// bytes.
const std::uint8_t kRomSha256[32] = {0x50, 0x97, 0xB4, 0x76, 0x3E, 0xEF, 0xD8, 0x65, 0x07, 0x81, 0x69,
                                     0x8E, 0x36, 0xB6, 0x8B, 0xC0, 0xC9, 0xAE, 0x08, 0x63, 0x91, 0x63,
                                     0x12, 0xE6, 0xFA, 0x43, 0x64, 0xE4, 0xDA, 0x10, 0x40, 0x80};

bool rom_is_valid(const Rom &rom) {
    if (rom.data == nullptr || rom.size != kRomSize) {
        return false;
    }
    std::uint8_t digest[32];
    sha256(rom.data, rom.size, digest);
    for (unsigned i = 0; i < 32; ++i) {
        if (digest[i] != kRomSha256[i]) {
            return false;
        }
    }
    return true;
}

} // namespace pm
