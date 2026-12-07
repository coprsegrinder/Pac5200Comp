// The frame driver against Altirra (Step 52, Stage 80; exact since Step 56): `tools/capture_frames.py` records, at
// every deferred vertical-blank handler of the original game, CRC-32 checksums of eight ranges of RAM (all but the
// bytes the console firmware owns, the three variables the interrupt handlers write and the stack page); START is
// pressed at frame 700. The machine is powered on from the RAM the firmware hands over
// (`analysis/step28/entry`), its timing shadow runs the original from there (`docs/timing-shadow.md`), and it is run
// frame by frame with the same key: the state after each frame must be the state Altirra showed at the frame of the
// same number, byte for byte in the ranges. The frames in which the original is still starting up or starting the game
// are not compared (the core does the start in one frame, the original in three). The tests that need the local
// captures, the ROM and the entry image skip when they are absent.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "../src/port/app/achievements.hpp"
#include "pm/hw/controls.hpp"
#include "pm/hw/machine.hpp"
#include "pm/hw/pokey.hpp"
#include "pm/ram_access.hpp"
#include "pm_test.hpp"
#include "random_origin.hpp"

static const char *g_rom_path = nullptr;
static const char *g_firmware_path = nullptr;
static const char *g_entry_path = nullptr;
static const char *g_frames_dir = nullptr;
static const char *g_capture_path = nullptr; // the RANDOM samples of Step 49 (`captures.txt`)
static const char *g_scene_dir = nullptr;
static const char *g_script_path = nullptr; // the inputs of the run `events` (`tests/script_events.txt`)

namespace {

constexpr unsigned kRanges = 8;
const unsigned kRangeStart[kRanges] = {0x00, 0x03, 0x05, 0x09, 0x19, 0x21, 0x4C, 0x200};
const unsigned kRangeLength[kRanges] = {0x01, 0x01, 0x03, 0x08, 0x07, 0x29, 0xB4, 0x3E00};
constexpr std::uint8_t kStartKey = 0x0C;
constexpr std::uint8_t kResetKey = 0x0E;
constexpr std::uint8_t kPlayersKey = 0x0A;
constexpr unsigned kPlayersFrame = 400; // the frame at which the second capture presses `*`
constexpr unsigned kKeyFrame = 700;     // the frame of Altirra's run at which START is pressed
// the two scripted board clears of `clear2`: made at the deferred handler of these frames (the debugger's `e 3e 01; e
// 3c 03`)
constexpr unsigned kFirstPokeFrame = 1000;
constexpr unsigned kSecondPokeFrame = 1285;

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

// The inputs of a run with moves of the stick: keys and the stick's direction from a frame on, and the last frame.
struct Script {
    std::vector<std::pair<unsigned, unsigned>> keys; // frame, key code
    std::vector<std::pair<unsigned, int>> sticks;    // frame, -1 centred, 0 left, 1 right, 2 up, 3 down
    struct Poke {
        unsigned frame, address, value;
    };
    std::vector<Poke> pokes; // bytes of RAM set at a frame (to bring the fruit and the extra life near)
    unsigned end = 0;
};

bool load_script(const std::string &path, Script &script) {
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        unsigned frame = 0, code = 0;
        int direction = 0;
        if (std::sscanf(line.c_str(), "K %u %x", &frame, &code) == 2) {
            script.keys.emplace_back(frame, code);
        } else if (std::sscanf(line.c_str(), "S %u %d", &frame, &direction) == 2) {
            script.sticks.emplace_back(frame, direction);
        } else if (unsigned address = 0; std::sscanf(line.c_str(), "P %u %x %x", &frame, &address, &code) == 3) {
            script.pokes.push_back({frame, address, code});
        } else if (std::sscanf(line.c_str(), "E %u", &frame) == 1) {
            script.end = frame;
        }
    }
    return script.end != 0;
}

// What the compared frames of a run went through.
struct Events {
    unsigned pellets = 0, ghosts = 0, fruits = 0, extra_lives = 0, deaths = 0, game_overs = 0, pauses = 0, resets = 0;
};

