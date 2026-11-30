// The hardware subsystems against what the original game saw in Altirra (Step 49, Stage 78): `tools/capture_hw.py`
// records, for every vertical blank of three runs, the player/missile memory, the screen, the HPOS registers the game
// had written and the collision registers the game's next pass read; and the POKEY RANDOM register at every vertical
// blank. The collision model must give the registers Altirra gave, the polynomial counter the RANDOM values.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "pm/hw/hardware.hpp"
#include "pm/hw/pokey.hpp"
#include "pm/ram_access.hpp"
#include "pm_test.hpp"

static const char *g_rom_path = nullptr;
static const char *g_capture_path = nullptr;

namespace {

struct Record {
    unsigned frame = 0;
    std::uint8_t hpos[8] = {};
    std::uint8_t reads[3] = {};
    std::vector<std::uint8_t> pm;
    std::vector<std::uint8_t> screen;
};

struct Sample {
    unsigned long long cycle;
    std::uint8_t value;
};

std::vector<std::uint8_t> from_hex(const std::string &hex) {
    std::vector<std::uint8_t> out;
    for (std::size_t i = 0; i + 1 < hex.size(); i += 2) {
        out.push_back(static_cast<std::uint8_t>(std::strtoul(hex.substr(i, 2).c_str(), nullptr, 16)));
    }
    return out;
}

std::vector<std::string> split(const std::string &s, char sep) {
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

bool load(std::vector<std::uint8_t> &font, std::vector<Record> &records, std::vector<Sample> &samples) {
    std::FILE *f = std::fopen(g_capture_path, "r");
    if (f == nullptr) {
        return false;
    }
    static char line[1 << 14];
    while (std::fgets(line, sizeof line, f) != nullptr) {
        std::string text(line);
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
            text.pop_back();
        }
        const std::vector<std::string> p = split(text, ';');
        if (p[0] == "FONT" && p.size() == 2) {
            font = from_hex(p[1]);
        } else if (p[0] == "F" && p.size() == 6) {
            Record r;
            r.frame = static_cast<unsigned>(std::strtoul(p[1].c_str(), nullptr, 10));
            const std::vector<std::uint8_t> h = from_hex(p[2]);
            for (std::size_t i = 0; i < 8 && i < h.size(); ++i) {
                r.hpos[i] = h[i];
            }
            unsigned a = 0, b = 0, c = 0;
            std::sscanf(p[3].c_str(), "%x,%x,%x", &a, &b, &c);
            r.reads[0] = static_cast<std::uint8_t>(a);
            r.reads[1] = static_cast<std::uint8_t>(b);
            r.reads[2] = static_cast<std::uint8_t>(c);
            r.pm = from_hex(p[4]);
            r.screen = from_hex(p[5]);
            records.push_back(r);
        } else if (p[0] == "R" && p.size() == 3) {
            samples.push_back({std::strtoull(p[1].c_str(), nullptr, 10),
                               static_cast<std::uint8_t>(std::strtoul(p[2].c_str(), nullptr, 10))});
        }
    }
    std::fclose(f);
    return true;
}

} // namespace

PM_TEST(collision_registers_equal_those_altirra_gave_the_game) {
    if (g_rom_path == nullptr || g_capture_path == nullptr) {
        PM_SKIP("no ROM or capture file given");
    }
    std::FILE *rf = std::fopen(g_rom_path, "rb");
    std::vector<std::uint8_t> font;
    std::vector<Record> records;
    std::vector<Sample> samples;
    if (rf == nullptr || !load(font, records, samples) || records.empty()) {
        if (rf != nullptr) {
            std::fclose(rf);
        }
        PM_SKIP("ROM or captures not found (run tools/capture_hw.py)");
    }
    std::vector<std::uint8_t> rom(pm::kRomSize);
    PM_CHECK(std::fread(rom.data(), 1, rom.size(), rf) == rom.size());
    std::fclose(rf);
    const pm::Tables tables = {rom.data()};
    static pm::Ram ram;
    unsigned bad = 0, touches = 0, playfield = 0;
    for (const Record &r : records) {
        std::memset(&ram, 0, sizeof ram);
        for (std::size_t i = 0; i < r.pm.size() && i < 0x500; ++i) {
            pm::ram_at(ram, static_cast<std::uint16_t>(0x2300 + i)) = r.pm[i];
        }
        for (std::size_t i = 0; i < r.screen.size() && i < 0x400; ++i) {
            pm::ram_at(ram, static_cast<std::uint16_t>(0x0C00 + i)) = r.screen[i];
        }
        for (std::size_t i = 0; i < font.size() && i < 0x400; ++i) {
            pm::ram_at(ram, static_cast<std::uint16_t>(0x3000 + i)) = font[i];
        }
        pm::ram_at(ram, 0x05) = 0x01; // SDLST: the game's display list `$9F01`
        pm::ram_at(ram, 0x06) = 0x9F;
        pm::ram_at(ram, 0x07) = 0x3E; // SDMCTL
        pm::hw::Gtia gtia;
        for (unsigned i = 0; i < 8; ++i) {
            gtia.write(static_cast<std::uint16_t>(0xC000 + i), r.hpos[i]);
        }
        gtia.display(ram, tables);
        if (gtia.m1pl() != r.reads[0] || gtia.m2pl() != r.reads[1] || gtia.m2pf() != r.reads[2]) {
            if (bad < 5) {
                std::printf("  frame %u: model %02X,%02X,%02X, Altirra %02X,%02X,%02X\n", r.frame, gtia.m1pl(),
                            gtia.m2pl(), gtia.m2pf(), r.reads[0], r.reads[1], r.reads[2]);
            }
            ++bad;
        }
        touches += (r.reads[0] | r.reads[1]) != 0;
        playfield += r.reads[2] != 0;
    }
    std::printf(
        "  %zu frames, %u with a ghost touching (M1PL, M2PL), %u with a playfield collision (M2PF), %u different\n",
        records.size(), touches, playfield, bad);
    PM_CHECK(bad == 0);
    PM_CHECK(touches >= 10);
    PM_CHECK(playfield >= 5);
}

