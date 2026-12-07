// The Sound page's output filter (Step 63): the plain sound is never changed by the high-rate copy, the filters'
// response on sine waves, the 32 kHz tone of the title screen (heard near 12 kHz in the plain samples) is gone in
// Soft, the counts of samples agree over many frames, and Off passes the plain samples.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "../src/port/app/sound.hpp"
#include "pm/hw/audio.hpp"
#include "pm_test.hpp"

using pm::app::FilterMode;
using pm::app::OutputFilter;
using pm::hw::Audio;

namespace {

constexpr double kPi = 3.14159265358979323846;

// The amplitude of the component of `x` (samples at `rate`) at `frequency`, after skipping the first `skip` samples.
double amplitude(const std::vector<std::int16_t> &x, double rate, double frequency, std::size_t skip) {
    double re = 0, im = 0;
    std::size_t n = 0;
    for (std::size_t i = skip; i < x.size(); ++i, ++n) {
        const double a = 2 * kPi * frequency * static_cast<double>(i) / rate;
        re += x[i] * std::cos(a);
        im += x[i] * std::sin(a);
    }
    return n == 0 ? 0 : 2 * std::sqrt(re * re + im * im) / static_cast<double>(n);
}

double db(double ratio) { return 20 * std::log10(ratio + 1e-12); }

// A sine of `frequency` at the high rate (176.4 kHz), `seconds` long, amplitude 10,000, through the filter in frames
// of 3,000 high-rate samples; the output at 44.1 kHz.
std::vector<std::int16_t> through(FilterMode mode, double frequency, double seconds) {
    OutputFilter filter;
    const double hq_rate = 44100.0 * OutputFilter::kFactor;
    const std::size_t total = static_cast<std::size_t>(seconds * hq_rate);
    std::vector<std::int16_t> hq(total), out;
    for (std::size_t i = 0; i < total; ++i) {
        hq[i] = static_cast<std::int16_t>(10000 * std::sin(2 * kPi * frequency * static_cast<double>(i) / hq_rate));
    }
    std::vector<std::int16_t> chunk(4000);
    for (std::size_t at = 0; at < total; at += 3000) {
        const std::size_t n = std::min<std::size_t>(3000, total - at);
        const std::size_t got = filter.process(mode, nullptr, 0, hq.data() + at, n, chunk.data());
        out.insert(out.end(), chunk.begin(), chunk.begin() + static_cast<long>(got));
    }
    return out;
}

double gain_db(FilterMode mode, double frequency) {
    const std::vector<std::int16_t> y = through(mode, frequency, 0.5);
    return db(amplitude(y, 44100.0, frequency, 4000) / 10000.0);
}

} // namespace

PM_TEST(the_high_rate_copy_never_changes_the_plain_samples) {
    Audio plain, with_hq;
    with_hq.enable_hq(true);
    const std::uint16_t writes[][2] = {{0xE800, 40}, {0xE801, 0xA8}, {0xE802, 0}, {0xE803, 0xA4}};
    for (const auto &w : writes) {
        plain.write(w[0], static_cast<std::uint8_t>(w[1]));
        with_hq.write(w[0], static_cast<std::uint8_t>(w[1]));
    }
    std::vector<std::int16_t> a(40000), b(40000);
    const std::size_t na = plain.run(29868 * 20, a.data(), a.size());
    const std::size_t nb = with_hq.run(29868 * 20, b.data(), b.size());
    PM_CHECK(na == nb && na > 10000);
    PM_CHECK(a == b);
    const std::size_t nh = with_hq.hq_samples().size();
    PM_CHECK(nh >= 4 * na && nh <= 4 * na + 3); // four times as many, to within a sample of the cut
}

PM_TEST(soft_passes_the_hearing_range_and_stops_what_would_fold_down) {
    PM_CHECK(std::fabs(gain_db(FilterMode::kSoft, 1000)) < 0.2);
    PM_CHECK(std::fabs(gain_db(FilterMode::kSoft, 10000)) < 0.5);
    PM_CHECK(gain_db(FilterMode::kSoft, 15000) > -1.5);
    PM_CHECK(gain_db(FilterMode::kSoft, 26000) < -40); // folds down to 18 kHz without it
    PM_CHECK(gain_db(FilterMode::kSoft, 32000) < -60); // the title screen's tone
}

