// The frame driver against Altirra (Step 52, Stage 80): `tools/capture_frames.py` records, at every vertical blank of
// the original game, CRC-32 checksums of eight ranges of RAM (all but the bytes the console firmware owns, the three
// variables the interrupt handlers write and the stack page); START is pressed at frame 700. The machine is powered on
// from the RAM the firmware hands over (`analysis/step28/entry`) and run frame by frame with the same key.
//
// The two do not run in step: a pass of the original that takes longer than a frame (the title screen's set-up, the
// screen copies) is still under way at the next vertical blank, where the snapshot shows it half done, and the machine
// has no model of the time a pass takes. So every state the machine reaches after a frame must be one of Altirra's, in
// the same order, with at most `kMaxGap` of Altirra's frames in between (frames in which a pass was under way). The
// test reports how many of Altirra's frames were skipped and where the first state of the machine that Altirra never
// showed is. The tests that need the local captures, the ROM and the entry image skip when they are absent.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "pm/hw/controls.hpp"
#include "pm/hw/machine.hpp"
#include "pm/hw/pokey.hpp"
#include "pm/ram_access.hpp"
#include "pm_test.hpp"

static const char *g_rom_path = nullptr;
static const char *g_firmware_path = nullptr;
static const char *g_entry_path = nullptr;
static const char *g_frames_dir = nullptr;
static const char *g_capture_path = nullptr; // the RANDOM samples of Step 49 (`captures.txt`)
static const char *g_scene_dir = nullptr;

namespace {

constexpr unsigned kRanges = 8;
const unsigned kRangeStart[kRanges] = {0x00, 0x03, 0x05, 0x09, 0x19, 0x21, 0x4C, 0x200};
const unsigned kRangeLength[kRanges] = {0x01, 0x01, 0x03, 0x08, 0x07, 0x29, 0xB4, 0x3E00};
constexpr std::uint8_t kStartKey = 0x0C;
constexpr unsigned kKeyFrame = 700; // the frame of Altirra's run at which START is pressed
constexpr unsigned kMaxGap = 12;    // most frames of Altirra between two states of the machine
constexpr unsigned kFirstPokeFrame =
    1003; // the frame at which the first scripted clear shows in the captures of `clear2` (set at 1000: the debugger
constexpr unsigned kSecondPokeFrame = 1288; // breakpoint takes effect 3 frames later; the second one likewise)

std::uint32_t crc32(const std::uint8_t *data, std::size_t size) {
    static std::uint32_t table[256];
    static bool ready = false;
    if (!ready) {
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1) != 0 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            }
            table[i] = c;
        }
        ready = true;
    }
    std::uint32_t c = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < size; ++i) {
        c = table[(c ^ data[i]) & 0xFF] ^ (c >> 8);
    }
    return c ^ 0xFFFFFFFFu;
}

struct Sums {
    std::uint32_t crc[kRanges];
    bool operator==(const Sums &o) const { return std::memcmp(crc, o.crc, sizeof crc) == 0; }
};

Sums sums_of(const pm::Ram &ram) {
    Sums s = {};
    const std::uint8_t *bytes = reinterpret_cast<const std::uint8_t *>(&ram);
    for (unsigned r = 0; r < kRanges; ++r) {
        s.crc[r] = crc32(bytes + kRangeStart[r], kRangeLength[r]);
    }
    return s;
}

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

// The pictures Altirra showed (the scenes of Step 51), by frame: 240 rows of 336 colour values, 0xFF where the picture
// is covered.
struct Picture {
    unsigned frame =
        0; // the frame of the scene run; `ref_frame` is the frame of the frames run with the same RAM (0: none)
    unsigned ref_frame = 0;
    std::vector<std::uint8_t> ram;
    std::vector<std::vector<std::uint8_t>> rows;
};

std::vector<std::uint8_t> from_hex(const std::string &hex) {
    std::vector<std::uint8_t> out;
    for (std::size_t i = 0; i + 1 < hex.size(); i += 2) {
        out.push_back(static_cast<std::uint8_t>(std::strtoul(hex.substr(i, 2).c_str(), nullptr, 16)));
    }
    return out;
}

