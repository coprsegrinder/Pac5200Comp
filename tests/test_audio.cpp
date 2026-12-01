// The audio model against Altirra and against the chip's documented behaviour (Step 50, Stage 78).
//  - the dividers: the writes of the game's start jingle replayed into the model must give, at each of 601 vertical
//  blanks,
//    the cycles until each of the four dividers fires that Altirra's `.pokey` showed (tools/capture_hw.py run audio);
//  - the modes the game does not use (15 kHz, machine clock, 16-bit, polynomial noise, high-pass, forced volume) are
//  checked
//    against the documented periods and polynomial sequences, the 17-bit counter against the one verified with RANDOM;
//  - the game's own sound code (the power-pellet siren of the translated core) produces the pitch its AUDF2 says.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "pm/hw/audio.hpp"
#include "pm/hw/pokey.hpp"
#include "pm/sound/sound.hpp"
#include "pm_test.hpp"

static const char *g_capture_path = nullptr;
static const char *g_recording_dir = nullptr; // `tools/altirra_record.py`: recording.wav and recording.log

namespace {

using pm::hw::Audio;

// Cycles between toggles of a channel's flip-flop, measured over `toggles` toggles after the first one.
std::uint32_t toggle_interval(Audio &a, unsigned channel, unsigned toggles = 6) {
    bool last = a.flip_flop(channel);
    std::uint64_t previous = 0;
    std::uint32_t interval = 0;
    unsigned seen = 0;
    for (std::uint32_t i = 0; i < 2000000 && seen <= toggles; ++i) {
        a.run(1, nullptr, 0);
        if (a.flip_flop(channel) != last) {
            last = a.flip_flop(channel);
            if (seen > 0) {
                const std::uint32_t d = static_cast<std::uint32_t>(a.cycle() - previous);
                if (interval != 0 && d != interval) {
                    return 0; // not regular
                }
                interval = d;
            }
            previous = a.cycle();
            ++seen;
        }
    }
    return interval;
}

void set(Audio &a, unsigned reg, std::uint8_t value) { a.write(static_cast<std::uint16_t>(0xE800 + reg), value); }

} // namespace

PM_TEST(dividers_equal_those_of_altirra_in_the_start_jingle) {
    if (g_capture_path == nullptr) {
        PM_SKIP("no capture file given");
    }
    std::FILE *f = std::fopen(g_capture_path, "r");
    if (f == nullptr) {
        PM_SKIP("captures not found (run tools/capture_hw.py run audio)");
    }
    struct Event {
        unsigned long long cycle;
        int kind; // 0 write, 1 snapshot
        unsigned reg, value;
        unsigned until[4];
    };
    std::vector<Event> events;
    static char line[1 << 16];
    while (std::fgets(line, sizeof line, f) != nullptr) {
        if (line[0] == 'W' && line[1] == ';') {
            Event e = {};
            unsigned long long c = 0;
            std::sscanf(line, "W;%llu;%u;%u", &c, &e.reg, &e.value);
            e.cycle = c;
            e.kind = 0;
            events.push_back(e);
        } else if (line[0] == 'S' && line[1] == ';') {
            Event e = {};
            unsigned long long c = 0;
            std::sscanf(line, "S;%llu;%u,%u,%u,%u", &c, &e.until[0], &e.until[1], &e.until[2], &e.until[3]);
            e.cycle = c;
            e.kind = 1;
            events.push_back(e);
        }
    }
    std::fclose(f);
    if (events.size() < 100) {
        PM_SKIP("no audio captures (run tools/capture_hw.py run audio)");
    }
    // writes first at the same cycle, as in the order of the trace: sort stable by cycle and kind
    for (std::size_t i = 1; i < events.size(); ++i) {
        for (std::size_t j = i;
             j > 0 && (events[j].cycle < events[j - 1].cycle ||
                       (events[j].cycle == events[j - 1].cycle && events[j].kind < events[j - 1].kind));
             --j) {
            const Event t = events[j];
            events[j] = events[j - 1];
            events[j - 1] = t;
        }
    }
    Audio audio;
    unsigned snapshots = 0, matches = 0;
    for (const Event &e : events) {
        if (e.kind == 0) {
            if (audio.cycle() <= e.cycle) {
                audio.run(static_cast<std::uint32_t>(e.cycle + 1 - audio.cycle()), nullptr, 0);
            }
            audio.write(static_cast<std::uint16_t>(0xE800 + e.reg), static_cast<std::uint8_t>(e.value));
        } else {
            if (audio.cycle() < e.cycle) {
                audio.run(static_cast<std::uint32_t>(e.cycle - audio.cycle()), nullptr, 0);
            }
            ++snapshots;
            bool ok = true;
            for (unsigned k = 0; k < 4; ++k) {
                ok = ok && audio.cycles_until_fire(k) == e.until[k];
            }
            matches += ok;
            if (!ok && snapshots - matches <= 3) {
                std::printf("  cycle %llu: model %u %u %u %u, Altirra %u %u %u %u\n", e.cycle,
                            audio.cycles_until_fire(0), audio.cycles_until_fire(1), audio.cycles_until_fire(2),
                            audio.cycles_until_fire(3), e.until[0], e.until[1], e.until[2], e.until[3]);
            }
        }
    }
    std::printf("  %u snapshots of 4 dividers, %u equal\n", snapshots, matches);
    PM_CHECK(snapshots >= 500);
    PM_CHECK(matches == snapshots);
}

