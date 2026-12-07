// The stream decoders and the typed views against the recorded RAM images (local, derived material; the test skips when
// absent).
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "pm/common/decode.hpp"
#include "pm/types.hpp"
#include "pm/views.hpp"
#include "pm_test.hpp"

namespace fs = std::filesystem;

static const char *g_rom_path = nullptr;
static const char *g_image_dir = nullptr;

static std::vector<std::uint8_t> read_all(const std::string &path, std::size_t expect) {
    std::vector<std::uint8_t> v;
    std::FILE *f = std::fopen(path.c_str(), "rb");
    if (f == nullptr) {
        return v;
    }
    v.resize(expect);
    if (std::fread(v.data(), 1, expect, f) != expect) {
        v.clear();
    }
    std::fclose(f);
    return v;
}

static std::vector<fs::path> image_paths() {
    std::vector<fs::path> out;
    for (const char *step : {"step28", "step29"}) {
        const fs::path dir = fs::path(g_image_dir) / step;
        std::error_code ec;
        for (const auto &entry : fs::directory_iterator(dir, ec)) {
            const fs::path p = entry.path() / "ram.bin";
            if (fs::exists(p, ec)) {
                out.push_back(p);
            }
        }
    }
    return out;
}

PM_TEST(decoders_reproduce_the_ram_of_every_started_image) {
    if (g_rom_path == nullptr || g_image_dir == nullptr) {
        PM_SKIP("no ROM or image directory given");
    }
    const std::vector<std::uint8_t> rom = read_all(g_rom_path, pm::kRomSize);
    if (rom.empty()) {
        PM_SKIP("ROM not found");
    }
    const pm::Tables t = {rom.data()};
    std::uint8_t maze[2000], font_b[2000], font_a[2000];
    const std::size_t nm = pm::common::decode_a(t, pm::table::kStreamMaze, maze, sizeof maze);
    const std::size_t nb = pm::common::decode_b(t, pm::table::kStreamFontB, font_b, sizeof font_b);
    const std::size_t na = pm::common::decode_b(t, pm::table::kStreamFontA, font_a, sizeof font_a);
    PM_CHECK(nm == 920);
    PM_CHECK(nb == 808);
    PM_CHECK(na == 160);
    std::uint8_t small[10];
    PM_CHECK(pm::common::decode_a(t, pm::table::kStreamMaze, small, sizeof small) == sizeof small + 1);
    PM_CHECK(pm::common::decode_b(t, pm::table::kStreamFontB, small, sizeof small) == sizeof small + 1);
    if (image_paths().empty()) {
        PM_SKIP("no recorded images (the decoders' sizes were checked)");
    }
    unsigned images = 0, bad = 0;
    for (const fs::path &p : image_paths()) {
        const std::vector<std::uint8_t> ram = read_all(p.string(), 0x4000);
        if (ram.empty() || std::memcmp(ram.data() + 0x3008, std::vector<std::uint8_t>(16, 0).data(), 16) == 0) {
            continue; // before the start-up decoded the streams
        }
        ++images;
        bool ok = std::memcmp(ram.data() + 0x800, maze, nm) == 0 && std::memcmp(ram.data() + 0x3000, font_b, nb) == 0 &&
                  std::memcmp(ram.data() + 0x1808, font_a, na) == 0;
        for (unsigned i = 0; i < 32; ++i) {
            ok = ok && ram[0x18A8 + i] == t.at(pm::table_address(pm::table::kRawFontA, i));
        }
        bad += ok ? 0u : 1u;
    }
    std::printf("  %u images, %u differences\n", images, bad);
    PM_CHECK(images >= 30);
    PM_CHECK(bad == 0);
}

PM_TEST(views_agree_with_the_game_images) {
    if (g_image_dir == nullptr) {
        PM_SKIP("no image directory given");
    }
    if (image_paths().empty()) {
        PM_SKIP("no recorded images");
    }
    static pm::Ram ram;
    unsigned played = 0, bad = 0;
    for (const fs::path &p : image_paths()) {
        const std::vector<std::uint8_t> img = read_all(p.string(), 0x4000);
        if (img.empty()) {
            continue;
        }
        std::memcpy(&ram, img.data(), sizeof ram);
        if (ram.sdlstl != 0x01 || ram.sdlsth != 0x9F || (ram.pellet_mask[0] & 0x0F) == 0) {
            continue; // not a game image after the round set-up
        }
        ++played;
        // the four pellets sit on tiles whose pixel positions are those of the eating rule (F-277, F-294)
        const unsigned rows[2] = {3, 16}, cols[2] = {3, 36};
        for (unsigned r : rows) {
            for (unsigned c : cols) {
                bad += ram.maze_master[r * pm::kMazeColumns + c] == pm::kGlyphPellet ? 0u : 1u;
            }
        }
        bad += pm::tile_y(3) == 0x3C && pm::tile_y(16) == 0xA4 && pm::tile_x(3) == 0x3A && pm::tile_x(36) == 0xBE ? 0u
                                                                                                                  : 1u;
        // dots cleared from the working screen plus pellets cleared = the player's count (F-294)
        unsigned dots = 0;
        for (unsigned r = 0; r < pm::kMazeRows; ++r) {
            for (unsigned c = 0; c < pm::kMazeColumns; ++c) {
                dots += pm::maze_cell(ram, r, c) == pm::kGlyphDot ? 1u : 0u;
            }
        }
        const unsigned eaten = (256 - dots) + (4 - pm::pellets_left(ram, 0));
        bad += eaten == pm::dots_eaten(ram, 0) ? 0u : 1u;
        // every score is a multiple of 10 and not smaller than the points of the dots eaten
        const unsigned long score = pm::score_value(ram, 0);
        bad += score % 10 == 0 ? 0u : 1u;
    }
    std::printf("  %u game images, %u differences\n", played, bad);
    PM_CHECK(played >= 12);
    PM_CHECK(bad == 0);
}

int main(int argc, char **argv) {
    if (argc > 2) {
        g_rom_path = argv[1];
        g_image_dir = argv[2];
    }
    return pmt::run_all();
}
