#pragma once
// The hardware the core reads, as one object for the frame driver (Stage 78): the collision registers from `Gtia` and
// RANDOM from `Pokey`. Per frame: `reads()` gives the four values for the next pass, `end_pass` takes the pass's
// register log and the RAM image it left, applies the writes and shows the frame.
#include <cstdint>

#include "pm/core.hpp"
#include "pm/hw/gtia.hpp"
#include "pm/hw/pokey.hpp"
#include "pm/ram.hpp"
#include "pm/tables.hpp"

namespace pm::hw {

class Hardware {
  public:
    explicit Hardware(const Pokey &start = Pokey()) : start_(start) {}

    // The registers the next pass reads: the collisions accumulated since the last HITCLR, RANDOM for the frame number.
    HardwareReads reads() const;

    // After a pass: the register writes in order (HPOS, HITCLR), then the display of the frame with the new sprite
    // state ORs its collisions into the registers; the frame counter advances.
    void end_pass(const Output &out, const Ram &ram, const Tables &t);

    // RANDOM as the timing shadow found it for the next pass (the value the original read at the cycle it read it):
    // used instead of the model of the frame number until the next `end_pass`.
    void set_random(std::uint8_t value) {
        random_ = value;
        random_given_ = true;
    }

    void set_ghosts_pass(bool on) { ghosts_pass_ = on; }
    std::uint64_t frame() const { return frame_; }
    // The number of the frame the next pass reads in, counted from the cycle at which `start` is the state of the
    // counter (a replay of a recorded run sets it to the recorded frame: the time a pass takes is not modelled).
    void set_frame(std::uint64_t frame) { frame_ = frame; }
    const Gtia &gtia() const { return gtia_; }

  private:
    Pokey start_;
    Gtia gtia_;
    std::uint64_t frame_ = 0;
    std::uint8_t random_ = 0;
    bool random_given_ = false;
    bool ghosts_pass_ = false;
};

} // namespace pm::hw