PM_TEST(divider_periods_follow_the_chip_in_every_clock_mode) {
    {
        Audio a; // 64 kHz: a toggle every (AUDF + 1) x 28 cycles
        set(a, 1, 0xA8);
        set(a, 0, 9);
        a.run(3000, nullptr, 0);
        PM_CHECK(toggle_interval(a, 0) == 10 * 28);
    }
    {
        Audio a; // 15 kHz: every (AUDF + 1) x 114
        set(a, 8, 0x01);
        set(a, 3, 0xA8);
        set(a, 2, 3);
        a.run(3000, nullptr, 0);
        PM_CHECK(toggle_interval(a, 1) == 4 * 114);
    }
    {
        Audio a; // channel 1 at the machine clock: every AUDF + 4 cycles
        set(a, 8, 0x40);
        set(a, 1, 0xA8);
        set(a, 0, 9);
        a.run(3000, nullptr, 0);
        PM_CHECK(toggle_interval(a, 0) == 13);
    }
    {
        Audio a; // channel 3 at the machine clock
        set(a, 8, 0x20);
        set(a, 5, 0xA8);
        set(a, 4, 20);
        a.run(3000, nullptr, 0);
        PM_CHECK(toggle_interval(a, 2) == 24);
    }
    {
        Audio a; // 16 bit, channels 1 and 2 at 64 kHz: (AUDF2 x 256 + AUDF1 + 1) x 28; the sound is channel 2's
        set(a, 8, 0x10);
        set(a, 3, 0xA8);
        set(a, 0, 0x10);
        set(a, 2, 0x01);
        a.run(30000, nullptr, 0);
        PM_CHECK(toggle_interval(a, 1, 3) == 0x111 * 28);
    }
    {
        Audio a; // 16 bit at the machine clock: + 7
        set(a, 8, 0x50);
        set(a, 3, 0xA8);
        set(a, 0, 0x10);
        set(a, 2, 0x01);
        a.run(3000, nullptr, 0);
        PM_CHECK(toggle_interval(a, 1, 3) == 0x110 + 7);
    }
}

PM_TEST(polynomial_noise_has_the_periods_of_the_counters) {
    // channel 1 at AUDF 0 fires at every tick of the clock and takes the noise bit
    const struct {
        std::uint8_t audc;
        std::uint8_t ctl;
        unsigned period;
        unsigned
            stride; // cycles between fires: 28 (64 kHz) is coprime with 15 but not with 511 (7 x 73), 114 (15 kHz) is
    } cases[] = {{0xC8, 0x00, 15, 28},    // 4-bit polynomial
                 {0x88, 0x81, 511, 114}}; // 9-bit polynomial at the 15 kHz clock
    for (const auto &c : cases) {
        Audio a;
        set(a, 8, c.ctl);
        set(a, 1, c.audc);
        set(a, 0, 0);
        std::vector<int> bits;
        for (unsigned fire = 0; fire < 3 * c.period; ++fire) {
            a.run(c.stride, nullptr, 0);
            bits.push_back(a.flip_flop(0) ? 1 : 0);
        }
        bool periodic = true;
        unsigned ones = 0;
        for (unsigned i = 0; i < c.period; ++i) {
            periodic = periodic && bits[i] == bits[i + c.period] && bits[i] == bits[i + 2 * c.period];
            ones += static_cast<unsigned>(bits[i]);
        }
        PM_CHECK(periodic);
        PM_CHECK(ones == (c.period + 1) / 2); // a maximal sequence has 2^(n-1) ones
    }
    // the 17-bit counter is the one of RANDOM: the bit the channel takes at each fire is bit 0 of Pokey's state
    Audio a;
    set(a, 1, 0x88);
    set(a, 0, 0);
    for (unsigned fire = 0; fire < 400; ++fire) {
        a.run(28, nullptr, 0);
        const unsigned long long t =
            a.cycle() - 1 - (a.cycle() - 1 + Audio::kPrescalerPhase) % 28; // the cycle of the last fire
        PM_CHECK(fire < 1 ||
                 a.flip_flop(0) ==
                     ((pm::hw::Pokey::state_at(static_cast<std::uint32_t>(t % pm::hw::kPolyPeriod)) & 1) != 0));
    }
}

