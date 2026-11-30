#pragma once
// The GTIA collision registers the game reads (M1PL, M2PL, M2PF; F-269), computed from the core's RAM image and its
// register log (Stage 78, ADR-0006: the platform layer supplies `HardwareReads`).
//
// What the real chip does, as far as the game depends on it: for every scan line of the display it compares the pixels
// of the missiles and players (from the player/missile memory, one byte per scan line, at the horizontal positions
// last written to HPOSP0-3 and HPOSM0-3) and of the playfield, and sets a bit in a collision register for every
// overlap; HITCLR clears the registers. Measured in Altirra (Step 49): the game's main pass starts at vertical blank,
// reads the registers (the collisions of the whole display of the frame just shown), writes HITCLR, and rewrites the
// sprites in the first scan lines of the next frame, before the first sprite row (scan line 36) is displayed; so the
// collisions seen by the next pass are those of the display with the sprite state at the end of this pass: `display` is
// called once per frame, after the pass's register writes have been applied.
#include <cstdint>

#include "pm/core.hpp"
#include "pm/ram.hpp"
#include "pm/tables.hpp"

namespace pm::hw {

class Gtia {
  public:
    // Applies the register writes of a pass in order: HPOSP0-3 (`$C000-$C003`), HPOSM0-3 (`$C004-$C007`), HITCLR
    // (`$C01E`), and PMBASE (`$D407`) of ANTIC, which says where the player/missile memory is.
    void apply(const Output &out);
    void write(std::uint16_t address, std::uint8_t value);

    // The collisions of one displayed frame with the current registers and memory, ORed into the collision registers:
    // missiles 1 and 2 with the players (M1PL, M2PL) and missile 2 with the four playfield colours (M2PF), the
    // playfield being the text lines of ANTIC mode 4 in the display list the shadow `SDLST` points at, drawn with the
    // character set at `chbase` x 256 (the game's DLI selects `$30` for the maze).
    void display(const Ram &ram, const Tables &t, std::uint8_t chbase = 0x30);

    std::uint8_t m1pl() const { return m1pl_; }
    std::uint8_t m2pl() const { return m2pl_; }
    std::uint8_t m2pf() const { return m2pf_; }

  private:
    std::uint8_t hposp_[4] = {};
    std::uint8_t hposm_[4] = {};
    std::uint8_t pmbase_ = 0x20;
    std::uint8_t m1pl_ = 0;
    std::uint8_t m2pl_ = 0;
    std::uint8_t m2pf_ = 0;
};

} // namespace pm::hw