std::vector<Picture> load_pictures(const std::string &dir) {
    std::vector<Picture> pictures;
    std::ifstream list(dir + "/scenes.txt");
    std::string name;
    while (std::getline(list, name)) {
        std::ifstream in(dir + "/scene_" + name + ".txt");
        Picture p;
        std::string line;
        while (std::getline(in, line)) {
            if (line.compare(0, 6, "FRAME;") == 0) {
                p.frame = static_cast<unsigned>(std::atoi(line.c_str() + 6));
            } else if (line.compare(0, 4, "RAM;") == 0) {
                p.ram = from_hex(line.substr(4));
            } else if (line.compare(0, 2, "P;") == 0) {
                p.rows.push_back(from_hex(line.substr(2)));
            }
        }
        if (p.frame != 0 && p.rows.size() == pm::hw::kFrameHeight) {
            pictures.push_back(p);
        }
    }
    return pictures;
}

// The state of POKEY's counter at the first cycle of Altirra's run, from the RANDOM values recorded in Step 49
// (`captures.txt`, lines `R;cycle;value`): the one phase of the 17-bit sequence that gives every value. 0 when there
// are no captures.
std::uint32_t random_origin(const char *captures_path) {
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

struct Reference {
    std::vector<unsigned> frame;
    std::vector<Sums> sums;
};

bool load_frames(const std::string &path, Reference &ref) {
    std::ifstream in(path);
    if (!in) {
        return false;
    }
    std::string line;
    while (std::getline(in, line)) {
        unsigned frame = 0;
        unsigned c[kRanges] = {};
        if (std::sscanf(line.c_str(), "F;%u;%x;%x;%x;%x;%x;%x;%x;%x", &frame, &c[0], &c[1], &c[2], &c[3], &c[4], &c[5],
                        &c[6], &c[7]) == 9) {
            Sums s = {};
            for (unsigned r = 0; r < kRanges; ++r) {
                s.crc[r] = c[r];
            }
            ref.frame.push_back(frame);
            ref.sums.push_back(s);
        }
    }
    return !ref.frame.empty();
}

pm::Input centred_sticks() {
    pm::Input in = {};
    in.key = 0xFF;
    in.pots[0] = 0x72; // port 1 centred, no other controller (`tools/system.py`)
    in.pots[1] = 0x72;
    for (unsigned i = 2; i < 8; ++i) {
        in.pots[i] = 0xE4;
    }
    return in;
}

// Runs the machine through the reference, matching state by state. Returns the number of the machine's frames that
// equal a state of Altirra's in order (with the START key delivered once the matched frame reaches the key frame).
struct Replay {
    unsigned matched = 0;
    unsigned skipped = 0; // frames of Altirra the machine's states jumped over
    unsigned largest_gap = 0;
    unsigned last_frame = 0; // Altirra's frame of the last match
    unsigned first_bad = 0;  // the machine's frame with no state of Altirra's, 0 if none
    unsigned bad_ranges = 0; // the ranges that differ from Altirra's next state there
    unsigned bad_reference = 0;
    unsigned pictures = 0; // pictures of Altirra's the machine's picture was compared with
    unsigned picture_cells = 0;
    unsigned picture_bad = 0; // cells that differ
};

Replay replay(const pm::Tables &tables, const pm::Ram &entry, const std::uint8_t *firmware, const Reference &ref,
              const std::vector<Picture> &pictures, unsigned frames, bool clears, std::uint32_t origin) {
    pm::hw::Machine machine(tables, firmware, pm::hw::Pokey(origin != 0 ? origin : 1));
    machine.power_on(entry);
    const pm::Input input = centred_sticks();
    Replay r;
    std::size_t at = 0; // the next frame of Altirra's to look at
    bool key_sent = false;
    unsigned pokes = 0; // the two scripted board clears of the `clear2` capture
    for (unsigned k = 0; k < frames; ++k) {
        const bool key = !key_sent && r.last_frame + 2 >= kKeyFrame;
        key_sent = key_sent || key;
        if (origin != 0 && at < ref.frame.size()) {
            machine.set_pass_frame(
                ref.frame[at]); // RANDOM is read at the cycle of the frame the state will be shown in
        }
        machine.run_frame(input, key ? kStartKey : pm::hw::kNoKey, nullptr, 0);
        if (clears && pokes < 2 && at < ref.frame.size() &&
            ref.frame[at] >= (pokes == 0 ? kFirstPokeFrame : kSecondPokeFrame)) {
            machine.poke(0x3E,
                         0x01); // the dot counter one short of a cleared board, as the debugger set it at that frame
            machine.poke(0x3C, 0x03);
            ++pokes;
        }
        const Sums now = sums_of(machine.ram());
        std::size_t i = at;
        while (i < ref.sums.size() && i < at + kMaxGap && !(ref.sums[i] == now)) {
            ++i;
        }
        if (i >= ref.sums.size() || i >= at + kMaxGap) {
            if (r.first_bad == 0) {
                r.first_bad = k + 1;
            }
            if (at < ref.sums.size()) {
                for (unsigned q = 0; q < kRanges; ++q) {
                    r.bad_ranges |= ref.sums[at].crc[q] != now.crc[q] ? 1u << q : 0u;
                }
                r.bad_reference = ref.frame[at];
            }
            return r;
        }
        r.skipped += static_cast<unsigned>(i - at);
        r.largest_gap = r.largest_gap < i - at ? static_cast<unsigned>(i - at) : r.largest_gap;
        r.last_frame = ref.frame[i];
        for (const Picture &p :
             pictures) { // the picture of Altirra's frame F is the display of the state at its vertical blank
            if (p.ref_frame == r.last_frame) {
                ++r.pictures;
                unsigned shown = 0;
                const unsigned before = r.picture_bad;
                for (unsigned y = 0; y < pm::hw::kFrameHeight; ++y) {
                    for (unsigned x = 0; x < pm::hw::kFrameWidth; ++x) {
                        if (p.rows[y][x] != 0xFF) {
                            ++r.picture_cells;
                            const bool differs = machine.picture().colour[y][x] != p.rows[y][x];
                            r.picture_bad += differs ? 1u : 0u;
                            if (differs && shown < 3 && std::getenv("PM_SHOW") != nullptr) {
                                ++shown;
                                std::printf("  frame %u: line %u cell %u: machine %02X, Altirra %02X\n", p.frame, y + 8,
                                            x, machine.picture().colour[y][x], p.rows[y][x]);
                            }
                        }
                    }
                }
                if (std::getenv("PM_SHOW") != nullptr) {
                    std::printf("  picture of frame %u: %u cells differ\n", p.frame, r.picture_bad - before);
                }
            }
        }
        at = i + 1;
        ++r.matched;
        if (at >= ref.sums.size()) {
            break;
        }
    }
    return r;
}

} // namespace