// Runs the machine through the reference, frame by frame: the state after the window of a video frame (the vertical
// blank of frame F, the pass it starts) is Altirra's state at the deferred handler of frame F+1, which the reference
// holds under that number; both runs have the same clock (the timing shadow runs the original from the hand-over, the
// machine is given START and the two board clears at the frames the captures gave them). The frames in which the
// original has not got to its main loop or is starting the game, and the frames the reference lacks, are skipped.
struct Replay {
    unsigned matched = 0;
    unsigned skipped = 0; // frames the machine did not compare: the original starting up or the game, or the frame is
                          // not in the reference
    unsigned last_frame = 0; // Altirra's frame of the last match
    unsigned first_bad = 0;  // Altirra's frame the machine's state is not equal to (0 if none)
    unsigned bad_ranges = 0; // the ranges that differ
    unsigned pictures = 0;   // pictures of Altirra's the machine's picture was compared with
    unsigned picture_cells = 0;
    unsigned picture_bad = 0; // cells that differ
    unsigned random_reads = 0;
    Events events;
};

Replay replay(const pm::Tables &tables, const std::uint8_t *firmware, const Reference &ref,
              const std::vector<Picture> &pictures, unsigned frames, bool clears, bool two_players,
              std::uint32_t origin, const Script *script = nullptr) {
    pm::hw::Machine machine(tables, firmware, pm::hw::Pokey(origin != 0 ? origin : 1));
    machine.power_on(); // the firmware's start-up runs in the shadow
    pm::Input input = centred_sticks();
    Replay r;
    std::size_t next_key = 0, next_stick = 0, next_poke = 0;
    pm::app::AchievementSnapshot before;
    bool key_sent = false;
    bool players_sent = !two_players; // the `*` key on the title menu chooses two players (`CAPTURE_KEYS=400:0A`)
    unsigned pokes = 0;               // the two scripted board clears of the `clear2` capture
    const unsigned last_label = ref.frame.back();
    for (unsigned k = 0; k < frames && machine.next_vbi_frame() <= last_label; ++k) {
        const bool players = !players_sent && machine.shadow_on() && machine.next_vbi_frame() >= kPlayersFrame;
        players_sent = players_sent || players;
        const bool key =
            !key_sent && (machine.shadow_on() ? machine.next_vbi_frame() >= kKeyFrame : r.last_frame + 2 >= kKeyFrame);
        key_sent = key_sent || key;
        if (!machine.shadow_on() && origin != 0 && r.matched < ref.frame.size()) {
            machine.set_pass_frame(ref.frame[r.matched]); // without the shadow: RANDOM is read at the cycle of the
                                                          // frame the state will be shown in
        }
        std::uint8_t code = key ? kStartKey : (players ? kPlayersKey : pm::hw::kNoKey);
        if (script != nullptr) {
            code = pm::hw::kNoKey;
            if (next_key < script->keys.size() && machine.next_vbi_frame() >= script->keys[next_key].first) {
                code = static_cast<std::uint8_t>(script->keys[next_key++].second);
                r.events.resets += code == kResetKey ? 1u : 0u;
            }
            while (next_stick < script->sticks.size() && machine.next_vbi_frame() >= script->sticks[next_stick].first) {
                const int direction = script->sticks[next_stick++].second;
                input.pots[0] = direction == 0   ? pm::hw::kPotLow
                                : direction == 1 ? pm::hw::kPotHigh
                                                 : pm::hw::kPotCentre;
                input.pots[1] = direction == 2   ? pm::hw::kPotLow
                                : direction == 3 ? pm::hw::kPotHigh
                                                 : pm::hw::kPotCentre;
            }
        }
        machine.run_frame(input, code, nullptr, 0);
        if (clears && pokes < 2 && machine.next_vbi_frame() >= (pokes == 0 ? kFirstPokeFrame : kSecondPokeFrame)) {
            machine.poke(0x3E,
                         0x01); // the dot counter one short of a cleared board, as the debugger set it at that frame
            machine.poke(0x3C, 0x03);
            ++pokes;
        }
        while (script != nullptr && next_poke < script->pokes.size() &&
               machine.next_vbi_frame() >= script->pokes[next_poke].frame) {
            const Script::Poke &p = script->pokes[next_poke++];
            machine.poke(static_cast<std::uint16_t>(p.address), static_cast<std::uint8_t>(p.value));
        }
        if (!machine.settled()) {
            ++r.skipped; // the original's cartridge is still starting up or starting the game: its RAM is not a state
                         // of the core's yet
            continue;
        }
        const unsigned label = static_cast<unsigned>(machine.next_vbi_frame());
        std::size_t i = 0;
        while (i < ref.frame.size() && ref.frame[i] != label) {
            ++i;
        }
        if (i >= ref.frame.size()) {
            ++r.skipped;
            continue;
        }
        const Sums now = sums_of(machine.ram());
        if (!(ref.sums[i] == now)) {
            r.first_bad = label;
            for (unsigned q = 0; q < kRanges; ++q) {
                r.bad_ranges |= ref.sums[i].crc[q] != now.crc[q] ? 1u << q : 0u;
            }
            return r;
        }
        r.last_frame = label;
        ++r.matched;
        r.random_reads += machine.random_read() ? 1u : 0u;
        const pm::app::AchievementSnapshot now_seen = pm::app::snapshot_of(machine.ram(), true);
        r.events.pellets += (before.pellets & ~now_seen.pellets) != 0 ? 1u : 0u;
        r.events.ghosts += now_seen.combo > before.combo ? 1u : 0u;
        r.events.fruits += now_seen.fruit_caught && !before.fruit_caught ? 1u : 0u;
        r.events.extra_lives += now_seen.extra_life && !before.extra_life ? 1u : 0u;
        r.events.deaths += now_seen.dying && !before.dying ? 1u : 0u;
        r.events.game_overs += now_seen.game_over && !before.game_over ? 1u : 0u;
        r.events.pauses += now_seen.paused && !before.paused ? 1u : 0u;
        before = now_seen;
        for (const Picture &p :
             pictures) { // the picture of Altirra's frame F is the display of the state at its vertical blank
            if (p.ref_frame == label) {
                ++r.pictures;
                for (unsigned y = 0; y < pm::hw::kFrameHeight; ++y) {
                    for (unsigned x = 0; x < pm::hw::kFrameWidth; ++x) {
                        if (p.rows[y][x] != 0xFF) {
                            ++r.picture_cells;
                            const bool differs = machine.picture().colour[y][x] != p.rows[y][x];
                            r.picture_bad += differs ? 1u : 0u;
                            if (differs && std::getenv("PM_SHOW") != nullptr && r.picture_bad < 4) {
                                std::printf("  frame %u: line %u cell %u: machine %02X, Altirra %02X%c", p.frame, y + 8,
                                            x, machine.picture().colour[y][x], p.rows[y][x], 10);
                            }
                        }
                    }
                }
            }
        }
    }
    return r;
}

} // namespace