PM_TEST(warm_cuts_the_top_and_the_bottom_like_a_small_speaker) {
    const double soft_1k = gain_db(FilterMode::kSoft, 1000);
    PM_CHECK(std::fabs(gain_db(FilterMode::kWarm, 1000) - soft_1k) < 1.0);
    PM_CHECK(std::fabs(gain_db(FilterMode::kWarm, 3000) - soft_1k) < 3.0);
    PM_CHECK(gain_db(FilterMode::kWarm, 5000) < -2.0 && gain_db(FilterMode::kWarm, 5000) > -4.5); // the corner
    PM_CHECK(gain_db(FilterMode::kWarm, 10000) < -10);
    PM_CHECK(gain_db(FilterMode::kWarm, 12000) < -15);
    PM_CHECK(gain_db(FilterMode::kWarm, 140) < -2.0 && gain_db(FilterMode::kWarm, 140) > -4.5); // the corner
    PM_CHECK(gain_db(FilterMode::kWarm, 50) < -6);
}

PM_TEST(the_32_kilohertz_tone_is_heard_near_12_kilohertz_in_the_plain_samples_and_not_in_soft) {
    Audio audio;
    audio.enable_hq(true);
    audio.write(0xE800, 0);    // AUDF1 = 0: 1,789,773 / 56 = 31,960 Hz (the alias is at 44,100 - 31,960 = 12,140 Hz)
    audio.write(0xE801, 0xA8); // AUDC1: pure tone, volume 8
    std::vector<std::int16_t> plain(60000);
    std::vector<std::int16_t> soft, chunk(4000);
    OutputFilter filter;
    std::size_t plain_total = 0;
    for (int frame = 0; frame < 60; ++frame) {
        audio.clear_hq();
        const std::size_t n = audio.run(29868, plain.data() + plain_total, plain.size() - plain_total);
        plain_total += n;
        const std::size_t got = filter.process(FilterMode::kSoft, nullptr, 0, audio.hq_samples().data(),
                                               audio.hq_samples().size(), chunk.data());
        soft.insert(soft.end(), chunk.begin(), chunk.begin() + static_cast<long>(got));
    }
    plain.resize(plain_total);
    const double plain_alias = amplitude(plain, 44100.0, 12139.8, 2000);
    const double soft_alias = amplitude(soft, 44100.0, 12139.8, 2000);
    std::printf("  the tone near 12.14 kHz: plain %.1f, soft %.1f (%.1f dB down)%c", plain_alias, soft_alias,
                db(soft_alias / plain_alias), 10);
    PM_CHECK(plain_alias > 100);                  // it is there in the plain samples
    PM_CHECK(db(soft_alias / plain_alias) < -30); // and gone in Soft
}

PM_TEST(soft_gives_as_many_samples_as_the_plain_sound_over_many_frames_and_off_is_the_plain_sound) {
    Audio audio;
    audio.enable_hq(true);
    audio.write(0xE800, 40);
    audio.write(0xE801, 0xA8);
    OutputFilter filter, off_filter;
    std::vector<std::int16_t> plain(2000), out(2000);
    std::size_t plain_total = 0, soft_total = 0;
    for (int frame = 0; frame < 300; ++frame) {
        audio.clear_hq();
        const std::size_t n = audio.run(29868, plain.data(), plain.size());
        const std::size_t soft = filter.process(FilterMode::kSoft, plain.data(), n, audio.hq_samples().data(),
                                                audio.hq_samples().size(), out.data());
        PM_CHECK(soft + 2 >= n && soft <= n + 2); // a frame differs by a sample or two at most
        plain_total += n;
        soft_total += soft;
        const std::size_t off = off_filter.process(FilterMode::kOff, plain.data(), n, audio.hq_samples().data(),
                                                   audio.hq_samples().size(), out.data());
        PM_CHECK(off == n);
        for (std::size_t i = 0; i < n; ++i) {
            PM_CHECK(out[i] == plain[i]);
        }
    }
    PM_CHECK(soft_total + 4 >= plain_total && soft_total <= plain_total + 4); // and over the run the same count
}