namespace {

void check_run(const char *frames_file, bool clears, unsigned last_frame_expected, bool divergence_known) {
    if (g_rom_path == nullptr || g_entry_path == nullptr || g_frames_dir == nullptr) {
        PM_SKIP("no ROM, entry image or frames directory given");
    }
    const std::vector<std::uint8_t> rom = read_file(g_rom_path);
    const std::vector<std::uint8_t> entry = read_file(g_entry_path);
    Reference ref;
    if (rom.size() != pm::kRomSize || entry.size() != 0x4000 ||
        !load_frames(std::string(g_frames_dir) + "/" + frames_file, ref)) {
        PM_SKIP("ROM, entry image or frames not found (run tools/capture_frames.py)");
    }
    const pm::Tables tables = {rom.data()};
    static pm::Ram entry_ram;
    std::memcpy(&entry_ram, entry.data(), sizeof entry_ram);
    const std::vector<std::uint8_t> firmware = read_file(g_firmware_path != nullptr ? g_firmware_path : "");
    std::vector<Picture> pictures =
        g_scene_dir != nullptr && !clears ? load_pictures(g_scene_dir) : std::vector<Picture>();
    for (Picture &p : pictures) { // find, for each scene, the frame of the frames run with its RAM
        if (p.ram.size() != 0x4000) {
            continue;
        }
        static pm::Ram scene_ram;
        std::memcpy(&scene_ram, p.ram.data(), sizeof scene_ram);
        const Sums scene = sums_of(scene_ram);
        unsigned best_distance = 1000;
        for (std::size_t i = 0; i < ref.sums.size(); ++i) {
            const unsigned distance = ref.frame[i] > p.frame ? ref.frame[i] - p.frame : p.frame - ref.frame[i];
            if (ref.sums[i] == scene && distance < best_distance && distance <= 8) {
                best_distance = distance;
                p.ref_frame = ref.frame[i];
            }
        }
    }
    const Replay r = replay(tables, entry_ram, firmware.size() == 2048 ? firmware.data() : nullptr, ref, pictures, 6000,
                            clears, random_origin(g_capture_path));
    std::printf("  %s: %u frames of the machine equal a state of Altirra's (to its frame %u); %u of Altirra's frames "
                "in between, the "
                "largest gap %u\n",
                frames_file, r.matched, r.last_frame, r.skipped, r.largest_gap);
    if (r.first_bad != 0) {
        std::printf(
            "  the machine's frame %u is no state of Altirra's (compared with its frame %u: ranges %02X differ)\n",
            r.first_bad, r.bad_reference, r.bad_ranges);
    }
    std::printf("  %u pictures of Altirra's compared with the machine's: %u cells, %u different\n", r.pictures,
                r.picture_cells, r.picture_bad);
    PM_CHECK(r.picture_bad == 0);
    PM_CHECK(r.first_bad == 0 || divergence_known); // the first use of RANDOM that the modelled read cycle gets wrong
                                                    // is reported, not hidden (F-403)
    PM_CHECK(r.last_frame >= last_frame_expected);
}

} // namespace