PM_TEST(register_log_positions_the_sprites_and_hitclr_clears) {
    // a synthetic frame: player 2 and missile 1 meet on scan line 100 only when HPOS puts them together
    static pm::Ram ram;
    std::memset(&ram, 0, sizeof ram);
    const std::uint8_t rom_dummy[pm::kRomSize] = {};
    const pm::Tables tables = {rom_dummy};
    pm::ram_at(ram, 0x07) = 0x3E;
    pm::ram_at(ram, 0x2300 + 100) = 0x08;         // missile 1: bits 3 and 2 -> its left clock only (bit 3)
    pm::ram_at(ram, 0x2400 + 0x200 + 100) = 0x80; // player 2: the leftmost pixel
    pm::Output out = {};
    pm::write_register(out, 0xC002, 100); // HPOSP2
    pm::write_register(out, 0xC005, 99);  // HPOSM1: one clock left of the player's pixel
    pm::hw::Hardware hardware;
    hardware.end_pass(out, ram, tables);
    PM_CHECK(hardware.reads().m1pl == 0);
    std::memset(&out, 0, sizeof out);
    pm::write_register(out, 0xC005, 100); // the missile's left clock on the player's pixel
    hardware.end_pass(out, ram, tables);
    PM_CHECK(hardware.reads().m1pl == 0x04);
    PM_CHECK(hardware.reads().m2pl == 0);
    std::memset(&out, 0, sizeof out);
    hardware.end_pass(out, ram, tables); // the registers keep what they hold until HITCLR
    PM_CHECK(hardware.reads().m1pl == 0x04);
    std::memset(&out, 0, sizeof out);
    pm::write_register(out, 0xC01E, 0); // HITCLR in the pass, then the sprites move away
    pm::write_register(out, 0xC005, 120);
    hardware.end_pass(out, ram, tables);
    PM_CHECK(hardware.reads().m1pl == 0);
    PM_CHECK(hardware.frame() == 4);
    // the right clock of a missile: bit 2 of the pair only, the player's leftmost pixel one clock to the right
    pm::ram_at(ram, 0x2300 + 100) = 0x04;
    std::memset(&out, 0, sizeof out);
    pm::write_register(out, 0xC005, 99);
    hardware.end_pass(out, ram, tables);
    PM_CHECK(hardware.reads().m1pl == 0x04);
    // RANDOM comes from the counter and the frame number
    PM_CHECK(hardware.reads().random == pm::hw::random_for_frame(pm::hw::Pokey(), 5, pm::hw::kReadCycle));
}