namespace {

std::uint64_t fnv(std::uint64_t h, const std::vector<std::int16_t> &v) {
    for (const std::int16_t x : v) {
        h = (h ^ static_cast<std::uint16_t>(x)) * 1099511628211ULL;
    }
    return h;
}

} // namespace

PM_TEST(the_filters_the_chime_and_the_gain_give_the_samples_they_gave_when_they_were_approved) {
    // pinned (made by running them once; the tests above say what the numbers must be): any change of a tap, a corner,
    // a note, an envelope or a step of the volume changes a sample, and fails here
    std::uint64_t filters = 1469598103934665603ULL;
    for (const FilterMode mode : {FilterMode::kOff, FilterMode::kSoft, FilterMode::kWarm}) {
        for (const double frequency : {120.0, 440.0, 1000.0, 5000.0, 9000.0, 14000.0, 20000.0}) {
            filters = fnv(filters, through(mode, frequency, 0.04));
        }
    }
    for (const FilterMode mode :
         {FilterMode::kSoft, FilterMode::kWarm}) { // noise: a tone cannot tell every term of a corner
        OutputFilter noisy;
        std::vector<std::int16_t> hq(OutputFilter::kFactor * 600), out(2000);
        std::uint32_t seed = 12345;
        for (std::int16_t &v : hq) {
            seed = seed * 1664525u + 1013904223u;
            v = static_cast<std::int16_t>(static_cast<int>(seed >> 18) - 8192);
        }
        const std::size_t got = noisy.process(mode, nullptr, 0, hq.data(), hq.size(), out.data());
        out.resize(got);
        filters = fnv(filters, out);
    }
    std::uint64_t chime = 1469598103934665603ULL;
    {
        pm::app::Chime c;
        c.start();
        std::vector<std::int16_t> frame(735, 1000);
        while (c.sounding()) {
            c.mix(frame.data(), frame.size());
            chime = fnv(chime, frame);
            std::fill(frame.begin(), frame.end(), static_cast<std::int16_t>(1000));
        }
        std::vector<std::int16_t> loud(5000, 32000); // held inside the 16 bits
        c.start();
        c.mix(loud.data(), loud.size());
        chime = fnv(chime, loud);
    }
    std::uint64_t gain = 1469598103934665603ULL;
    for (int steps = 0; steps <= 10; ++steps) {
        for (int mute = 0; mute < 2; ++mute) {
            pm::app::SoundStage stage;
            stage.set_volume(steps);
            stage.set_mute(mute != 0);
            for (int frame = 0; frame < 3; ++frame) {
                std::vector<std::int16_t> samples(147);
                for (std::size_t i = 0; i < samples.size(); ++i) {
                    samples[i] = static_cast<std::int16_t>(static_cast<int>(i) * 220 - 16000);
                }
                stage.process(samples.data(), samples.size());
                gain = fnv(gain, samples);
            }
            stage.set_volume(
                10); // back to the full volume: the gain rises to 1 over a frame, then leaves the samples be
            stage.set_mute(false);
            for (int frame = 0; frame < 2; ++frame) {
                std::vector<std::int16_t> samples(147, 12000);
                stage.process(samples.data(), samples.size());
                gain = fnv(gain, samples);
            }
        }
    }
    const std::uint64_t want[3] = {0x09563d3760cbbe47ULL, 0xf7562b53bee93aa7ULL, 0xea795f8e492a341bULL};
    const std::uint64_t got[3] = {filters, chime, gain};
    for (int i = 0; i < 3; ++i) {
        if (got[i] != want[i]) {
            std::printf("  %s: %016llx, pinned %016llx\n",
                        i == 0   ? "filters"
                        : i == 1 ? "chime"
                                 : "gain",
                        static_cast<unsigned long long>(got[i]), static_cast<unsigned long long>(want[i]));
        }
        PM_CHECK(got[i] == want[i]);
    }
}

int main() { return pmt::run_all(); }