PM_TEST(volume_only_gating_and_the_high_pass_filter) {
    {
        Audio a; // forced volume: the output is the volume whatever the flip-flop does
        set(a, 1, 0x1F);
        std::int16_t s[400] = {};
        const std::size_t n = a.run(20000, s, 400);
        PM_CHECK(n > 100);
        for (std::size_t i = 10; i < n; ++i) {
            PM_CHECK(s[i] == s[10]);
        }
    }
    {
        // the high-pass filter removes the steady part: with channel 3 clocking it, channel 1's tone becomes short
        // pulses
        std::int16_t plain[2000] = {}, filtered[2000] = {};
        for (int pass = 0; pass < 2; ++pass) {
            Audio a;
            set(a, 8, pass == 0 ? 0x00 : 0x04);
            set(a, 1, 0xAF);
            set(a, 0, 9); // channel 1 toggles every 280 cycles
            set(a, 5, 0xA0);
            set(a, 4, 4); // channel 3 fires every 140 cycles (volume 0)
            a.run(10000, nullptr, 0);
            a.run(80000, pass == 0 ? plain : filtered, 2000);
        }
        long long low = plain[0];
        for (int i = 0; i < 1900; ++i) {
            low = plain[i] < low ? plain[i] : low;
        }
        long long mean_plain = 0, mean_filtered = 0;
        for (int i = 0; i < 1900; ++i) {
            mean_plain += plain[i] - low;
            mean_filtered += filtered[i] - low;
        }
        PM_CHECK(mean_plain > 0);
        PM_CHECK(mean_filtered * 10 < mean_plain * 7); // clearly less than the plain tone
    }
}

PM_TEST(a_write_takes_effect_at_the_cycle_of_its_scan_line) {
    // AUDC2 = pure tone and AUDF2 = 3 written in scan line 100 of a frame: the state at the end of the frame is that of
    // a model run by hand to line 100 (cycle 11,400), written, and run on
    Audio a;
    pm::Output out = {};
    out.scan_line = 100;
    pm::write_register(out, 0xE803, 0xA8);
    pm::write_register(out, 0xE802, 3);
    a.render_frame(out, nullptr, 0);
    Audio b;
    b.run(100 * 114 + 1, nullptr, 0); // up to and including the cycle of the write
    set(b, 3, 0xA8);
    set(b, 2, 3);
    b.run(pm::hw::kCyclesPerFrame - 100 * 114 - 1, nullptr, 0);
    PM_CHECK(a.cycle() == pm::hw::kCyclesPerFrame && b.cycle() == a.cycle());
    for (unsigned k = 0; k < 4; ++k) {
        PM_CHECK(a.cycles_until_fire(k) == b.cycles_until_fire(k));
        PM_CHECK(a.flip_flop(k) == b.flip_flop(k));
    }
    // and a write one scan line later gives a different state (the test can tell the cycle)
    Audio c;
    pm::Output later = {};
    later.scan_line = 101;
    pm::write_register(later, 0xE803, 0xA8);
    pm::write_register(later, 0xE802, 3);
    c.render_frame(later, nullptr, 0);
    bool differs = false;
    for (unsigned k = 0; k < 4; ++k) {
        differs = differs || c.cycles_until_fire(k) != a.cycles_until_fire(k) || c.flip_flop(k) != a.flip_flop(k);
    }
    PM_CHECK(differs);
}

