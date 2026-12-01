// The timing shadow against Altirra (Step 56): `tools/capture_timing.py` records, every time the processor of the
// original game reaches one of a few addresses (the firmware's NMI and vertical blank, the game's handlers, the main
// loop's pass and its main steps), the frame, scan line and cycle. The shadow, started from the state Altirra had at a
// vertical blank of the title screen
// (`analysis/step56/state300.txt`, `ram300.bin`) runs the original code and must reach the same addresses at the same
// cycles.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "pm/hw/shadow.hpp"
#include "pm_test.hpp"
#include "random_origin.hpp"

static const char *g_rom_path = nullptr;
static const char *g_firmware_path = nullptr;
static const char *g_dir = nullptr;
static const char *g_capture_path = nullptr;
static const char *g_entry_ram_path = nullptr;

namespace {

struct Event {
    std::uint16_t pc;
    std::uint64_t cycle;
};

std::vector<std::uint8_t> read_file(const std::string &path) {
    std::vector<std::uint8_t> data;
    std::FILE *f = std::fopen(path.c_str(), "rb");
    if (f == nullptr) {
        return data;
    }
    std::uint8_t buffer[4096];
    std::size_t n = 0;
    while ((n = std::fread(buffer, 1, sizeof buffer, f)) > 0) {
        data.insert(data.end(), buffer, buffer + n);
    }
    std::fclose(f);
    return data;
}

std::vector<Event> load_events(const std::string &path) {
    std::vector<Event> events;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        unsigned pc = 0;
        unsigned long long f = 0, v = 0, h = 0;
        if (std::sscanf(line.c_str(), "T %x f=%llu v=%llu h=%llu", &pc, &f, &v, &h) == 4) {
            if (pc == 0x85D1 && v != 251) {
                continue; // an artifact of the key poke in the capture (the trace of the entry the poke bypassed is
                          // logged late)
            }
            events.push_back({static_cast<std::uint16_t>(pc), (f * pm::hw::kFrameLines + v) * pm::hw::kLineCycles + h});
        }
    }
    return events;
}

// The values the original read from RANDOM at `$9A47` (the accumulator at the instruction after it, `R aa f= v= h=`)
// with the time of that instruction.
std::vector<std::pair<std::uint64_t, std::uint8_t>> load_random_reads(const std::string &path) {
    std::vector<std::pair<std::uint64_t, std::uint8_t>> reads;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        unsigned value = 0;
        unsigned long long f = 0, v = 0, h = 0;
        if (std::sscanf(line.c_str(), "R %x f=%llu v=%llu h=%llu", &value, &f, &v, &h) == 4) {
            reads.emplace_back((f * pm::hw::kFrameLines + v) * pm::hw::kLineCycles + h,
                               static_cast<std::uint8_t>(value));
        }
    }
    return reads;
}