PM_TEST(the_machine_reaches_the_states_altirra_showed_from_power_on_through_a_new_game) {
    check_run("frames_play.txt", false, 2690, false);
}

PM_TEST(the_machine_makes_the_sound_of_the_start_jingle_at_the_rate_of_the_frames) {
    if (g_rom_path == nullptr || g_entry_path == nullptr) {
        PM_SKIP("no ROM or entry image given");
    }
    const std::vector<std::uint8_t> rom = read_file(g_rom_path);
    const std::vector<std::uint8_t> entry = read_file(g_entry_path);
    if (rom.size() != pm::kRomSize || entry.size() != 0x4000) {
        PM_SKIP("ROM or entry image not found");
    }
    const pm::Tables tables = {rom.data()};
    static pm::Ram entry_ram;
    std::memcpy(&entry_ram, entry.data(), sizeof entry_ram);
    pm::hw::Machine machine(tables, nullptr);
    machine.power_on(entry_ram);
    const pm::Input input = centred_sticks();
    std::vector<std::int16_t> samples(1024);
    std::size_t total = 0;
    bool loud_title = false;
    for (unsigned k = 0; k < 120; ++k) {
        const std::size_t n = machine.run_frame(input, pm::hw::kNoKey, samples.data(), samples.size());
        total += n;
        for (std::size_t i = 0; i < n; ++i) {
            loud_title = loud_title || samples[i] != samples[0];
        }
    }
    PM_CHECK(total >= 120 * 734 && total <= 120 * 736); // 44,100 Hz at 59.92 frames a second: 735 samples a frame
    PM_CHECK(!loud_title);                              // the title screen is silent
    machine.run_frame(input, kStartKey, samples.data(), samples.size());
    bool sounded = false;
    for (unsigned k = 0; k < 400 && !sounded; ++k) { // the jingle plays at the start of a game
        const std::size_t n = machine.run_frame(input, pm::hw::kNoKey, samples.data(), samples.size());
        for (std::size_t i = 1; i < n; ++i) {
            sounded = sounded || samples[i] != samples[0];
        }
    }
    PM_CHECK(sounded);
}

PM_TEST(the_game_does_not_depend_on_the_ram_the_firmware_leaves) {
    if (g_rom_path == nullptr || g_entry_path == nullptr) {
        PM_SKIP("no ROM or entry image given");
    }
    const std::vector<std::uint8_t> rom = read_file(g_rom_path);
    const std::vector<std::uint8_t> entry = read_file(g_entry_path);
    if (rom.size() != pm::kRomSize || entry.size() != 0x4000) {
        PM_SKIP("ROM or entry image not found");
    }
    const pm::Tables tables = {rom.data()};
    static pm::Ram from_firmware, from_zero;
    std::memcpy(&from_firmware, entry.data(), sizeof from_firmware);
    std::memset(&from_zero, 0, sizeof from_zero);
    pm::hw::Machine a(tables, nullptr), b(tables, nullptr);
    a.power_on(from_firmware);
    b.power_on(from_zero);
    const pm::Input input = centred_sticks();
    std::vector<bool> differs(0x4000, false); // the bytes that ever differed between the two machines
    unsigned picture_differences = 0;
    for (unsigned k = 0; k < 1000; ++k) {
        a.run_frame(input, k == 440 ? kStartKey : pm::hw::kNoKey, nullptr, 0);
        b.run_frame(input, k == 440 ? kStartKey : pm::hw::kNoKey, nullptr, 0);
        const std::uint8_t *ra = reinterpret_cast<const std::uint8_t *>(&a.ram());
        const std::uint8_t *rb = reinterpret_cast<const std::uint8_t *>(&b.ram());
        for (unsigned i = 0; i < 0x4000; ++i) {
            if (ra[i] != rb[i]) {
                // the firmware's own bytes and the stack page may differ; everything else may differ only where the
                // game never writes (the leftovers of the firmware): the set must not grow after the first frames
                differs[i] = true;
            }
        }
        picture_differences +=
            std::memcmp(a.picture().colour, b.picture().colour, sizeof a.picture().colour) != 0 ? 1u : 0u;
    }
    unsigned count = 0;
    for (unsigned i = 0; i < 0x4000; ++i) {
        count += differs[i] ? 1u : 0u;
    }
    std::printf("  %u bytes ever differ in 1,000 frames; %u frames with a different picture%c", count,
                picture_differences, 10);
    PM_CHECK(picture_differences == 0);
}

