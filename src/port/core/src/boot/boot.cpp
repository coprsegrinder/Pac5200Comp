#include "pm/boot/boot.hpp"

#include "pm/common/decode.hpp"
#include "pm/common/lowlevel.hpp"
#include "pm/hardware.hpp"
#include "pm/ram_access.hpp"

namespace pm::boot {

namespace {

constexpr std::uint16_t kRamFontA = 0x1800;
constexpr std::uint16_t kRamFontB = 0x3000;
constexpr std::uint16_t kFontBStart = 0x3000;
constexpr std::uint16_t kGlyphsStart = 0x1808;
constexpr std::uint16_t kRawGlyphsTarget = 0x18A8;
constexpr std::uint16_t kNmien = 0xD40E;
constexpr std::uint16_t kIrqen = 0xE80E;
constexpr std::size_t kBuffer = 2048;

// Unpacks one stream through the decoder and leaves what the ROM's decoder leaves in `InPtr` (`$44/$45`: the address of
// the terminating `$FF`), `OutPtr` (`$46/$47`: the end of the output) and `DecodeTemp` (`$32`).
void unpack(Ram &ram, const Tables &t, bool decoder_a, std::uint16_t stream, std::uint16_t target) {
    static std::uint8_t buffer[kBuffer];
    std::uint16_t end = 0;
    const std::size_t n = decoder_a ? common::decode_a(t, stream, buffer, kBuffer, &end)
                                    : common::decode_b(t, stream, buffer, kBuffer, &end);
    for (std::size_t i = 0; i < n && i < kBuffer; ++i) {
        ram_at(ram, static_cast<std::uint16_t>(target + i)) = buffer[i];
    }
    ram_at(ram, 0x44) = static_cast<std::uint8_t>(end);
    ram_at(ram, 0x45) = static_cast<std::uint8_t>(end >> 8);
    const std::uint16_t out_end = static_cast<std::uint16_t>(target + n);
    ram_at(ram, 0x46) = static_cast<std::uint8_t>(out_end);
    ram_at(ram, 0x47) = static_cast<std::uint8_t>(out_end >> 8);
    // decoder A leaves the last byte it read (`$FF`), decoder B the top two bits of it shifted down (3)
    ram.decode_temp = decoder_a ? 0xFF : 0x03;
}

} // namespace

void boot(Ram &ram, const Tables &t, Output &out, bool cold) {
    if (cold) {
        for (unsigned x = 6; x-- > 0;) {
            ram.score_line[0x39 + x] = 0;
        }
    }
    write_register(out, kNmien, 0);
    common::set_display_list_blank(ram, out);
    ram_at(ram, 0x0204) = 0xD1; // VVBLKD -> `$85D1`
    ram_at(ram, 0x0205) = 0x85;
    ram_at(ram, 0x020A) = 0xE5; // VKEYPD -> `$85E5`
    ram_at(ram, 0x020B) = 0x85;
    write_register(out, hw::kSkctl, 0x02);
    ram_at(ram, 0x07) = 0x3E; // SDMCTL
    write_register(out, hw::kGractl, 0x03);
    write_register(out, hw::kPmbase, 0x20);
    write_register(out, hw::kConsolOut, 0x04);
    write_register(out, kNmien, 0xC0);
    ram.pokmsk = 0x40;
    write_register(out, kIrqen, 0x40);
    for (unsigned x = 0; x < 0x100; ++x) { // the clearing loop: the whole score line but the high score, both RAM fonts
        if (x < 0x39 || x >= 0x3F) {
            ram.score_line[x] = 0;
        }
        for (unsigned page = 0; page < 4; ++page) {
            ram_at(ram, static_cast<std::uint16_t>(kRamFontA + page * 0x100 + x)) = 0;
            ram_at(ram, static_cast<std::uint16_t>(kRamFontB + page * 0x100 + x)) = 0;
        }
    }
    for (unsigned x = 10; x-- > 0;) {
        ram.score_line[0x0F + x] = t.at(static_cast<std::uint16_t>(table::kTextHighScore + x));
    }
    for (unsigned x = 0x20; x < 0x100; ++x) {
        ram_at(ram, static_cast<std::uint16_t>(x)) = 0;
    }
    ++ram.title_state;
    ram_at(ram, 0x25) = static_cast<std::uint8_t>(ram.pass_counter - 1);
    unpack(ram, t, true, table::kStreamMaze, 0x0800);
    unpack(ram, t, false, table::kStreamFontB, kFontBStart);
    unpack(ram, t, false, table::kStreamFontA, kGlyphsStart);
    for (unsigned x = 0x20; x-- > 0;) {
        ram_at(ram, static_cast<std::uint16_t>(kRawGlyphsTarget + x)) =
            t.at(static_cast<std::uint16_t>(table::kRawFontA + x));
    }
}

} // namespace pm::boot