struct Collector : pm::hw::ShadowObserver {
    std::set<std::uint16_t> watch;
    std::vector<Event> events;
    std::FILE *trace = nullptr; // debugging: every instruction the shadow runs
    bool pressed = false;
    bool dumped_ram = false;
    pm::hw::Shadow *shadow = nullptr;
    std::uint64_t poke_frame[2] = {0, 0}; // the two scripted board clears (`bx -n ... e 3e 01; e 3c 03` of the capture)
    unsigned pokes = 0;
    // the captures press START at the first vertical blank handler from frame 700: the key handler is entered instead,
    // with the key in A
    void boundary(pm::hw::Cpu6502 &cpu, std::uint64_t cycle) override {
        if (shadow != nullptr && std::getenv("PM_SHADOW_DUMP") != nullptr && !dumped_ram && cpu.pc == 0x85D1 &&
            cycle / pm::hw::kFrameCycles >= static_cast<std::uint64_t>(std::atoi(std::getenv("PM_SHADOW_DUMP")))) {
            dumped_ram = true; // the RAM at the deferred vertical-blank handler of that frame, as the captures of the
                               // frames take it
            if (std::FILE *f = std::fopen((std::string(g_dir) + "/shadow_ram.bin").c_str(), "wb")) {
                std::fwrite(&shadow->ram(), 1, sizeof(pm::Ram), f);
                std::fclose(f);
            }
        }
        if (shadow != nullptr && pokes < 2 && poke_frame[pokes] != 0 && cpu.pc == 0x85D1 &&
            cycle / pm::hw::kFrameCycles >= poke_frame[pokes]) {
            shadow->poke(0x3E, 0x01); // the dot counter one short of a cleared board
            shadow->poke(0x3C, 0x03);
            ++pokes;
        }
        if (!pressed && cpu.pc == 0x85D1 && cycle / pm::hw::kFrameCycles >= 700) {
            pressed = true;
            cpu.a = 0x0C;
            cpu.pc = 0x85E5;
        }
    }
    std::vector<std::pair<std::uint64_t, std::uint8_t>>
        random_reads; // the reads of the ghost-target routine: cycle and value
    void random_read(std::uint64_t cycle) override {
        if (shadow != nullptr && shadow->cpu().pc == 0x9A4A) {
            random_reads.emplace_back(cycle, shadow->random_at(cycle));
        }
        if (shadow != nullptr && std::getenv("PM_SHADOW_RANDOM") != nullptr &&
            cycle / pm::hw::kFrameCycles >= static_cast<std::uint64_t>(std::atoi(std::getenv("PM_SHADOW_RANDOM")))) {
            std::printf("  RANDOM read at frame %llu line %llu cycle %llu: %02X pc %04X%c",
                        static_cast<unsigned long long>(cycle / pm::hw::kFrameCycles),
                        static_cast<unsigned long long>(cycle / pm::hw::kLineCycles % pm::hw::kFrameLines),
                        static_cast<unsigned long long>(cycle % pm::hw::kLineCycles), shadow->random_at(cycle),
                        shadow->cpu().pc, 10);
        }
    }
    void instruction(std::uint16_t pc, std::uint64_t cycle) override {
        if (trace != nullptr) {
            std::fprintf(trace, "%04X %llu %llu %llu%c", pc,
                         static_cast<unsigned long long>(cycle / pm::hw::kFrameCycles),
                         static_cast<unsigned long long>(cycle / pm::hw::kLineCycles % pm::hw::kFrameLines),
                         static_cast<unsigned long long>(cycle % pm::hw::kLineCycles), 10);
        }
        if (watch.count(pc) != 0) {
            events.push_back({pc, cycle});
        }
    }
};

} // namespace

