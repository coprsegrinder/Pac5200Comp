#pragma once
// The Sound page's settings applied to the sound of the game (Step 62, docs/sound-page.md): the master volume and the
// mute. They act only on the samples handed to the speaker, after the game's own sound is made: the game's sound (and
// anything computed from it) is never changed. At the defaults (100 %, not muted) the samples pass untouched, bit for
// bit.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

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

// The output filters of the Sound page (Step 63, docs/sound-page.md), applied to the sound of one frame before the
// volume:
//  - Off: the plain samples of the chip model, as they were before the page existed (the chip's tones above half the
//    output rate fold down into the hearing range there: the 32 kHz tone of the title screen is heard near 12 kHz);
//  - Soft (the default): the same chip at four times the rate through a 20 kHz low-pass, then down to 44.1 kHz, so
//    that nothing folds down;
//  - Warm: Soft, then a 5 kHz low-pass and a 140 Hz high-pass (two 2nd-order Butterworth filters): the cut top and thin
//    bottom of a small television speaker (the numbers are choices, not measurements).
// The filters run on the sound all the time, whichever is chosen, so that choosing one starts from settled filters.
enum class FilterMode : std::uint8_t { kOff = 0, kSoft = 1, kWarm = 2 };

class OutputFilter {
  public:
    static constexpr int kFactor = 4; // the high-rate sound is this many times the output rate
    static constexpr int kTaps = 127; // of the low-pass at the high rate (about 0.36 ms of delay)
    static constexpr double kRate = 44100.0;

    OutputFilter() : ring_(kTaps, 0.0f), taps_(kTaps) {
        const double fc = 20000.0 / (kRate * kFactor);
        const double middle = (kTaps - 1) / 2.0;
        double sum = 0.0;
        for (int i = 0; i < kTaps; ++i) {
            const double m = i - middle;
            const double s = m == 0.0 ? 2.0 * fc : std::sin(2.0 * kPi * fc * m) / (kPi * m);
            const double w = 0.42 - 0.5 * std::cos(2.0 * kPi * i / (kTaps - 1)) +
                             0.08 * std::cos(4.0 * kPi * i / (kTaps - 1)); // Blackman
            taps_[static_cast<std::size_t>(i)] = static_cast<float>(s * w);
            sum += s * w;
        }
        for (float &t : taps_) {
            t = static_cast<float>(t / sum); // the gain at 0 Hz is 1
        }
        lowpass_ = biquad(false, 5000.0, 0.70710678);
        highpass_ = biquad(true, 140.0, 0.70710678);
    }

    // One frame: the plain samples (`plain`, `plain_count`) and the same frame at four times the rate (`hq`,
    // `hq_count`); the frame's output goes to `out` (room for at least `plain_count` + 2) and its count is returned.
    // Off passes the plain samples; Soft and Warm give a count that differs from the plain count by a sample or two in
    // a frame (the two streams are cut at the frame's end at different places) and equals it over many frames.
    std::size_t process(FilterMode mode, const std::int16_t *plain, std::size_t plain_count, const std::int16_t *hq,
                        std::size_t hq_count, std::int16_t *out) {
        std::size_t produced = 0;
        for (std::size_t k = 0; k < hq_count; ++k) {
            ring_[pos_] = static_cast<float>(hq[k]);
            pos_ = (pos_ + 1) % static_cast<std::size_t>(kTaps);
            if (++pending_ < kFactor) {
                continue;
            }
            pending_ = 0;
            double y = 0.0;
            std::size_t at = pos_;
            for (int j = 0; j < kTaps; ++j) {
                at = at == 0 ? static_cast<std::size_t>(kTaps) - 1 : at - 1;
                y += static_cast<double>(taps_[static_cast<std::size_t>(j)]) * static_cast<double>(ring_[at]);
            }
            const double warm = run(highpass_, run(lowpass_, y));
            if (mode != FilterMode::kOff) {
                out[produced++] = to_sample(mode == FilterMode::kWarm ? warm : y);
            }
        }
        if (mode == FilterMode::kOff) {
            for (std::size_t i = 0; i < plain_count; ++i) {
                out[i] = plain[i];
            }
            return plain_count;
        }
        return produced;
    }

  private:
    static constexpr double kPi = 3.14159265358979323846;
    struct Biquad {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    };
    static Biquad biquad(bool high, double frequency, double q) {
        const double w0 = 2.0 * kPi * frequency / kRate;
        const double c = std::cos(w0), alpha = std::sin(w0) / (2.0 * q);
        const double a0 = 1.0 + alpha;
        Biquad f;
        f.b0 = (high ? (1.0 + c) / 2.0 : (1.0 - c) / 2.0) / a0;
        f.b1 = (high ? -(1.0 + c) : 1.0 - c) / a0;
        f.b2 = f.b0;
        f.a1 = -2.0 * c / a0;
        f.a2 = (1.0 - alpha) / a0;
        return f;
    }
    static double run(Biquad &f, double x) {
        const double y = f.b0 * x + f.b1 * f.x1 + f.b2 * f.x2 - f.a1 * f.y1 - f.a2 * f.y2;
        f.x2 = f.x1;
        f.x1 = x;
        f.y2 = f.y1;
        f.y1 = y;
        return y;
    }
    static std::int16_t to_sample(double v) {
        const double r = std::floor(v + 0.5);
        return static_cast<std::int16_t>(r > 32767.0 ? 32767.0 : r < -32768.0 ? -32768.0 : r);
    }

    std::vector<float> ring_; // the newest samples of the high-rate sound, a ring
    std::vector<float> taps_; // the low-pass
    std::size_t pos_ = 0;
    int pending_ = 0; // high-rate samples since the last output sample
    Biquad lowpass_, highpass_;
};

// The chime of an achievement (Step 71): C6, E6, G6, C7, 80 ms each with a quick attack and a decay, the last one
// ringing on, 0.44 s in all (the reference port's). Added to the frame's sound before the volume and the mute, so that
// both apply to it. Starting it again starts it from the beginning.
class Chime {
  public:
    static constexpr std::size_t kNote = 3528;               // samples at 44.1 kHz
    static constexpr std::size_t kLength = 4 * kNote + 5292; // 0.44 s

    void start() { at_ = 0; }
    bool sounding() const { return at_ < kLength; }

    // Adds what comes next to `samples` (held inside the 16 bits).
    void mix(std::int16_t *samples, std::size_t count) {
        static constexpr double kHz[4] = {1046.50, 1318.51, 1567.98, 2093.00};
        constexpr double kPi = 3.14159265358979323846, kRate = 44100.0, kAttack = 0.004 * kRate;
        for (std::size_t i = 0; i < count && at_ < kLength; ++i, ++at_) {
            const std::size_t k = at_ / kNote < 3 ? at_ / kNote : 3;
            const double local = static_cast<double>(at_ - k * kNote);
            const double envelope =
                (local < kAttack ? local / kAttack : 1.0) * std::exp(-local / ((k == 3 ? 0.07 : 0.045) * kRate));
            const double v = std::floor(
                0.22 * 32767.0 * envelope * std::sin(2.0 * kPi * kHz[k] * static_cast<double>(at_) / kRate) + 0.5);
            const double sum = static_cast<double>(samples[i]) + v;
            samples[i] = static_cast<std::int16_t>(sum > 32767.0 ? 32767.0 : sum < -32768.0 ? -32768.0 : sum);
        }
    }

  private:
    std::size_t at_ = kLength;
};

} // namespace pm::app
