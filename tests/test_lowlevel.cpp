// The low-level operations of module `common` against the ROM's own routines: every vector of tools/oracle_vectors.py
// was produced by running the ROM routine in the simulator; the C++ translation must give the same registers and the
// same whole RAM image.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "pm/common/lowlevel.hpp"
#include "pm/ram_access.hpp"
#include "pm_test.hpp"

static const char *g_rom_path = nullptr;
static const char *g_vector_path = nullptr;

static std::vector<std::string> split(const std::string &s, char sep) {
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

static void apply(pm::Ram &ram, const std::string &list) {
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
    unsigned cases = 0, bad = 0;
};

PM_TEST(rom_routines_equal_the_cpp_translations) {
    if (g_rom_path == nullptr || g_vector_path == nullptr) {
        PM_SKIP("no ROM or vector file given");
    }
    std::FILE *rf = std::fopen(g_rom_path, "rb");
    std::FILE *vf = std::fopen(g_vector_path, "r");
    if (rf == nullptr || vf == nullptr) {
        if (rf != nullptr) {
            std::fclose(rf);
        }
        if (vf != nullptr) {
            std::fclose(vf);
        }
        PM_SKIP("ROM or vectors not found (run tools/oracle_vectors.py --write)");
    }
    std::vector<std::uint8_t> rom(pm::kRomSize);
    PM_CHECK(std::fread(rom.data(), 1, rom.size(), rf) == rom.size());
    std::fclose(rf);
    const pm::Tables tables = {rom.data()};
    static pm::Ram ram, expected;
    std::vector<std::string> names;
    std::vector<Counts> counts;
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
        const std::string &name = f[0];
        const std::string &cmp = f[1];
        unsigned in_a = 0, in_x = 0, in_y = 0, out_a = 0, out_x = 0, out_y = 0, out_n = 0, out_z = 0;
        std::sscanf(f[2].c_str(), "%x,%x,%x", &in_a, &in_x, &in_y);
        std::sscanf(f[4].c_str(), "%x,%x,%x,%u,%u", &out_a, &out_x, &out_y, &out_n, &out_z);
        const unsigned long stopped = std::strtoul(f[6].c_str(), nullptr, 16);
        std::memset(&ram, 0, sizeof ram);
        apply(ram, f[3]);
        expected = ram;
        apply(expected, f[5]);

        bool ok = true;
        if (name == "speed_step") {
            const pm::common::SpeedResult r = pm::common::speed_step(ram, tables, in_x, in_y);
            ok = r.y == out_y && r.negative == (out_n != 0);
        } else if (name == "speed_accumulate") {
            const pm::common::SpeedResult r =
                pm::common::speed_accumulate(ram, tables, in_x, static_cast<std::uint8_t>(in_a), pm::ram_at(ram, 0xE4));
            ok = r.y == out_y && r.negative == (out_n != 0);
        } else if (name == "step_object") {
            pm::common::step_object(ram, in_x);
        } else if (name == "junction_directions") {
            const std::uint8_t r = pm::common::junction_directions(ram, tables, in_x);
            ok = r == out_a && (r == 0) == (out_z != 0);
        } else if (name == "steer_ghost") {
            ok = pm::common::steer_ghost(ram, tables, in_x) == out_a;
        } else if (name == "update_ghost_stage") {
            pm::common::update_ghost_stage(ram, tables);
        } else if (name == "add_score") {
            ok = pm::common::add_score(ram) == (stopped == 0x8D36);
        } else {
            ok = false;
        }
        (void)cmp;
        const bool same = std::memcmp(&ram, &expected, sizeof ram) == 0;
        std::size_t index = names.size();
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (names[i] == name) {
                index = i;
            }
        }
        if (index == names.size()) {
            names.push_back(name);
            counts.push_back({});
        }
        ++counts[index].cases;
        if (!ok || !same) {
            if (counts[index].bad < 3) {
                std::size_t first = 0;
                while (same == false && first < sizeof ram &&
                       reinterpret_cast<const std::uint8_t *>(&ram)[first] ==
                           reinterpret_cast<const std::uint8_t *>(&expected)[first]) {
                    ++first;
                }
                std::printf("  %s differs: registers %s, RAM %s (first difference at $%04zX) in: %s\n", name.c_str(),
                            ok ? "equal" : "DIFFER", same ? "equal" : "DIFFER", first, text.substr(0, 200).c_str());
            }
            ++counts[index].bad;
        }
    }
    std::fclose(vf);
    for (std::size_t i = 0; i < names.size(); ++i) {
        std::printf("  %-20s %5u cases, %u different\n", names[i].c_str(), counts[i].cases, counts[i].bad);
        PM_CHECK(counts[i].cases >= 100);
        PM_CHECK(counts[i].bad == 0);
    }
    PM_CHECK(names.size() == 7);
}

int main(int argc, char **argv) {
    if (argc > 2) {
        g_rom_path = argv[1];
        g_vector_path = argv[2];
    }
    return pmt::run_all();
}