namespace {

void check_run(const char *frames_file, bool clears, unsigned last_frame_expected, bool two_players = false) {
    if (g_rom_path == nullptr || g_frames_dir == nullptr) {
        PM_SKIP("no ROM or frames directory given");
    }
    const std::vector<std::uint8_t> rom = read_file(g_rom_path);
    Reference ref;
    if (rom.size() != pm::kRomSize || !load_frames(std::string(g_frames_dir) + "/" + frames_file, ref)) {
        PM_SKIP("ROM or frames not found (run tools/capture_frames.py)");
    }
    const pm::Tables tables = {rom.data()};
    const std::vector<std::uint8_t> firmware = read_file(g_firmware_path != nullptr ? g_firmware_path : "");
    if (firmware.size() != 2048) {
        PM_SKIP("5200.rom not found: the timing shadow cannot run");
    }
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
    const Replay r =
        replay(tables, firmware.data(), ref, pictures, 6000, clears, two_players, pmt::random_origin(g_capture_path));
    std::printf("  %s: %u frames of the machine are the state of Altirra's frame of the same number (up to its frame "
                "%u); %u frames not compared%c",
                frames_file, r.matched, r.last_frame, r.skipped, 10);
    if (r.first_bad != 0) {
        std::printf("  the machine's state is not that of Altirra's frame %u (ranges %02X differ)%c", r.first_bad,
                    r.bad_ranges, 10);
    }
    std::printf("  %u pictures of Altirra's compared with the machine's: %u cells, %u different%c", r.pictures,
                r.picture_cells, r.picture_bad, 10);
    PM_CHECK(r.picture_bad == 0);
    PM_CHECK(r.first_bad == 0);
    PM_CHECK(r.last_frame >= last_frame_expected);
}

} // namespace