PM_TEST(playfield_pixel_values_set_the_playfield_bits) {
    // not seen in a trace (the bonus symbol, the fourth colour): the 2-bit pixel of a mode-4 glyph under missile 2 sets
    // PF0 for 1, PF1 for 2, PF2 for 3, PF3 for 3 in a glyph with bit 7 set; value 0 is the background
    static pm::Ram ram;
    const std::uint8_t rom_dummy[pm::kRomSize] = {};
    const pm::Tables tables = {rom_dummy};
    const std::uint8_t pixels[4] = {0x00, 0x40, 0x80, 0xC0}; // the first of the four pixels of a glyph line
    for (unsigned value = 0; value < 4; ++value) {
        for (unsigned inverse = 0; inverse < 2; ++inverse) {
            std::memset(&ram, 0, sizeof ram);
            pm::ram_at(ram, 0x05) = 0x00; // the game's display list is in the ROM: use a RAM list of one mode-4 line
            pm::ram_at(ram, 0x06) = 0x04;
            pm::ram_at(ram, 0x0400) = 0x44; // mode 4 with a screen address
            pm::ram_at(ram, 0x0401) = 0x00;
            pm::ram_at(ram, 0x0402) = 0x0C;
            pm::ram_at(ram, 0x0403) = 0x41; // jump and wait for the vertical blank
            pm::ram_at(ram, 0x0404) = 0x00;
            pm::ram_at(ram, 0x0405) = 0x04;
            pm::ram_at(ram, 0x07) = 0x3E;
            pm::ram_at(ram, 0x0C00) = static_cast<std::uint8_t>(5 | (inverse != 0 ? 0x80 : 0)); // glyph 5 at column 0
            pm::ram_at(ram, 0x3000 + 5 * 8 + 3) = pixels[value]; // its line 3 (scan line 11)
            pm::ram_at(ram, 0x2300 + 11) = 0x30;                 // missile 2: both clocks
            pm::hw::Gtia gtia;
            gtia.write(0xC006, 0x30); // HPOSM2: the first playfield clock
            gtia.display(ram, tables);
            unsigned want = 0;
            if (value == 1) {
                want = 1;
            } else if (value == 2) {
                want = 2;
            } else if (value == 3) {
                want = inverse != 0 ? 8 : 4;
            }
            PM_CHECK(gtia.m2pf() == want);
            gtia.write(0xC01E, 0); // HITCLR
            PM_CHECK(gtia.m2pf() == 0);
        }
    }
}

PM_TEST(pokey_random_equals_the_register_altirra_gave) {
    if (g_capture_path == nullptr) {
        PM_SKIP("no capture file given");
    }
    std::vector<std::uint8_t> font;
    std::vector<Record> records;
    std::vector<Sample> samples;
    if (!load(font, records, samples) || samples.size() < 20) {
        PM_SKIP("no RANDOM samples (run tools/capture_hw.py run random)");
    }
    // the counter is a maximal 17-bit register: find the one phase of its sequence that gives every recorded value
    std::vector<std::uint32_t> sequence(pm::hw::kPolyPeriod);
    pm::hw::Pokey p(1);
    for (std::uint32_t i = 0; i < pm::hw::kPolyPeriod; ++i) {
        sequence[i] = p.state();
        p.advance(1);
    }
    PM_CHECK(p.state() == 1); // the period is 2^17 - 1
    unsigned matches = 0;
    std::uint32_t phase = 0;
    for (std::uint32_t start = 0; start < pm::hw::kPolyPeriod; ++start) {
        bool ok = true;
        for (const Sample &s : samples) {
            const std::uint32_t index =
                static_cast<std::uint32_t>((start + (s.cycle - samples[0].cycle)) % pm::hw::kPolyPeriod);
            if (static_cast<std::uint8_t>(sequence[index] >> 9) != s.value) {
                ok = false;
                break;
            }
        }
        if (ok) {
            ++matches;
            phase = start;
        }
    }
    std::printf("  %zu samples over %llu cycles: %u phase(s) of the counter fit, phase %u\n", samples.size(),
                samples.back().cycle - samples.front().cycle, matches, phase);
    PM_CHECK(matches == 1);
    // the class reproduces it: from the state at the first sample, `advance` by the cycle differences
    pm::hw::Pokey q(sequence[phase]);
    PM_CHECK(q.random() == samples[0].value);
    for (std::size_t i = 1; i < samples.size(); ++i) {
        q.advance(static_cast<std::uint32_t>(samples[i].cycle - samples[i - 1].cycle));
        PM_CHECK(q.random() == samples[i].value);
    }
    PM_CHECK(pm::hw::kCyclesPerFrame == 29868);                       // 262 lines of 114 cycles
    PM_CHECK(pm::hw::kReadCycle > 4000 && pm::hw::kReadCycle < 7200); // within the range measured in the trace
    // the frame helper: the counter advanced by whole frames
    const pm::hw::Pokey start(sequence[phase]);
    PM_CHECK(pm::hw::random_for_frame(start, 0, 0) == start.random());
    pm::hw::Pokey r = start;
    r.advance(3 * pm::hw::kCyclesPerFrame + 17);
    PM_CHECK(pm::hw::random_for_frame(start, 3, 17) == r.random());
}

int main(int argc, char **argv) {
    if (argc > 2) {
        g_rom_path = argv[1];
        g_capture_path = argv[2];
    }
    return pmt::run_all();
}