PM_TEST(the_shadow_reaches_the_addresses_altirra_reached_at_the_cycles_it_reached_them) {
    if (g_rom_path == nullptr || g_firmware_path == nullptr || g_dir == nullptr) {
        PM_SKIP("no ROM, firmware or directory given");
    }
    const std::vector<std::uint8_t> rom = read_file(g_rom_path);
    const std::vector<std::uint8_t> firmware = read_file(g_firmware_path);
    const std::vector<std::uint8_t> ram = read_file(std::string(g_dir) + "/ram300.bin");
    const std::vector<Event> reference =
        load_events(std::string(g_dir) + "/" +
                    (std::getenv("PM_SHADOW_LOG") != nullptr ? std::getenv("PM_SHADOW_LOG") : "timing_e.log"));
    if (rom.size() != pm::kRomSize || firmware.size() != 2048 || ram.size() != 0x4000 || reference.empty()) {
        PM_SKIP("ROM, firmware or captures not found (run tools/capture_timing.py)");
    }
    const pm::Tables tables = {rom.data()};
    static pm::Ram start_ram;
    std::memcpy(&start_ram, ram.data(), sizeof start_ram);
    pm::hw::Shadow shadow(tables, firmware.data());
    pm::hw::Cpu6502 cpu;
    cpu.a = 0x72;
    cpu.x = 0xFF;
    cpu.y = 0x4B;
    cpu.s = 0xF9;
    cpu.set_flags(0xF4);
    cpu.pc = 0x85D1;
    pm::hw::ShadowAntic antic;
    antic.dmactl = 0x3E;
    antic.dlist = 0x9EDF;
    antic.chbase = 0x30;
    antic.pmbase = 0x20;
    antic.nmien = 0xC0;
    const std::uint64_t start = (301ull * pm::hw::kFrameLines + 251) * pm::hw::kLineCycles + 69;
    shadow.start(start_ram, cpu, antic, start);
    const std::uint8_t pots[8] = {0x72, 0x72, 0xE4, 0xE4, 0xE4, 0xE4, 0xE4, 0xE4};
    shadow.set_pots(pots);
    shadow.set_random_origin(pmt::random_origin(g_capture_path));

    Collector collector;
    collector.shadow = &shadow;
    {
        // the two scripted board clears of the capture (frames 1000 and 1285), unless given
        const char *p = std::getenv("PM_SHADOW_POKES") != nullptr ? std::getenv("PM_SHADOW_POKES") : "1000,1285";
        unsigned a = 0, b = 0;
        std::sscanf(p, "%u,%u", &a, &b);
        collector.poke_frame[0] = a;
        collector.poke_frame[1] = b;
    }
    for (const Event &e : reference) {
        collector.watch.insert(e.pc);
    }
    const std::uint64_t end_frame = std::getenv("PM_SHADOW_END") != nullptr
                                        ? static_cast<std::uint64_t>(std::atoi(std::getenv("PM_SHADOW_END")))
                                        : 2700;
    const std::uint64_t end = (end_frame * pm::hw::kFrameLines) * pm::hw::kLineCycles; // the title screen, up to START
    if (const char *trace = std::getenv("PM_SHADOW_TRACE")) {
        collector.trace = std::fopen(trace, "w");
    }
    shadow.run(end, &collector);
    if (collector.trace != nullptr) {
        std::fclose(collector.trace);
    }
    std::vector<Event> expected;
    for (const Event &e : reference) {
        if (e.cycle >= start && e.cycle < end) {
            expected.push_back(e);
        }
    }
    std::size_t same = 0;
    while (same < expected.size() && same < collector.events.size() && expected[same].pc == collector.events[same].pc &&
           expected[same].cycle == collector.events[same].cycle) {
        ++same;
    }
    std::printf("  %zu of Altirra's %zu checkpoints (the shadow made %zu) are the same address at the same cycle%c",
                same, expected.size(), collector.events.size(), 10);
    if (same < expected.size() && same < collector.events.size()) {
        const auto show = [](const char *who, const Event &e) {
            std::printf("  %s: %04X at frame %llu line %llu cycle %llu%c", who, e.pc,
                        static_cast<unsigned long long>(e.cycle / pm::hw::kFrameCycles),
                        static_cast<unsigned long long>(e.cycle / pm::hw::kLineCycles % pm::hw::kFrameLines),
                        static_cast<unsigned long long>(e.cycle % pm::hw::kLineCycles), 10);
        };
        for (std::size_t k = same > 14 ? same - 14 : 0;
             k < same + 2 && k < expected.size() && k < collector.events.size(); ++k) {
            show("Altirra", expected[k]);
            show("shadow ", collector.events[k]);
        }
    }
    PM_CHECK(same == expected.size());
    // the values of RANDOM the game's ghost-target routine read (the accumulator Altirra logged), when the capture has
    // them
    const std::vector<std::pair<std::uint64_t, std::uint8_t>> values =
        load_random_reads(std::string(g_dir) + "/" +
                          (std::getenv("PM_SHADOW_LOG") != nullptr ? std::getenv("PM_SHADOW_LOG") : "timing_e.log"));
    if (!values.empty()) {
        std::size_t equal = 0, expected_reads = 0;
        for (const auto &v : values) {
            if (v.first >= start && v.first < end) {
                ++expected_reads;
                for (const auto &mine : collector.random_reads) {
                    // the read is the last bus cycle before the instruction after it starts (a halt can come between)
                    if (mine.first < v.first && v.first - mine.first <= 12 && mine.second == v.second) {
                        ++equal;
                        break;
                    }
                }
            }
        }
        std::printf(
            "  %zu of the %zu values of RANDOM the original read are the values the shadow reads at the same time%c",
            equal, expected_reads, 10);
        PM_CHECK(equal == expected_reads);
    }
}