PM_TEST(the_games_siren_sounds_at_the_pitch_its_register_says) {
    // the translated power-pellet siren writes AUDF2 every pass: through the log and the audio model each frame's
    // flip-flop of channel 2 must toggle (AUDF2 + 1) x 28 cycles apart
    static pm::Ram ram;
    std::memset(&ram, 0, sizeof ram);
    Audio audio;
    static std::int16_t samples[1000];
    unsigned checked = 0;
    for (unsigned frame = 0; frame < 20; ++frame) {
        pm::Output out = {};
        pm::sound::power_pellet_sound(ram, out);
        std::uint8_t audf2 = 0;
        for (unsigned i = 0; i < out.count; ++i) {
            if (out.writes[i].address == 0xE802) {
                audf2 = out.writes[i].value;
            }
        }
        PM_CHECK(audf2 >= 0x40 && audf2 <= 0x90);
        audio.render_frame(out, samples, 1000);
        // after the frame's writes, count the toggles in the next frame without writes
        unsigned toggles = 0;
        bool last = audio.flip_flop(1);
        for (std::uint32_t c = 0; c < pm::hw::kCyclesPerFrame; ++c) {
            audio.run(1, nullptr, 0);
            if (audio.flip_flop(1) != last) {
                last = audio.flip_flop(1);
                ++toggles;
            }
        }
        const unsigned expected = pm::hw::kCyclesPerFrame / ((audf2 + 1u) * 28u);
        PM_CHECK(toggles + 1 >= expected && toggles <= expected + 1);
        ++checked;
    }
    PM_CHECK(checked == 20);
}

namespace {

struct PokeyWrite {
    std::uint64_t cycle;
    std::uint16_t address;
    std::uint8_t value;
};

bool read_recording(const std::string &dir, std::vector<PokeyWrite> &writes, std::vector<std::int16_t> &wave) {
    std::FILE *log = std::fopen((dir + "/recording.log").c_str(), "r");
    std::FILE *wav = std::fopen((dir + "/recording.wav").c_str(), "rb");
    if (log == nullptr || wav == nullptr) {
        if (log != nullptr) {
            std::fclose(log);
        }
        if (wav != nullptr) {
            std::fclose(wav);
        }
        return false;
    }
    char line[256];
    while (std::fgets(line, sizeof line, log) != nullptr) {
        unsigned address = 0, value = 0;
        unsigned long long frame = 0, vpos = 0, hpos = 0;
        if (std::sscanf(line, "P %x %x f=%llu v=%llu h=%llu", &address, &value, &frame, &vpos, &hpos) == 5) {
            writes.push_back({(frame * 262 + vpos) * 114 + hpos, static_cast<std::uint16_t>(address),
                              static_cast<std::uint8_t>(value)});
        }
    }
    std::fclose(log);
    std::vector<std::uint8_t> bytes;
    std::uint8_t buffer[4096];
    std::size_t n = 0;
    while ((n = std::fread(buffer, 1, sizeof buffer, wav)) > 0) {
        bytes.insert(bytes.end(), buffer, buffer + n);
    }
    std::fclose(wav);
    // RIFF chunks: find "data" (the format is mono, 16 bit, 44,100 Hz as Altirra writes it)
    std::size_t at = 12;
    while (at + 8 <= bytes.size()) {
        const std::uint32_t size =
            static_cast<std::uint32_t>(bytes[at + 4]) | static_cast<std::uint32_t>(bytes[at + 5]) << 8 |
            static_cast<std::uint32_t>(bytes[at + 6]) << 16 | static_cast<std::uint32_t>(bytes[at + 7]) << 24;
        if (std::memcmp(&bytes[at], "data", 4) == 0) {
            for (std::size_t i = at + 8; i + 1 < bytes.size() && i < at + 8 + size; i += 2) {
                wave.push_back(static_cast<std::int16_t>(bytes[i] | bytes[i + 1] << 8));
            }
            return true;
        }
        at += 8 + size;
    }
    return false;
}

} // namespace

