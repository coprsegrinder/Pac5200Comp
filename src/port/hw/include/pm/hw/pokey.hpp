#pragma once
// POKEY's random register (`RANDOM`, `$E80A`; F-269: read once per ghost-target update at `$9A47`), Stage 78.
//
// The register shows eight bits of POKEY's 17-bit polynomial counter, which shifts once per machine cycle (1.79 MHz).
// Measured in Altirra (Step 49): the counter is the 17-bit shift register with feedback from bits 0 and 5
// (`bit16 = bit0 xor bit5`, shift right) and RANDOM is bits 9 to 16; 138 reads, one per frame, over 4 million cycles,
// agree with it exactly, with the cycle taken from the scan line and the position in the line.
//
// The game cannot be reproduced bit by bit from the translated core, because the cycle at which the game reads the
// register depends on how many 6502 cycles every routine before it took. User decision (Step 49): the generator is
// exact and the read cycle is modelled: a frame is 29,868 cycles (262 lines of 114) and the pass reads at a fixed cycle
// of the frame. A test that replays a trace injects the recorded values instead.
#include <cstdint>

namespace pm::hw {

constexpr std::uint32_t kCyclesPerFrame = 262 * 114; // NTSC: 29,868
constexpr std::uint32_t kPolyPeriod = (1u << 17) - 1;

class Pokey {
  public:
    // The state of the counter (17 bits, never 0); the reset state of the chip is `1`.
    explicit Pokey(std::uint32_t state = 1) : state_(state & 0x1FFFF ? state & 0x1FFFF : 1) {}

    void advance(std::uint32_t cycles);
    std::uint32_t state() const { return state_; }

    // RANDOM: bits 9 to 16 of the counter.
    std::uint8_t random() const { return static_cast<std::uint8_t>(state_ >> 9); }

    // The counter after `position` more steps from the state `1` (for finding the phase of a recorded sequence).
    static std::uint32_t state_at(std::uint32_t position);

  private:
    std::uint32_t state_;
};

// The value the game's pass reads in frame `frame`: the counter advanced by `frame` frames and by the cycle of the read
// within the frame from the state at the start of frame 0.
std::uint8_t random_for_frame(const Pokey &start, std::uint64_t frame, std::uint32_t read_cycle);

// The cycle of the frame (from scan line 0 of the frame the pass reads in) at which the pass reads RANDOM. Measured in
// Altirra over 1,582 passes (Step 49): the ghost-target routine `$9A06` is entered at a median cycle of 4,738 of the
// frame (scan line 41, from 4,099 to 7,104); the path to the read at `$9A47` is about 30 instructions, about 100
// cycles.
constexpr std::uint32_t kReadCycle = 4838;

} // namespace pm::hw
