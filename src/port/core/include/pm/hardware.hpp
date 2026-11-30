#pragma once
// The addresses of the hardware registers the game writes (F-269, F-282): GTIA at `$C000`, POKEY at `$E800` on the
// 5200. The core never touches them; it appends (address, value) to the frame's register log (`write_register`).
#include <cstdint>

namespace pm::hw {
constexpr std::uint16_t kHposp0 = 0xC000; // + object: horizontal position of player 0-3
constexpr std::uint16_t kHposm0 =
    0xC004; // + (3 - n): missile positions; the missiles are the player's collision sensors
constexpr std::uint16_t kHposm1 = 0xC005;
constexpr std::uint16_t kHposm2 = 0xC006;
constexpr std::uint16_t kHposm3 = 0xC007;
constexpr std::uint16_t kColpm0 = 0xC012; // + n: the colours of players 0-3
constexpr std::uint16_t kColpf0 = 0xC016; // + n: the colours of playfield 0-3
constexpr std::uint16_t kColpf1 = 0xC017;
constexpr std::uint16_t kColpf2 = 0xC018;
constexpr std::uint16_t kColpf3 = 0xC019;
constexpr std::uint16_t kChbase = 0xD409;
constexpr std::uint16_t kPmbase = 0xD407;
constexpr std::uint16_t kGractl = 0xC01D;
constexpr std::uint16_t kConsolOut = 0xC01F;
constexpr std::uint16_t kSkctl = 0xE80F;
constexpr std::uint16_t kWsync = 0xD40A; // a strobe: the write waits for the end of the scan line
constexpr std::uint16_t kPrior = 0xC01B;
constexpr std::uint16_t kHitclr = 0xC01E;
constexpr std::uint16_t kAudf1 = 0xE800;
constexpr std::uint16_t kAudc1 = 0xE801;
constexpr std::uint16_t kAudf2 = 0xE802;
constexpr std::uint16_t kAudc2 = 0xE803;
constexpr std::uint16_t kAudf3 = 0xE804;
constexpr std::uint16_t kAudc3 = 0xE805;
constexpr std::uint16_t kAudf4 = 0xE806;
constexpr std::uint16_t kAudc4 = 0xE807;
constexpr std::uint16_t kAudctl = 0xE808;
} // namespace pm::hw
