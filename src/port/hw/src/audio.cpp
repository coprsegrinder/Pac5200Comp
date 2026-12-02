#include "pm/hw/audio.hpp"

#include "pm/hw/pokey.hpp"

namespace pm::hw {

namespace {

constexpr std::uint32_t kPrescaler64 = 28;
constexpr std::uint32_t kPrescaler15 = 114;
constexpr std::uint8_t kCtl15kHz = 0x01;
constexpr std::uint8_t kCtlHighPass2 = 0x02;
constexpr std::uint8_t kCtlHighPass1 = 0x04;
constexpr std::uint8_t kCtlJoin34 = 0x08;
constexpr std::uint8_t kCtlJoin12 = 0x10;
constexpr std::uint8_t kCtlClock3 = 0x20;
constexpr std::uint8_t kCtlClock1 = 0x40;
constexpr std::uint8_t kCtlPoly9 = 0x80;
constexpr int kUnitsPerVolume = 273; // 16-bit full scale for the sum of four volumes of 15 (centred)

// The channel pairs of the 16-bit mode: (low, high).
bool is_low_of_pair(unsigned k, std::uint8_t ctl) {
    return (k == 0 && (ctl & kCtlJoin12) != 0) || (k == 2 && (ctl & kCtlJoin34) != 0);
}
bool is_high_of_pair(unsigned k, std::uint8_t ctl) {
    return (k == 1 && (ctl & kCtlJoin12) != 0) || (k == 3 && (ctl & kCtlJoin34) != 0);
}
bool counts_machine_clock(unsigned k, std::uint8_t ctl) {
    return (k == 0 && (ctl & kCtlClock1) != 0) || (k == 2 && (ctl & kCtlClock3) != 0);
}

} // namespace

Audio::Audio() : poly4_(1), poly5_(1), poly9_(1), poly17_(1) {}

void Audio::write(std::uint16_t address, std::uint8_t value) {
    if (address < 0xE800 || address > 0xE80F) {
        return;
    }
    const unsigned index = address - 0xE800u;
    if (index < 8) {
        if ((index & 1) == 0) {
            audf_[index / 2] = value;
        } else {
            audc_[index / 2] = value;
        }
    } else if (index == 8) {
        audctl_ = value;
    } else if (index == 9) { // STIMER: every divider starts again
        for (unsigned k = 0; k < 4; ++k) {
            count_[k] = reload(k);
        }
    } else if (index == 15 &&
               (value & 3) == 0) { // SKCTL: both low bits clear holds the polynomial counters at their start
        poly4_ = 1;
        poly5_ = 1;
        poly9_ = 1;
        poly17_ = 1;
    }
}

std::uint32_t Audio::reload(unsigned channel) const {
    if (is_high_of_pair(channel, audctl_)) {
        const std::uint32_t value = static_cast<std::uint32_t>(audf_[channel] << 8 | audf_[channel - 1]);
        return value + (counts_machine_clock(channel - 1, audctl_) ? 7 : 1);
    }
    return audf_[channel] + 1u + (counts_machine_clock(channel, audctl_) ? 3u : 0u);
}

void Audio::fire(unsigned channel) {
    const std::uint8_t audc = audc_[channel];
    const bool gate = (audc & 0x80) != 0 || (poly5_ & 1) != 0;
    if (gate) {
        if ((audc & 0x20) != 0) {
            out_[channel] = !out_[channel];
        } else {
            const bool bit = (audc & 0x40) != 0 ? (poly4_ & 1) != 0
                                                : ((audctl_ & kCtlPoly9) != 0 ? (poly9_ & 1) != 0 : (poly17_ & 1) != 0);
            out_[channel] = bit;
        }
    }
    if (channel == 2 && (audctl_ & kCtlHighPass1) != 0) {
        hp_[0] = out_[0];
    }
    if (channel == 3 && (audctl_ & kCtlHighPass2) != 0) {
        hp_[1] = out_[1];
    }
}

void Audio::tick(bool prescaled64, bool prescaled15) {
    const bool base = (audctl_ & kCtl15kHz) != 0 ? prescaled15 : prescaled64;
    for (unsigned k = 0; k < 4; ++k) {
        if (is_high_of_pair(k, audctl_)) {
            continue; // counted with its low channel
        }
        const bool clock = counts_machine_clock(k, audctl_) ? true : base;
        if (!clock) {
            continue;
        }
        const unsigned target = is_low_of_pair(k, audctl_) ? k + 1 : k;
        if (--count_[target] == 0) {
            count_[target] = reload(target);
            fire(target);
        }
    }
}

unsigned Audio::mix() const {
    unsigned total = 0;
    for (unsigned k = 0; k < 4; ++k) {
        bool high = out_[k];
        if (k == 0 && (audctl_ & kCtlHighPass1) != 0) {
            high = high != hp_[0];
        }
        if (k == 1 && (audctl_ & kCtlHighPass2) != 0) {
            high = high != hp_[1];
        }
        const unsigned volume = audc_[k] & 0x0Fu;
        if ((audc_[k] & 0x10) != 0 || high) {
            total += volume;
        }
    }
    return total;
}

std::size_t Audio::run(std::uint32_t cycles, std::int16_t *samples, std::size_t capacity) {
    std::size_t produced = 0;
    for (std::uint32_t i = 0; i < cycles; ++i) {
        const std::uint32_t t = static_cast<std::uint32_t>(cycle_ % (kPrescaler64 * kPrescaler15));
        tick((t + kPrescalerPhase) % kPrescaler64 == 0, t % kPrescaler15 == 0);
        // the polynomial counters move once per machine cycle
        poly4_ = static_cast<std::uint8_t>((poly4_ >> 1) | (((poly4_ ^ (poly4_ >> 1)) & 1u) << 3));
        poly5_ = static_cast<std::uint8_t>((poly5_ >> 1) | (((poly5_ ^ (poly5_ >> 2)) & 1u) << 4));
        poly9_ = static_cast<std::uint16_t>((poly9_ >> 1) | (((poly9_ ^ (poly9_ >> 5)) & 1u) << 8));
        poly17_ = (poly17_ >> 1) | (((poly17_ ^ (poly17_ >> 5)) & 1u) << 16);
        ++cycle_;
        const unsigned level = mix();
        mix_sum_ += level;
        ++mix_count_;
        if (hq_on_) {
            hq_sum_ += level;
            ++hq_count_;
            hq_phase_ += kSampleRate * kHqFactor;
            if (hq_phase_ >= kMachineClock) {
                hq_phase_ -= kMachineClock;
                const std::int64_t centred =
                    static_cast<std::int64_t>(hq_sum_) * 2 - static_cast<std::int64_t>(hq_count_) * 60;
                hq_.push_back(
                    static_cast<std::int16_t>(centred * kUnitsPerVolume / static_cast<std::int64_t>(hq_count_)));
                hq_sum_ = 0;
                hq_count_ = 0;
            }
        }
        sample_phase_ += kSampleRate;
        if (sample_phase_ >= kMachineClock) {
            sample_phase_ -= kMachineClock;
            if (samples != nullptr && produced < capacity) {
                const std::int64_t centred =
                    static_cast<std::int64_t>(mix_sum_) * 2 - static_cast<std::int64_t>(mix_count_) * 60;
                samples[produced] =
                    static_cast<std::int16_t>(centred * kUnitsPerVolume / static_cast<std::int64_t>(mix_count_));
                ++produced;
            }
            mix_sum_ = 0;
            mix_count_ = 0;
        }
    }
    return produced;
}

std::size_t Audio::render_frame(const Output &out, std::int16_t *samples, std::size_t capacity) {
    const std::uint64_t start = cycle_;
    const std::uint64_t end = start + kCyclesPerFrame;
    std::size_t produced = 0;
    for (unsigned i = 0; i < out.count; ++i) {
        const std::uint16_t address = out.writes[i].address;
        if (address < 0xE800 || address > 0xE80F) {
            continue;
        }
        std::uint64_t at = start + static_cast<std::uint64_t>(out.writes[i].scan_line) * kPrescaler15;
        if (at >= end) {
            at = end - 1;
        }
        if (at >= cycle_) {
            produced += run(static_cast<std::uint32_t>(at + 1 - cycle_),
                            samples != nullptr ? samples + produced : nullptr, capacity - produced);
        }
        write(address, out.writes[i].value);
    }
    if (cycle_ < end) {
        produced += run(static_cast<std::uint32_t>(end - cycle_), samples != nullptr ? samples + produced : nullptr,
                        capacity - produced);
    }
    return produced;
}

std::uint32_t Audio::cycles_until_fire(unsigned channel) const {
    unsigned clock_channel = channel;
    if (is_high_of_pair(channel, audctl_)) {
        clock_channel = channel - 1;
    }
    if (counts_machine_clock(clock_channel, audctl_)) {
        return count_[channel] - 1;
    }
    const bool slow = (audctl_ & kCtl15kHz) != 0;
    const std::uint32_t period = slow ? kPrescaler15 : kPrescaler64;
    const std::uint32_t t = static_cast<std::uint32_t>(cycle_ % (kPrescaler64 * kPrescaler15));
    const std::uint32_t phase = slow ? 0 : kPrescalerPhase;
    const std::uint32_t next = (period - (t + phase) % period) % period;
    return next + (count_[channel] - 1) * period;
}

} // namespace pm::hw