PM_TEST(the_model_follows_the_waveform_altirra_recorded) {
    std::vector<PokeyWrite> writes;
    std::vector<std::int16_t> recorded;
    if (g_recording_dir == nullptr || !read_recording(g_recording_dir, writes, recorded) || writes.size() < 100) {
        PM_SKIP("no recording (run tools/altirra_record.py)");
    }
    // the model is fed the same writes at the same cycles and its samples are compared with the recording
    pm::hw::Audio audio;
    std::vector<std::int16_t> model;
    std::uint64_t cycle = 0;
    std::vector<std::int16_t> chunk(4096);
    const auto advance_to = [&](std::uint64_t target) {
        while (cycle < target) {
            const std::uint32_t step = static_cast<std::uint32_t>(target - cycle > 20000 ? 20000 : target - cycle);
            const std::size_t n = audio.run(step, chunk.data(), chunk.size());
            model.insert(model.end(), chunk.begin(), chunk.begin() + static_cast<std::ptrdiff_t>(n));
            cycle += step;
        }
    };
    for (const PokeyWrite &w : writes) {
        advance_to(w.cycle);
        audio.write(w.address, w.value);
    }
    advance_to(writes.back().cycle + 400000);
    // Altirra's output has no constant level (a high-pass filter) and is smoother than the model's: both are
    // high-passed (the mean of 100 ms is subtracted) and smoothed (15 samples). The recording's time base is not the
    // model's cycle count (Altirra's frames are not exactly 29,868 cycles long, so the lag of the recording drifts by
    // tens of samples over the run): the lag is looked for in every window of 7,359 samples (a tenth of a second)
    // around the expected one.
    const auto condition = [](const std::vector<std::int16_t> &in) {
        const long n = static_cast<long>(in.size());
        std::vector<double> sum(static_cast<std::size_t>(n) + 1, 0.0), high(static_cast<std::size_t>(n)),
            out(static_cast<std::size_t>(n));
        for (long i = 0; i < n; ++i) {
            sum[static_cast<std::size_t>(i) + 1] = sum[static_cast<std::size_t>(i)] + in[static_cast<std::size_t>(i)];
        }
        for (long i = 0; i < n; ++i) {
            const long lo = std::max(0L, i - 2205), hi = std::min(n, i + 2206);
            high[static_cast<std::size_t>(i)] =
                in[static_cast<std::size_t>(i)] -
                (sum[static_cast<std::size_t>(hi)] - sum[static_cast<std::size_t>(lo)]) / static_cast<double>(hi - lo);
        }
        for (long i = 0; i < n; ++i) {
            double acc = 0;
            int count = 0;
            for (long k = std::max(0L, i - 7); k <= std::min(n - 1, i + 7); ++k, ++count) {
                acc += high[static_cast<std::size_t>(k)];
            }
            out[static_cast<std::size_t>(i)] = acc / count;
        }
        return out;
    };
    const std::vector<double> m = condition(model), r = condition(recorded);
    unsigned windows = 0, good = 0;
    std::vector<double> correlations, gains;
    for (std::size_t first = 725 * 735; first + 7359 + 200 < recorded.size(); first += 50 * 735) {
        double energy = 0;
        for (std::size_t i = first; i < first + 7359; ++i) {
            energy += r[i] * r[i];
        }
        if (std::sqrt(energy / 7359.0) < 300.0) {
            continue; // silence
        }
        double best = -2, best_gain = 0;
        for (long lag = 1350; lag <= 1650; ++lag) {
            double sxy = 0, sxx = 0, syy = 0;
            for (std::size_t i = first; i < first + 7359; ++i) {
                const double x = m[static_cast<std::size_t>(static_cast<long>(i) + lag)], y = r[i];
                sxy += x * y;
                sxx += x * x;
                syy += y * y;
            }
            const double c = sxy / std::sqrt(sxx * syy + 1e-9);
            if (c > best) {
                best = c;
                best_gain = std::sqrt(syy / (sxx + 1e-9));
            }
        }
        ++windows;
        good += best >= 0.85 ? 1u : 0u;
        if (best < 0.85) {
            std::printf("  frame %zu: correlation %.3f%c", first / 735, best, 10);
        }
        correlations.push_back(best);
        gains.push_back(best_gain);
    }
    std::sort(correlations.begin(), correlations.end());
    std::sort(gains.begin(), gains.end());
    std::printf("  %zu POKEY writes, %zu recorded samples; %u loud windows, %u with correlation >= 0.85, median "
                "correlation %.3f, loudness of "
                "the recording relative to the model %.2f to %.2f (median %.2f)%c",
                writes.size(), recorded.size(), windows, good, correlations[correlations.size() / 2], gains.front(),
                gains.back(), gains[gains.size() / 2], 10);
    PM_CHECK(windows >= 8);
    PM_CHECK(good * 10 >= windows * 8); // at least 80% of the windows follow the recording
}

int main(int argc, char **argv) {
    if (argc > 2) {
        g_capture_path = argv[2];
    }
    if (argc > 3) {
        g_recording_dir = argv[3];
    }
    return pmt::run_all();
}