// One of the test cartridges of `tools/make_test_carts.py` (`hscroll<N>`): the processor spins in `JMP *` under the DMA
// of rows of mode 4 with fine scrolling; every pass of the jump is logged by Altirra (`T 8084 f= v= h=`) and the shadow
// must make it at the same cycles.
PM_TEST(the_shadow_spins_under_the_dma_of_a_test_cartridge_as_altirra_does) {
    const char *cart = std::getenv("PM_SHADOW_CART");
    const char *log = std::getenv("PM_SHADOW_CART_LOG");
    if (cart == nullptr || log == nullptr || g_firmware_path == nullptr) {
        PM_SKIP("no test cartridge given (PM_SHADOW_CART, PM_SHADOW_CART_LOG)");
    }
    const std::vector<std::uint8_t> rom = read_file(cart);
    const std::vector<std::uint8_t> firmware = read_file(g_firmware_path);
    if (rom.size() != pm::kRomSize || firmware.size() != 2048) {
        PM_SKIP("cartridge or firmware not found");
    }
    const pm::Tables tables = {rom.data()};
    static pm::Ram ram;
    const std::uint8_t list[16] = {0x70, 0x70, 0x70, 0x54, 0x00, 0x04, 0x54, 0x00,
                                   0x04, 0x14, 0x04, 0x04, 0x04, 0x41, 0x00, 0x02};
    std::memcpy(reinterpret_cast<std::uint8_t *>(&ram) + 0x200, list, sizeof list);
    pm::hw::Shadow shadow(tables, firmware.data());
    pm::hw::Cpu6502 cpu;
    cpu.pc = 0x8084;
    pm::hw::ShadowAntic antic;
    antic.dmactl = 0x3E;
    antic.dlist = 0x0200;
    antic.pmbase = 0x20;
    antic.chbase = 0x30;
    antic.hscrol = static_cast<std::uint8_t>(
        std::getenv("PM_SHADOW_HSCROL") != nullptr ? std::atoi(std::getenv("PM_SHADOW_HSCROL")) : 0);
    const std::vector<Event> events = load_events(log);
    std::vector<Event> expected;
    for (const Event &e : events) {
        if (e.cycle / pm::hw::kFrameCycles == 900) {
            expected.push_back(e);
        }
    }
    shadow.start(ram, cpu, antic, expected.front().cycle);
    Collector collector;
    collector.watch.insert(0x8084);
    shadow.run(901ull * pm::hw::kFrameCycles, &collector);
    std::size_t same = 0;
    while (same < expected.size() && same < collector.events.size() &&
           expected[same].cycle == collector.events[same].cycle) {
        ++same;
    }
    std::printf("  %zu of %zu jumps of frame 900 at the same cycle%c", same, expected.size(), 10);
    if (same < expected.size() && same < collector.events.size()) {
        for (std::size_t k = same > 3 ? same - 3 : 0;
             k < same + 4 && k < expected.size() && k < collector.events.size(); ++k) {
            std::printf(
                "  Altirra line %llu cycle %llu, shadow line %llu cycle %llu%c",
                static_cast<unsigned long long>(expected[k].cycle / pm::hw::kLineCycles % pm::hw::kFrameLines),
                static_cast<unsigned long long>(expected[k].cycle % pm::hw::kLineCycles),
                static_cast<unsigned long long>(collector.events[k].cycle / pm::hw::kLineCycles % pm::hw::kFrameLines),
                static_cast<unsigned long long>(collector.events[k].cycle % pm::hw::kLineCycles), 10);
        }
    }
    PM_CHECK(same == expected.size());
}