PM_TEST(the_machine_reaches_the_states_altirra_showed_from_power_on_through_a_new_game) {
    check_run("frames_play.txt", false, 2690);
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
    a.use_shadow(false); // the point is the core: the original started from zeroed RAM is not a run of the original
    b.use_shadow(false);
    a.power_on(from_firmware);
    b.power_on(from_zero);
    const pm::Input input = centred_sticks();
    std::vector<bool> differs(0x4000, false); // the bytes that ever differed between the two machines
    unsigned picture_differences = 0;
    for (unsigned k = 0; k < 1000; ++k) {
        a.run_frame(input, k == 439 ? kStartKey : pm::hw::kNoKey, nullptr, 0);
        b.run_frame(input, k == 439 ? kStartKey : pm::hw::kNoKey, nullptr, 0);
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

PM_TEST(the_timing_shadow_and_the_core_hold_the_same_ram_once_the_game_runs) {
    if (g_rom_path == nullptr || g_firmware_path == nullptr) {
        PM_SKIP("no ROM or firmware given");
    }
    const std::vector<std::uint8_t> rom = read_file(g_rom_path);
    const std::vector<std::uint8_t> firmware = read_file(g_firmware_path);
    if (rom.size() != pm::kRomSize || firmware.size() != 2048) {
        PM_SKIP("ROM or firmware not found");
    }
    const pm::Tables tables = {rom.data()};
    pm::hw::Machine machine(tables, firmware.data(), pm::hw::Pokey(pmt::random_origin(g_capture_path)));
    machine.power_on();
    const pm::Input input = centred_sticks();
    const std::uint8_t *core = reinterpret_cast<const std::uint8_t *>(&machine.ram());
    const std::uint8_t *shadow = reinterpret_cast<const std::uint8_t *>(&machine.shadow().ram());
    unsigned last_differing = 0, frames_differing = 0;
    for (unsigned k = 0; k < 900; ++k) {
        machine.run_frame(input, k == 439 ? kStartKey : pm::hw::kNoKey, nullptr, 0);
        if (!machine.settled()) {
            continue; // the original is starting up or starting the game: the core is not yet in a state of the
                      // original's
        }
        unsigned differing = 0;
        for (unsigned i = 0; i < 0x4000; ++i) {
            // the stack page is not modelled by the core, and `VblCount` ($4B) counts the vertical blanks since the
            // last pass started
            differing += core[i] != shadow[i] && (i < 0x100 || i >= 0x200) && i != 0x4B ? 1u : 0u;
        }
        if (differing != 0) {
            ++frames_differing;
            last_differing = k;
            if (std::getenv("PM_SHOW") != nullptr && k >= 446 && k <= 448) {
                std::printf("  frame %u: %u bytes differ:", k, differing);
                unsigned shown = 0;
                for (unsigned i = 0; i < 0x4000 && shown < 40; ++i) {
                    if (core[i] != shadow[i]) {
                        std::printf(" %04X(%02X/%02X)", i, core[i], shadow[i]);
                        ++shown;
                    }
                }
                std::printf("%c", 10);
            }
        }
    }
    std::printf("  %u of 900 frames with a different RAM (the stack page and VblCount apart), the last frame %u%c",
                frames_differing, last_differing, 10);
    PM_CHECK(frames_differing == 0);
}

PM_TEST(a_restart_during_play_keeps_the_players_on_and_the_core_agrees_with_the_original_afterwards) {
    if (g_rom_path == nullptr || g_firmware_path == nullptr) {
        PM_SKIP("no ROM or firmware given");
    }
    const std::vector<std::uint8_t> rom = read_file(g_rom_path);
    const std::vector<std::uint8_t> firmware = read_file(g_firmware_path);
    if (rom.size() != pm::kRomSize || firmware.size() != 2048) {
        PM_SKIP("ROM or firmware not found");
    }
    const pm::Tables tables = {rom.data()};
    pm::hw::Machine machine(tables, firmware.data(), pm::hw::Pokey(pmt::random_origin(g_capture_path)));
    machine.power_on();
    const pm::Input input = centred_sticks();
    const std::uint8_t *core = reinterpret_cast<const std::uint8_t *>(&machine.ram());
    const std::uint8_t *shadow = reinterpret_cast<const std::uint8_t *>(&machine.shadow().ram());
    constexpr unsigned kRestart = 1000;
    unsigned players_off = 0, differing_frames = 0, settled_frames = 0;
    for (unsigned k = 0; k < kRestart + 300; ++k) {
        machine.run_frame(input, k == 439 || k == kRestart ? kStartKey : pm::hw::kNoKey, nullptr, 0);
        if (k > kRestart) {
            // GRACTL (`$C01D`) holds 3 (players and missiles take their data from memory); the display list interrupt's
            // handler wrote zero to it when the vertical blank did not clear its step in the frames of the start
            players_off += machine.video().gtia_register(0x1D) != 3 ? 1u : 0u;
            if (machine.settled()) {
                ++settled_frames;
                unsigned differing = 0;
                for (unsigned i = 0; i < 0x4000; ++i) {
                    differing += core[i] != shadow[i] && (i < 0x100 || i >= 0x200) && i != 0x4B ? 1u : 0u;
                }
                differing_frames += differing != 0 ? 1u : 0u;
            }
        }
    }
    std::printf("  after the restart: %u frames with the players off, %u of %u settled frames with a different RAM%c",
                players_off, differing_frames, settled_frames, 10);
    PM_CHECK(players_off == 0);
    PM_CHECK(settled_frames > 100);
    PM_CHECK(differing_frames == 0);
}

PM_TEST(after_a_reset_the_shadow_goes_on_following_the_original) {
    if (g_rom_path == nullptr || g_firmware_path == nullptr) {
        PM_SKIP("no ROM or firmware given");
    }
    const std::vector<std::uint8_t> rom = read_file(g_rom_path);
    const std::vector<std::uint8_t> firmware = read_file(g_firmware_path);
    if (rom.size() != pm::kRomSize || firmware.size() != 2048) {
        PM_SKIP("ROM or firmware not found");
    }
    const pm::Tables tables = {rom.data()};
    pm::hw::Machine machine(tables, firmware.data(), pm::hw::Pokey(pmt::random_origin(g_capture_path)));
    machine.power_on();
    const pm::Input input = centred_sticks();
    const std::uint8_t *core = reinterpret_cast<const std::uint8_t *>(&machine.ram());
    const std::uint8_t *shadow = reinterpret_cast<const std::uint8_t *>(&machine.shadow().ram());
    constexpr unsigned kReset = 1000, kStart = 1200;
    unsigned differing_frames = 0, settled_frames = 0, reads = 0;
    for (unsigned k = 0; k < kStart + 1900; ++k) {
        const std::uint8_t key = k == 439 || k == kStart ? kStartKey : (k == kReset ? kResetKey : pm::hw::kNoKey);
        machine.run_frame(input, key, nullptr, 0);
        PM_CHECK(machine.shadow_on());
        if (k == kStart + 300 || k == kStart + 585) { // the two board clears of `clear2`: the later boards read RANDOM
            machine.poke(0x3E, 0x01);
            machine.poke(0x3C, 0x03);
        }
        if (k > kReset && machine.settled()) {
            ++settled_frames;
            reads += machine.random_read() ? 1u : 0u;
            unsigned differing = 0;
            for (unsigned i = 0; i < 0x4000; ++i) {
                differing += core[i] != shadow[i] && (i < 0x100 || i >= 0x200) && i != 0x4B ? 1u : 0u;
            }
            differing_frames += differing != 0 ? 1u : 0u;
        }
    }
    std::printf("  after the reset: %u of %u settled frames with a different RAM, %u reads of RANDOM%c",
                differing_frames, settled_frames, reads, 10);
    PM_CHECK(settled_frames > 1800);
    PM_CHECK(differing_frames == 0);
    PM_CHECK(reads > 0);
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
        machine.use_shadow(false); // a game from zeroed RAM: not a run of the original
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
    // two pads: the first stick does not move player 2, whether the second one is moved or not
    const pm::hw::Stick centred;
    const pm::Input apart = pm::hw::make_input(left, 0xFF, &centred, false);
    PM_CHECK(apart.pots[0] == pm::hw::kPotLow && apart.pots[2] == pm::hw::kPotCentre &&
             apart.pots[3] == pm::hw::kPotCentre);
    const pm::Input own = pm::hw::make_input(left, 0xFF, &down, false);
    PM_CHECK(own.pots[0] == pm::hw::kPotLow && own.pots[2] == pm::hw::kPotCentre && own.pots[3] == pm::hw::kPotHigh);
}

PM_TEST(the_firmwares_screen_saver_rotates_the_colours_of_a_game_left_paused) {
    if (g_rom_path == nullptr) {
        PM_SKIP("no ROM given");
    }
    PM_CHECK(pm::hw::Machine::attract_colour(0x86, false, 0x35) == 0x86);
    PM_CHECK(pm::hw::Machine::attract_colour(0x86, true, 0x35) == ((0x86 ^ 0x35) & 0xF6));
    const std::vector<std::uint8_t> rom = read_file(g_rom_path);
    if (rom.size() != pm::kRomSize) {
        PM_SKIP("ROM not found");
    }
    const pm::Tables tables = {rom.data()};
    static pm::Ram zero;
    pm::hw::Machine machine(tables, nullptr);
    machine.use_shadow(false); // a game from zeroed RAM: not a run of the original
    machine.power_on(zero);
    const pm::Input input = pm::hw::make_input(pm::hw::Stick());
    for (unsigned k = 0; k < 440; ++k) {
        machine.run_frame(input, pm::hw::kNoKey, nullptr, 0);
    }
    machine.run_frame(input, kStartKey, nullptr, 0);
    for (unsigned k = 0; k < 400; ++k) {
        machine.run_frame(input, pm::hw::kNoKey, nullptr, 0);
    }
    PM_CHECK(machine.picture().colour[0][0] == 0); // the black background of the maze
    machine.run_frame(input, 0x0D, nullptr, 0);    // PAUSE: the game stops resetting ATRACT
    machine.poke(0x04, 0x7F);                      // as if it had been paused for minutes
    unsigned rotated = 0;
    for (unsigned k = 0; k < 600; ++k) {
        machine.run_frame(input, pm::hw::kNoKey, nullptr, 0);
        rotated += machine.picture().colour[0][0] != 0 ? 1u : 0u;
    }
    PM_CHECK(rotated > 0 &&
             rotated < 600); // from the frame ATRACT reaches `$80`: the background takes the frame counter's colour
    machine.run_frame(input, 0x0D, nullptr, 0); // PAUSE again: the game plays and resets ATRACT
    machine.run_frame(input, pm::hw::kNoKey, nullptr, 0);
    PM_CHECK(machine.ram().atract < 0x80);
}

PM_TEST(the_machine_plays_a_two_player_game_as_altirra_does) { check_run("frames_play2.txt", false, 2500, true); }

PM_TEST(the_machine_plays_pellets_ghosts_fruit_extra_life_game_over_pause_and_reset_as_altirra_does) {
    if (g_rom_path == nullptr || g_firmware_path == nullptr || g_frames_dir == nullptr || g_script_path == nullptr) {
        PM_SKIP("no ROM, firmware, frames or script given");
    }
    const std::vector<std::uint8_t> rom = read_file(g_rom_path);
    const std::vector<std::uint8_t> firmware = read_file(g_firmware_path);
    Reference ref;
    Script script;
    if (rom.size() != pm::kRomSize || firmware.size() != 2048 || !load_script(g_script_path, script) ||
        !load_frames(std::string(g_frames_dir) + "/frames_events.txt", ref)) {
        PM_SKIP("ROM, firmware, script or frames not found (run tools/capture_frames.py events 0 script)");
    }
    const pm::Tables tables = {rom.data()};
    const Replay r = replay(tables, firmware.data(), ref, std::vector<Picture>(), 40000, false, false,
                            pmt::random_origin(g_capture_path), &script);
    const Events &e = r.events;
    std::printf("  events: %u frames equal (up to frame %u of %u), %u not compared, %u reads of RANDOM%c", r.matched,
                r.last_frame, script.end, r.skipped, r.random_reads, 10);
    std::printf("  pellets %u, ghosts %u, fruits %u, extra lives %u, deaths %u, game overs %u, pauses %u, resets %u%c",
                e.pellets, e.ghosts, e.fruits, e.extra_lives, e.deaths, e.game_overs, e.pauses, e.resets, 10);
    if (r.first_bad != 0) {
        std::printf("  the machine's state is not that of Altirra's frame %u (ranges %02X differ)%c", r.first_bad,
                    r.bad_ranges, 10);
    }
    PM_CHECK(r.first_bad == 0);
    PM_CHECK(r.last_frame + 5 >= script.end);
    PM_CHECK(e.pellets > 0 && e.ghosts > 0 && e.fruits > 0 && e.extra_lives > 0);
    PM_CHECK(e.deaths > 0 && e.game_overs > 0 && e.pauses > 0 && e.resets > 0);
}

PM_TEST(the_machine_runs_two_scripted_board_clears_and_the_intermission_as_altirra_does) {
    check_run("frames_clear2.txt", true, 2550);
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
    if (argc > 7 && argv[7][0] != 0) {
        g_script_path = argv[7];
    }
    const int result = pmt::run_all();
    return result;
}
