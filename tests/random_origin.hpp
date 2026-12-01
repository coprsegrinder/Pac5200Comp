#pragma once
// The state of POKEY's 17-bit counter at the first cycle of Altirra's run, from the RANDOM values recorded in Step 49
// (`captures.txt`).
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "pm/hw/pokey.hpp"

namespace pmt {

// The state of POKEY's counter at the first cycle of Altirra's run, from the RANDOM values recorded in Step 49
// (`captures.txt`, lines `R;cycle;value`): the one phase of the 17-bit sequence that gives every value. 0 when there
// are no captures.
inline std::uint32_t random_origin(const char *captures_path) {
    std::vector<std::pair<unsigned long long, std::uint8_t>> samples;
    std::ifstream in(captures_path != nullptr ? captures_path : "");
    std::string line;
    while (std::getline(in, line)) {
        unsigned long long cycle = 0;
        unsigned value = 0;
        if (std::sscanf(line.c_str(), "R;%llu;%u", &cycle, &value) == 2) {
            samples.emplace_back(cycle, static_cast<std::uint8_t>(value));
        }
    }
    if (samples.size() < 20) {
        return 0;
    }
    std::vector<std::uint32_t> sequence(pm::hw::kPolyPeriod);
    pm::hw::Pokey p(1);
    for (std::uint32_t i = 0; i < pm::hw::kPolyPeriod; ++i) {
        sequence[i] = p.state();
        p.advance(1);
    }
    for (std::uint32_t start = 0; start < pm::hw::kPolyPeriod; ++start) {
        bool ok = true;
        for (const auto &s : samples) {
            const std::uint32_t index =
                static_cast<std::uint32_t>((start + (s.first - samples[0].first)) % pm::hw::kPolyPeriod);
            if (static_cast<std::uint8_t>(sequence[index] >> 9) != s.second) {
                ok = false;
                break;
            }
        }
        if (ok) { // the state `samples[0].first` cycles before the first sample
            const unsigned long long back = samples[0].first % pm::hw::kPolyPeriod;
            return sequence[(start + pm::hw::kPolyPeriod - back) % pm::hw::kPolyPeriod];
        }
    }
    return 0;
}

} // namespace pmt