// The firmware itself: from the reset vector, the shadow runs the console's start-up and hands over to the cartridge
// where and when Altirra's did, with the RAM it left (`analysis/step28/entry`).
struct HandOver : pm::hw::ShadowObserver {
    bool reached = false;
    std::uint64_t cycle = 0;
    void boundary(pm::hw::Cpu6502 &cpu, std::uint64_t at) override {
        if (!reached && cpu.pc == 0x8386) {
            reached = true;
            cycle = at;
        }
    }
    void instruction(std::uint16_t, std::uint64_t) override {}
    bool stop() const override { return reached; }
};

PM_TEST(the_shadow_runs_the_firmwares_start_up_and_hands_over_as_altirra_did) {
    if (g_rom_path == nullptr || g_firmware_path == nullptr || g_entry_ram_path == nullptr) {
        PM_SKIP("no ROM, firmware or entry image given");
    }
    const std::vector<std::uint8_t> rom = read_file(g_rom_path);
    const std::vector<std::uint8_t> firmware = read_file(g_firmware_path);
    const std::vector<std::uint8_t> entry = read_file(g_entry_ram_path);
    if (rom.size() != pm::kRomSize || firmware.size() != 2048 || entry.size() != 0x4000) {
        PM_SKIP("ROM, firmware or entry image not found");
    }
    const pm::Tables tables = {rom.data()};
    static pm::Ram power_on_ram; // Altirra's RAM at power-on: four bytes of $FF, four of $00, and so on
    for (unsigned i = 0; i < 0x4000; ++i) {
        reinterpret_cast<std::uint8_t *>(&power_on_ram)[i] = (i & 4u) == 0 ? 0xFF : 0x00;
    }
    pm::hw::Shadow shadow(tables, firmware.data());
    pm::hw::Cpu6502 cpu;
    cpu.pc = static_cast<std::uint16_t>(firmware[0x7FC] | firmware[0x7FD] << 8);
    pm::hw::ShadowAntic antic;
    const std::uint8_t no_sticks[8] = {0xE4, 0xE4, 0xE4, 0xE4, 0xE4, 0xE4, 0xE4, 0xE4};
    shadow.set_pots(no_sticks);
    shadow.start(
        power_on_ram, cpu, antic,
        2 * pm::hw::kFrameCycles); // two frames after the clock's zero: the hand-over lands where Altirra's did
    HandOver observer;
    for (std::uint64_t frame = 1; frame < 400 && !observer.reached; ++frame) {
        shadow.run(frame * pm::hw::kFrameCycles, &observer);
    }
    std::printf("  hand-over %s at frame %llu, line %llu, cycle %llu (Altirra: frame 260, line 251, cycle 105)%c",
                observer.reached ? "reached" : "NOT reached",
                static_cast<unsigned long long>(observer.cycle / pm::hw::kFrameCycles),
                static_cast<unsigned long long>(observer.cycle / pm::hw::kLineCycles % pm::hw::kFrameLines),
                static_cast<unsigned long long>(observer.cycle % pm::hw::kLineCycles), 10);
    PM_CHECK(observer.reached);
    PM_CHECK(observer.cycle / pm::hw::kFrameCycles == 260);
    // the RAM it left is the image Altirra's debugger saved at the hand-over, the stack page's garbage apart (the
    // return addresses of the start-up's last calls: one byte differs, `$01FE`)
    unsigned differing = 0;
    const std::uint8_t *mine = reinterpret_cast<const std::uint8_t *>(&shadow.ram());
    for (unsigned i = 0; i < 0x4000; ++i) {
        differing += mine[i] != entry[i] && (i < 0x100 || i >= 0x200) ? 1u : 0u;
    }
    std::printf("  the RAM it left differs from the image outside the stack page in %u bytes%c", differing, 10);
    PM_CHECK(differing == 0);
}

int main(int argc, char **argv) {
    if (argc > 3) {
        g_rom_path = argv[1];
        g_firmware_path = argv[2];
        g_dir = argv[3];
    }
    if (argc > 4) {
        g_capture_path = argv[4];
    }
    if (argc > 5) {
        g_entry_ram_path = argv[5];
    }
    return pmt::run_all();
}
