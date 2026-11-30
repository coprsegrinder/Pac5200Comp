#pragma once
// The oracle vectors of tools/oracle_vectors.py (one line per run of a ROM routine in the simulator) and the loop that
// checks a C++ translation against them: the registers named by the handler and the whole 16 KB RAM image.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "pm/ram.hpp"
#include "pm/ram_access.hpp"
#include "pm/rom.hpp"
#include "pm/tables.hpp"
#include "pm_test.hpp"

namespace oracle {

struct Vector {
    std::string name;
    unsigned in_a = 0, in_x = 0, in_y = 0;
    unsigned out_a = 0, out_x = 0, out_y = 0, out_n = 0, out_z = 0;
    unsigned long stopped = 0;
};

// What a handler says about one vector: it does not know the routine, or whether the registers agreed.
enum class Result { kUnknown, kEqual, kDiffer };

using Handler = std::function<Result(const Vector &, pm::Ram &, const pm::Tables &)>;

inline std::vector<std::string> split(const std::string &s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (const char c : s) {
        if (c == sep) {
            out.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    out.push_back(cur);
    return out;
}

inline void apply(pm::Ram &ram, const std::string &list) {
    for (const std::string &tok : split(list, ' ')) {
        if (tok.empty()) {
            continue;
        }
        const unsigned long addr = std::strtoul(tok.substr(0, 4).c_str(), nullptr, 16);
        const unsigned long value = std::strtoul(tok.substr(5).c_str(), nullptr, 16);
        pm::ram_at(ram, static_cast<std::uint16_t>(addr)) = static_cast<std::uint8_t>(value);
    }
}

struct Counts {
    std::string name;
    unsigned cases = 0, bad = 0;
};

// Runs every vector the handler knows. Returns the counts per routine (empty when the ROM or the file is missing, after
// PM_SKIP-ing is left to the caller through `found`).
inline std::vector<Counts> run_vectors(const char *rom_path, const char *vector_path, const Handler &handler,
                                       bool &found) {
    found = false;
    std::vector<Counts> counts;
    if (rom_path == nullptr || vector_path == nullptr) {
        return counts;
    }
    std::FILE *rf = std::fopen(rom_path, "rb");
    std::FILE *vf = std::fopen(vector_path, "r");
    if (rf == nullptr || vf == nullptr) {
        if (rf != nullptr) {
            std::fclose(rf);
        }
        if (vf != nullptr) {
            std::fclose(vf);
        }
        return counts;
    }
    found = true;
    std::vector<std::uint8_t> rom(pm::kRomSize);
    const bool rom_ok = std::fread(rom.data(), 1, rom.size(), rf) == rom.size();
    std::fclose(rf);
    if (!rom_ok) {
        std::fclose(vf);
        counts.push_back({"ROM unreadable", 1, 1});
        return counts;
    }
    const pm::Tables tables = {rom.data()};
    static pm::Ram ram, expected;
    char line[4096];
    while (std::fgets(line, sizeof line, vf) != nullptr) {
        std::string text(line);
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
            text.pop_back();
        }
        const std::vector<std::string> f = split(text, ';');
        if (f.size() != 7) {
            continue;
        }
        Vector v;
        v.name = f[0];
        std::sscanf(f[2].c_str(), "%x,%x,%x", &v.in_a, &v.in_x, &v.in_y);
        std::sscanf(f[4].c_str(), "%x,%x,%x,%u,%u", &v.out_a, &v.out_x, &v.out_y, &v.out_n, &v.out_z);
        v.stopped = std::strtoul(f[6].c_str(), nullptr, 16);
        std::memset(&ram, 0, sizeof ram);
        apply(ram, f[3]);
        expected = ram;
        apply(expected, f[5]);

        const Result r = handler(v, ram, tables);
        if (r == Result::kUnknown) {
            continue;
        }
        const bool same = std::memcmp(&ram, &expected, sizeof ram) == 0;
        std::size_t index = counts.size();
        for (std::size_t i = 0; i < counts.size(); ++i) {
            if (counts[i].name == v.name) {
                index = i;
            }
        }
        if (index == counts.size()) {
            counts.push_back({v.name, 0, 0});
        }
        ++counts[index].cases;
        if (r == Result::kDiffer || !same) {
            if (counts[index].bad < 3) {
                std::size_t first = 0;
                while (!same && first < sizeof ram &&
                       reinterpret_cast<const std::uint8_t *>(&ram)[first] ==
                           reinterpret_cast<const std::uint8_t *>(&expected)[first]) {
                    ++first;
                }
                std::printf("  %s differs: registers %s, RAM %s (first difference at $%04zX) in: %s\n", v.name.c_str(),
                            r == Result::kEqual ? "equal" : "DIFFER", same ? "equal" : "DIFFER", first,
                            text.substr(0, 200).c_str());
            }
            ++counts[index].bad;
        }
    }
    std::fclose(vf);
    for (const Counts &c : counts) {
        std::printf("  %-22s %5u cases, %u different\n", c.name.c_str(), c.cases, c.bad);
    }
    return counts;
}

} // namespace oracle
