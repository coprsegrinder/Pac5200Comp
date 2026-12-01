#pragma once
// The Sound page's settings applied to the sound of the game (Step 62, docs/sound-page.md): the master volume and the
// mute. They act only on the samples handed to the speaker, after the game's own sound is made: the game's sound (and
// anything computed from it) is never changed. At the defaults (100 %, not muted) the samples pass untouched, bit for
// bit.
#include <cstddef>
#include <cstdint>

namespace pm::app {

class SoundStage {
  public:
    static constexpr int kSteps = 10; // the volume goes 0 .. 10 (0 % .. 100 % in steps of 10)

    int volume() const { return volume_; }
    bool mute() const { return mute_; }
    void set_volume(int steps) { volume_ = steps < 0 ? 0 : steps > kSteps ? kSteps : steps; }
    void set_mute(bool on) { mute_ = on; }

    // The gain a setting stands for: an audio taper, the square of the fraction (50 % is a quarter of the amplitude,
    // about 12 dB down, so that every step is about as loud a step as the next).
    static float gain_for(int steps, bool mute) {
        if (mute) {
            return 0.0f;
        }
        const float f = static_cast<float>(steps) / static_cast<float>(kSteps);
        return f * f;
    }

    // One frame of sound: the gain moves from where it was to the setting over the frame (no click when a setting
    // changes), and a gain of exactly 1 leaves the samples alone.
    void process(std::int16_t *samples, std::size_t count) {
        const float target = gain_for(volume_, mute_);
        if (gain_ == 1.0f && target == 1.0f) {
            return;
        }
        const float from = gain_;
        for (std::size_t i = 0; i < count; ++i) {
            const float t = count > 1 ? static_cast<float>(i + 1) / static_cast<float>(count) : 1.0f;
            const float g = from + (target - from) * t;
            // the gain is between 0 and 1: the result is always inside the 16 bits
            samples[i] = static_cast<std::int16_t>(static_cast<float>(samples[i]) * g);
        }
        gain_ = target;
    }
    float gain() const { return gain_; }
    // The gain at once (at the start: a muted game does not begin with a frame of sound moving down from full).
    void snap() { gain_ = gain_for(volume_, mute_); }

  private:
    int volume_ = kSteps; // 100 %
    bool mute_ = false;
    float gain_ = 1.0f;
};

} // namespace pm::app
