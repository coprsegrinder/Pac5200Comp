#pragma once
// POKEY's four sound channels as digital circuits (Stage 78, Step 50): the model the frame driver feeds with the core's
// register log and that produces the samples the platform layer plays. User decision (Step 50): a model of the chip,
// not an event synthesiser.
//
// What the chip does and the model repeats, cycle by cycle (machine clock 1.79 MHz, 114 cycles a line, 262 lines a
// frame):
//  - a prescaler gives a 64 kHz tick every 28 cycles (15 kHz every 114 with AUDCTL bit 0); channels 1 and 3 may count
//  the
//    machine clock itself (AUDCTL bits 6 and 5); channels 2 and 4 count the 64 or 15 kHz ticks;
//  - a channel's divider counts down from AUDF + 1 (AUDF + 4 at the machine clock) and "fires" when it reaches zero;
//    writing AUDF does not touch the running count, the new value is loaded at the next fire; with AUDCTL bits 4 and 3
//    channels 1+2 and 3+4 form 16-bit dividers (AUDF2 high byte, AUDF1 low byte; AUDF + 1, + 7 at the machine clock),
//    the high channel carrying the sound;
//  - at a fire the channel's flip-flop changes as AUDC bits 7-5 say: bit 7 clear = the 5-bit polynomial counter gates
//  the
//    change, bit 5 set = it toggles (pure tone with bit 7 set), clear = it takes the noise bit (bit 6 set = 4-bit
//    polynomial, clear = the 17-bit one, or the 9-bit one with AUDCTL bit 7);
//  - the high-pass filters (AUDCTL bits 2 and 1) XOR channel 1 (2) with its own value as latched at the last fire of
//    channel 3 (4);
//  - AUDC bit 4 forces the output to the volume (AUDC bits 3-0); the four volumes add up (DAC); the mix is averaged
//  over
//    each output sample.
//
// Checked against Altirra (Step 50): the dividers' timing, exactly, at 601 moments of the game's start jingle (the
// cycles until each of the four dividers fires). The other modes (polynomial noise, the 15 kHz clock, 16-bit,
// high-pass) follow the chip's documentation; the game's sounds use only pure tones, the 64 kHz clock and, in the
// ghost-eaten sound, the high-pass filter and the 9-bit counter.
#include <cstddef>
#include <cstdint>
#include <vector>

#include "pm/core.hpp"

namespace pm::hw {

class Audio {
  public:
    static constexpr std::uint32_t kSampleRate = 44100;
    static constexpr std::uint32_t kMachineClock = 1789773;
    // The same sound again at `kHqFactor` times the rate (Step 63): the output filter of the program turns it into
    // clean 44.1 kHz sound (the chip's tones above half the output rate fold down in the plain samples). It is made
    // beside the plain samples, which are never changed by it.
    static constexpr std::uint32_t kHqFactor = 4;
    void enable_hq(bool on) { hq_on_ = on; }
    void clear_hq() { hq_.clear(); }
    const std::vector<std::int16_t> &hq_samples() const { return hq_; }
    // The 64 kHz prescaler ticks at the cycles `t` with (t + 22) % 28 == 0 (the phase Altirra's chip has, measured).
    static constexpr std::uint32_t kPrescalerPhase = 22;

    Audio();

    // A write to POKEY: `address` `$E800-$E80F` (AUDF1, AUDC1 ... AUDF4, AUDC4, AUDCTL, STIMER, SKCTL ...).
    void write(std::uint16_t address, std::uint8_t value);

    // Runs the chip for `cycles` machine cycles; the samples (signed 16 bit, mono, `kSampleRate`) go to `samples` up to
    // `capacity`; returns how many. `samples` may be null.
    std::size_t run(std::uint32_t cycles, std::int16_t *samples, std::size_t capacity);

    // One frame of a pass: the writes of the register log in order, each at the cycle of its scan line, and the cycles
    // of a whole frame (29,868).
    std::size_t render_frame(const Output &out, std::int16_t *samples, std::size_t capacity);

    // What Altirra shows for a channel (0 to 3): the cycles from now until its divider fires, and the flip-flop.
    std::uint32_t cycles_until_fire(unsigned channel) const;
    bool flip_flop(unsigned channel) const { return out_[channel]; }
    std::uint64_t cycle() const { return cycle_; }

  private:
    void tick(bool prescaled64, bool prescaled15);
    void fire(unsigned channel);
    std::uint32_t reload(unsigned channel) const;
    unsigned mix() const;

    std::uint64_t cycle_ = 0;
    std::uint8_t audf_[4] = {};
    std::uint8_t audc_[4] = {};
    std::uint8_t audctl_ = 0;
    std::uint32_t count_[4] = {1, 1, 1, 1};
    bool out_[4] = {true, true, true, true};
    bool hp_[2] = {};
    std::uint8_t poly4_ = 0x0F;
    std::uint8_t poly5_ = 0x1F;
    std::uint16_t poly9_ = 0x1FF;
    std::uint32_t poly17_ = 0x1FFFF;
    std::uint32_t sample_phase_ = 0;
    std::uint64_t mix_sum_ = 0;
    std::uint32_t mix_count_ = 0;
    bool hq_on_ = false;
    std::vector<std::int16_t> hq_; // the frame's samples at kHqFactor times the rate
    std::uint32_t hq_phase_ = 0;
    std::uint64_t hq_sum_ = 0;
    std::uint32_t hq_count_ = 0;
};

} // namespace pm::hw