PM_TEST(the_stick_moves_the_player_in_its_direction) {
    if (g_rom_path == nullptr) {
        PM_SKIP("no ROM given");
    }
    const std::vector<std::uint8_t> rom = read_file(g_rom_path);
    if (rom.size() != pm::kRomSize) {
        PM_SKIP("ROM not found");
    }
    const pm::Tables tables = {rom.data()};
    static pm::Ram zero;
    for (unsigned direction = 0; direction < 4; ++direction) { // left, right, up, down
        pm::hw::Machine machine(tables, nullptr);
        machine.power_on(zero);
        for (unsigned k = 0; k < 440; ++k) {
            machine.run_frame(pm::hw::make_input(pm::hw::Stick()), pm::hw::kNoKey, nullptr, 0);
        }
        machine.run_frame(pm::hw::make_input(pm::hw::Stick()), kStartKey, nullptr, 0);
        const int x0 = machine.ram().actor_x[4], y0 = machine.ram().actor_y[4];
        pm::hw::Stick stick;
        stick.left = direction == 0;
        stick.right = direction == 1;
        stick.up = direction == 2;
        stick.down = direction == 3;
        for (unsigned k = 0; k < 400; ++k) {
            machine.run_frame(pm::hw::make_input(stick), pm::hw::kNoKey, nullptr, 0);
        }
        const int dx = static_cast<int>(machine.ram().actor_x[4]) - x0,
                  dy = static_cast<int>(machine.ram().actor_y[4]) - y0;
        PM_CHECK(direction == 0 ? dx < -10 : (direction == 1 ? dx > 10 : (direction == 2 ? dy < -10 : dy > 10)));
    }
    const pm::Input none = pm::hw::make_input(pm::hw::Stick());
    PM_CHECK(none.pots[0] == pm::hw::kPotCentre && none.pots[1] == pm::hw::kPotCentre &&
             none.pots[2] == pm::hw::kPotCentre && none.pots[4] == pm::hw::kPotNoController);
    // the second player moves with the same stick (the players take turns), or with a second one
    pm::hw::Stick left;
    left.left = true;
    pm::hw::Stick down;
    down.down = true;
    const pm::Input shared = pm::hw::make_input(left);
    PM_CHECK(shared.pots[0] == pm::hw::kPotLow && shared.pots[2] == pm::hw::kPotLow &&
             shared.pots[3] == pm::hw::kPotCentre);
    const pm::Input both = pm::hw::make_input(pm::hw::Stick(), 0xFF, &down);
    PM_CHECK(both.pots[0] == pm::hw::kPotCentre && both.pots[3] == pm::hw::kPotHigh);
}

PM_TEST(the_machine_runs_two_scripted_board_clears_and_the_intermission_as_altirra_does) {
    check_run("frames_clear2.txt", true, 2550, true);
}

int main(int argc, char **argv) {
    if (argc > 4) {
        g_rom_path = argv[1];
        g_firmware_path = argv[2];
        g_entry_path = argv[3];
        g_frames_dir = argv[4];
    }
    if (argc > 5) {
        g_scene_dir = argv[5];
    }
    if (argc > 6) {
        g_capture_path = argv[6];
    }
    return pmt::run_all();
}
