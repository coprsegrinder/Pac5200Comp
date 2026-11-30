#include "pm/hw/pokey.hpp"

namespace pm::hw {

void Pokey::advance(std::uint32_t cycles) {
    std::uint32_t s = state_;
    for (std::uint32_t i = cycles % kPolyPeriod; i > 0; --i) {
        const std::uint32_t feedback = (s ^ (s >> 5)) & 1u;
        s = (s >> 1) | (feedback << 16);
    }
    state_ = s;
}

std::uint32_t Pokey::state_at(std::uint32_t position) {
    Pokey p(1);
    p.advance(position);
    return p.state();
}

std::uint8_t random_for_frame(const Pokey &start, std::uint64_t frame, std::uint32_t read_cycle) {
    Pokey p = start;
    // frames are advanced modulo the period of the counter so that the cost does not grow with the frame number
    const std::uint64_t cycles = frame * kCyclesPerFrame + read_cycle;
    p.advance(static_cast<std::uint32_t>(cycles % kPolyPeriod));
    return p.random();
}

} // namespace pm::hw
