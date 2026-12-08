// The video model against what Altirra showed (Step 51, Stage 78): `tools/capture_video.py` records, for scenes of the
// original game (title screens, the maze with its players), the RAM, the ANTIC and GTIA registers at the start of the
// frame, the writes of the frame with their scan line and cycle, and the picture Altirra showed, cut into cells of one
// half colour clock by one scan line and given as colour values (the colour table is Altirra's, measured with
// `tools/make_test_carts.py palette`). The model must give, for every cell of the picture, the colour value Altirra
// showed. The tests that need the local captures, the ROM and the console firmware (the 5200's character set at
// `$F800`) skip when they are absent.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "pm/hw/palette.hpp"
#include "pm/hw/video.hpp"
#include "pm/ram_access.hpp"
#include "pm/rom.hpp"
#include "pm_test.hpp"

static const char *g_rom_path = nullptr;
static const char *g_firmware_path = nullptr;
static const char *g_scene_dir = nullptr;

namespace {

struct Scene {
    std::string name;
    std::vector<std::uint8_t> ram;
    std::vector<std::pair<std::uint16_t, std::uint8_t>> state;
    std::vector<pm::hw::TimedWrite> events;
    std::vector<std::vector<std::uint8_t>> picture;
};

std::vector<std::uint8_t> from_hex(const std::string &hex) {
    std::vector<std::uint8_t> out;
    for (std::size_t i = 0; i + 1 < hex.size(); i += 2) {
        out.push_back(static_cast<std::uint8_t>(std::strtoul(hex.substr(i, 2).c_str(), nullptr, 16)));
    }
    return out;
}

bool load_scene(const std::string &name, Scene &scene) {
    std::ifstream in(std::string(g_scene_dir) + "/scene_" + name + ".txt");
    if (!in) {
        return false;
    }
    scene.name = name;
    std::string line;
    while (std::getline(in, line)) {
        if (line.compare(0, 4, "RAM;") == 0) {
            scene.ram = from_hex(line.substr(4));
        } else if (line.compare(0, 2, "I;") == 0) {
            unsigned a = 0, v = 0;
            std::sscanf(line.c_str(), "I;%x;%x", &a, &v);
            scene.state.emplace_back(static_cast<std::uint16_t>(a), static_cast<std::uint8_t>(v));
        } else if (line.compare(0, 2, "E;") == 0) {
            unsigned v = 0, h = 0, a = 0, val = 0;
            std::sscanf(line.c_str(), "E;%u;%u;%x;%x", &v, &h, &a, &val);
            scene.events.push_back({static_cast<std::uint16_t>(v), static_cast<std::uint16_t>(h),
                                    static_cast<std::uint16_t>(a), static_cast<std::uint8_t>(val)});
        } else if (line.compare(0, 2, "P;") == 0) {
            scene.picture.push_back(from_hex(line.substr(2)));
        }
    }
    return scene.ram.size() == 0x4000 && scene.picture.size() == pm::hw::kFrameHeight;
}

std::vector<std::uint8_t> read_file(const char *path) {
    std::vector<std::uint8_t> data;
    std::FILE *f = std::fopen(path, "rb");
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

} // namespace

PM_TEST(the_model_draws_the_pictures_altirra_showed) {
    if (g_rom_path == nullptr || g_firmware_path == nullptr || g_scene_dir == nullptr) {
        PM_SKIP("no ROM, firmware or scene directory given");
    }
    const std::vector<std::uint8_t> rom = read_file(g_rom_path);
    const std::vector<std::uint8_t> firmware = read_file(g_firmware_path);
    std::ifstream list(std::string(g_scene_dir) + "/scenes.txt");
    if (rom.size() != pm::kRomSize || firmware.size() != 2048 || !list) {
        PM_SKIP("ROM, 5200.rom or scenes not found (run tools/capture_video.py)");
    }
    const pm::Tables tables = {rom.data()};
    static pm::Ram ram;
    static pm::hw::Frame frame;
    std::string name;
    unsigned scenes = 0;
    while (std::getline(list, name)) {
        Scene scene;
        if (name.empty() || !load_scene(name, scene)) {
            continue;
        }
        ++scenes;
        std::memcpy(&ram, scene.ram.data(), sizeof ram);
        pm::hw::Video video;
        for (const auto &s : scene.state) {
            video.write(s.first, s.second);
        }
        pm::hw::Memory memory{&ram, &tables, firmware.data()};
        video.render(memory, scene.events.data(), scene.events.size(), frame);
        unsigned bad = 0, compared = 0;
        for (unsigned y = 0; y < pm::hw::kFrameHeight; ++y) {
            for (unsigned x = 0; x < pm::hw::kFrameWidth; ++x) {
                const std::uint8_t expected = scene.picture[y][x];
                if (expected == 0xFF) {
                    continue;
                }
                ++compared;
                if (frame.colour[y][x] != expected) {
                    if (bad < 8) {
                        std::printf("  %s: line %u cell %u: model %02X, Altirra %02X\n", name.c_str(), y + 8, x,
                                    frame.colour[y][x], expected);
                    }
                    ++bad;
                }
            }
        }
        std::printf("  %s: %u cells compared, %u different\n", name.c_str(), compared, bad);
        PM_CHECK(bad == 0);
        PM_CHECK(compared > 70000);
    }
    if (scenes == 0) {
        PM_SKIP("no scene files");
    }
}

namespace {

// A small world for the synthetic tests: a display list at `$0200`, the text of one row, the character set at `$3000`.
struct World {
    pm::Ram *ram;
    std::vector<std::uint8_t> rom = std::vector<std::uint8_t>(pm::kRomSize);
    pm::Tables tables = {rom.data()};
    pm::hw::Video video;
    pm::hw::Frame frame{};

    explicit World(pm::Ram &r) : ram(&r) {
        std::memset(ram, 0, sizeof *ram);
        const auto reg = [&](std::uint16_t a, std::uint8_t v) { video.write(a, v); };
        reg(0xD400, 0x3E); // DMACTL: normal playfield, missile and player DMA, one-line resolution, display list DMA
        reg(0xD402, 0x00); // DLIST = $0200
        reg(0xD403, 0x02);
        reg(0xD409, 0x30); // CHBASE
        reg(0xD407, 0x20); // PMBASE
        reg(0xC01D, 3);    // GRACTL
        reg(0xC01B, 1);    // PRIOR: players in front
        reg(0xC016, 0x22); // COLPF0
        reg(0xC017, 0x44); // COLPF1
        reg(0xC018, 0x66); // COLPF2
        reg(0xC019, 0x88); // COLPF3
        reg(0xC01A, 0x0E); // COLBK
        for (unsigned k = 0; k < 4; ++k) {
            reg(static_cast<std::uint16_t>(0xC012 + k), static_cast<std::uint8_t>(0xA0 + 2 * k)); // COLPM0-3
        }
        pm::ram_at(*ram, 0x0200) = 0x70; // 16 blank lines: the first text row is at scan line 24
        pm::ram_at(*ram, 0x0201) = 0x70;
    }
    void list(std::uint8_t mode, std::uint16_t screen) {
        pm::ram_at(*ram, 0x0202) = static_cast<std::uint8_t>(mode | 0x40);
        pm::ram_at(*ram, 0x0203) = static_cast<std::uint8_t>(screen & 255);
        pm::ram_at(*ram, 0x0204) = static_cast<std::uint8_t>(screen >> 8);
        pm::ram_at(*ram, 0x0205) = 0x41;
        pm::ram_at(*ram, 0x0206) = 0x00;
        pm::ram_at(*ram, 0x0207) = 0x02;
    }
    void render(const std::vector<pm::hw::TimedWrite> &events = {}) {
        const pm::hw::Memory memory{ram, &tables};
        video.render(memory, events.data(), events.size(), frame);
    }
    std::uint8_t at(unsigned line, unsigned clock, unsigned half = 0) const {
        return frame.colour[line - pm::hw::kFirstDisplayLine][clock * 2 + half - pm::hw::kPictureLeft];
    }
};

pm::Ram g_synthetic_ram;

} // namespace

PM_TEST(the_palette_is_the_measured_one) {
    PM_CHECK(pm::hw::palette_rgb(0).r == 0 && pm::hw::palette_rgb(0).g == 0 && pm::hw::palette_rgb(0).b == 0);
    for (unsigned c = 0; c < 256; c += 2) {
        const pm::hw::Rgb a = pm::hw::palette_rgb(static_cast<std::uint8_t>(c));
        const pm::hw::Rgb b = pm::hw::palette_rgb(static_cast<std::uint8_t>(c + 1)); // luminance bit 0 is not used
        PM_CHECK(a.r == b.r && a.g == b.g && a.b == b.b);
        for (unsigned d = c + 2; d < 256; d += 2) {
            const pm::hw::Rgb e = pm::hw::palette_rgb(static_cast<std::uint8_t>(d));
            PM_CHECK(c == 0 || !(a.r == e.r && a.g == e.g && a.b == e.b)); // the 127 colours but black are distinct
        }
    }
    unsigned previous = 0;
    for (unsigned lum = 2; lum < 16; lum += 2) { // the grey ramp rises
        const pm::hw::Rgb g = pm::hw::palette_rgb(static_cast<std::uint8_t>(lum));
        PM_CHECK(static_cast<unsigned>(g.r + g.g + g.b) > previous);
        previous = static_cast<unsigned>(g.r + g.g + g.b);
    }
}

PM_TEST(text_modes_draw_their_pixels_in_the_colours_of_their_registers) {
    World w(g_synthetic_ram);
    // mode 4: the character 1 has the pixel values 0,1,2,3 in its rows; the character 129 is the same with PF3 for 3
    for (unsigned i = 0; i < 8; ++i) {
        pm::ram_at(*w.ram, static_cast<std::uint16_t>(0x3008 + i)) = 0x1B; // 00 01 10 11
    }
    pm::ram_at(*w.ram, 0x0400) = 1;
    pm::ram_at(*w.ram, 0x0401) = 129;
    w.list(4, 0x0400);
    w.render();
    PM_CHECK(w.at(24, 0x30) == 0x0E && w.at(24, 0x31) == 0x22 && w.at(24, 0x32) == 0x44 &&
             w.at(24, 0x33) == 0x66);                           // BK PF0 PF1 PF2
    PM_CHECK(w.at(24, 0x37) == 0x88 && w.at(24, 0x36) == 0x44); // PF3 by bit 7
    PM_CHECK(w.at(24, 0x2F) == 0x0E && w.at(24, 0x70) == 0x0E); // beyond the characters
    PM_CHECK(w.at(23, 0x31) == 0x0E && w.at(32, 0x31) == 0x0E); // above and below the 8 lines of the row
    pm::ram_at(*w.ram, 0x0400 + 39) = 1;                        // the last of the 40 characters ends at clock `$CF`
    w.render();
    PM_CHECK(w.at(24, 0xCF) == 0x66 && w.at(24, 0xD0) == 0x0E);
    pm::ram_at(*w.ram, 0x0400 + 39) = 0;
    // hires text (mode 2): the character 2 has 10101010; the pixels are half a colour clock wide; PF2 hue, PF1
    // luminance
    for (unsigned i = 0; i < 8; ++i) {
        pm::ram_at(*w.ram, static_cast<std::uint16_t>(0x3010 + i)) = 0xAA;
    }
    pm::ram_at(*w.ram, 0x0400) = 2;
    pm::ram_at(*w.ram, 0x0401) = 2 | 0x80;
    w.list(2, 0x0400);
    w.render();
    PM_CHECK(w.at(24, 0x30, 0) == 0x64 && w.at(24, 0x30, 1) == 0x66 && w.at(24, 0x31, 0) == 0x64);
    PM_CHECK(w.at(24, 0x34, 0) == 0x64); // character 130 with CHACTL 0: as the character 2
    w.video.write(0xD401, 2);            // CHACTL: inverse video for the characters with bit 7 set
    w.render();
    PM_CHECK(w.at(24, 0x34, 0) == 0x66 && w.at(24, 0x34, 1) == 0x64);
    w.video.write(0xD401, 1); // CHACTL: blank them
    w.render();
    PM_CHECK(w.at(24, 0x34, 0) == 0x66 && w.at(24, 0x34, 1) == 0x66);
    w.video.write(0xD401, 0);
    // modes 6 and 7: the character bits 7-6 choose the colour register; mode 7 doubles the lines
    for (unsigned i = 0; i < 8; ++i) {
        pm::ram_at(*w.ram, static_cast<std::uint16_t>(0x3008 + i)) = i == 0 ? 0xFF : 0x00;
    }
    pm::ram_at(*w.ram, 0x0400) = 0x01; // PF0
    pm::ram_at(*w.ram, 0x0401) = 0x41; // PF1
    pm::ram_at(*w.ram, 0x0402) = 0xC1; // PF3
    w.list(7, 0x0400);
    w.render();
    PM_CHECK(w.at(24, 0x30) == 0x22 && w.at(24, 0x38) == 0x44 && w.at(24, 0x40) == 0x88 && w.at(24, 0x48) == 0x0E);
    PM_CHECK(w.at(25, 0x30) == 0x22 && w.at(26, 0x30) == 0x0E); // the first glyph line is two scan lines high
}

PM_TEST(players_and_missiles_have_their_sizes_priorities_and_data) {
    World w(g_synthetic_ram);
    w.list(0x0F, 0x0400); // a mode that is not modelled: the playfield stays background
    for (unsigned line = 20; line < 30; ++line) {
        pm::ram_at(*w.ram, static_cast<std::uint16_t>(0x2400 + line)) = 0xC3; // player 0: 11000011
        pm::ram_at(*w.ram, static_cast<std::uint16_t>(0x2500 + line)) = 0x80; // player 1: its left pixel
        pm::ram_at(*w.ram, static_cast<std::uint16_t>(0x2300 + line)) = 0x0C; // missile 1 (bits 3-2)
    }
    w.video.write(0xC000, 100);
    w.video.write(0xC001, 100); // player 1 on player 0's first pixel: player 0 is in front
    w.video.write(0xC005, 120);
    w.render();
    PM_CHECK(w.at(25, 100) == 0xA0 && w.at(25, 101) == 0xA0 && w.at(25, 102) == 0x0E && w.at(25, 106) == 0xA0 &&
             w.at(25, 108) == 0x0E);
    PM_CHECK(w.at(19, 100) == 0x0E && w.at(30, 100) == 0x0E);
    PM_CHECK(w.at(25, 120) == 0xA2 && w.at(25, 121) == 0xA2 &&
             w.at(25, 122) == 0x0E); // missile 1: two clocks, a player colour
    w.video.write(0xC008, 1);        // SIZEP0: double width
    w.video.write(0xC00C, 0x0C);     // SIZEM: missile 1 quadruple (bits 3-2 = 11)
    w.render();
    PM_CHECK(w.at(25, 100) == 0xA0 && w.at(25, 103) == 0xA0 && w.at(25, 104) == 0x0E && w.at(25, 112) == 0xA0 &&
             w.at(25, 115) == 0xA0 && w.at(25, 116) == 0x0E);
    PM_CHECK(w.at(25, 127) == 0xA2 && w.at(25, 128) == 0x0E);
    w.video.write(0xC01B, 0x11); // fifth player: the missiles take the colour of playfield 3
    w.render();
    PM_CHECK(w.at(25, 120) == 0x88);
    // double-line resolution: the data byte of a scan line is the one of line / 2, the memory layout is another
    w.video.write(0xC01B, 1);
    w.video.write(0xC008, 0);
    w.video.write(0xC00C, 0);
    w.video.write(0xD400, 0x2E);                    // DMACTL without the one-line bit
    w.video.write(0xD407, 0x28);                    // PMBASE
    pm::ram_at(*w.ram, 0x2800 + 0x200 + 10) = 0xFF; // player 0, double-line byte 10 = scan lines 20 and 21
    w.render();
    PM_CHECK(w.at(20, 100) == 0xA0 && w.at(21, 107) == 0xA0 && w.at(22, 100) == 0x0E && w.at(19, 100) == 0x0E);
    // without GRACTL the graphics come from GRAFP0-3 and GRAFM, not from memory
    w.video.write(0xC01D, 0);
    w.video.write(0xC00D, 0x01); // GRAFP0: the last pixel only
    w.render();
    PM_CHECK(w.at(20, 100) == 0x0E && w.at(20, 107) == 0xA0 && w.at(21, 107) == 0xA0);
}

PM_TEST(the_screen_address_wraps_at_four_kilobytes) {
    World w(g_synthetic_ram);
    for (unsigned i = 0; i < 8; ++i) {
        pm::ram_at(*w.ram, static_cast<std::uint16_t>(0x3008 + i)) = 0x55; // character 1: all PF0 pixels
        pm::ram_at(*w.ram, static_cast<std::uint16_t>(0x3010 + i)) = 0xAA; // character 2: all PF1 pixels
    }
    pm::ram_at(*w.ram, 0x0FFE) = 1;
    pm::ram_at(*w.ram, 0x0FFF) = 1;
    pm::ram_at(*w.ram, 0x0000) = 2; // after `$0FFF` the next byte is `$0000`, not `$1000`
    pm::ram_at(*w.ram, 0x1000) = 1;
    w.list(4, 0x0FFE);
    w.render();
    PM_CHECK(w.at(24, 0x30) == 0x22 && w.at(24, 0x30 + 4) == 0x22 &&
             w.at(24, 0x30 + 8) == 0x44); // the third character is the one at `$0000`
}

PM_TEST(priorities_and_register_writes_inside_a_line_follow_the_chip) {
    World w(g_synthetic_ram);
    for (unsigned i = 0; i < 8; ++i) {
        pm::ram_at(*w.ram, static_cast<std::uint16_t>(0x3008 + i)) =
            0xFF; // the character 1 is all PF2 pixels (value 3)
        pm::ram_at(*w.ram, static_cast<std::uint16_t>(0x2400 + 24 + i)) = 0xFF;
    }
    pm::ram_at(*w.ram, 0x0400) = 1;
    w.list(4, 0x0400);
    w.video.write(0xC000, 0x30);
    w.render();
    PM_CHECK(w.at(24, 0x30) == 0xA0); // priority 1: the player is in front of the playfield
    w.video.write(0xC01B, 4);
    w.render();
    PM_CHECK(w.at(24, 0x30) == 0x66); // priority 4: the playfield is in front
    w.video.write(0xC01B, 2);
    w.render();
    PM_CHECK(w.at(24, 0x30) == 0xA0); // priority 2: players 0 and 1 are in front of the playfield
    w.video.write(0xC01B, 8);
    w.render();
    PM_CHECK(w.at(24, 0x30) == 0xA0); // priority 8: PF0 and PF1 in front of the players, PF2 behind them
    // a colour register written inside a line changes the colour from that half colour clock on: line 40, cycle 60
    w.video.write(0xC01B, 1);
    const std::vector<pm::hw::TimedWrite> events = {{40, 60, 0xC01A, 0x3A}, {41, 0, 0xC01A, 0x0E}};
    w.render(events);
    const unsigned boundary = (60 * 4 + 4) - 88; // the write ends with its cycle: the first cell with the new colour
    PM_CHECK(w.frame.colour[40 - 8][boundary - 1] == 0x0E && w.frame.colour[40 - 8][boundary] == 0x3A);
    PM_CHECK(w.frame.colour[40 - 8][pm::hw::kFrameWidth - 1] == 0x3A && w.frame.colour[41 - 8][0] == 0x0E);
}

PM_TEST(fine_scrolling_shifts_the_data_and_fetches_a_wider_row) {
    World w(g_synthetic_ram);
    for (unsigned i = 0; i < 8; ++i) {
        pm::ram_at(*w.ram, static_cast<std::uint16_t>(0x3008 + i)) = 0x55; // character 1: PF0 pixels
        pm::ram_at(*w.ram, static_cast<std::uint16_t>(0x3010 + i)) = 0xAA; // character 2: PF1 pixels
    }
    // two rows of mode 4 with the scrolling bit; the second has no LMS, so its memory follows the first's 48 bytes (a
    // wide row)
    pm::ram_at(*w.ram, 0x0202) = 0x54;
    pm::ram_at(*w.ram, 0x0203) = 0x00;
    pm::ram_at(*w.ram, 0x0204) = 0x04;
    pm::ram_at(*w.ram, 0x0205) = 0x14;
    pm::ram_at(*w.ram, 0x0206) = 0x41;
    pm::ram_at(*w.ram, 0x0207) = 0x00;
    pm::ram_at(*w.ram, 0x0208) = 0x02;
    pm::ram_at(*w.ram, 0x0400 + 4) = 1; // the first visible character of row 1 (the data starts 16 clocks left of it)
    pm::ram_at(*w.ram, 0x0400 + 48 + 4) = 2; // row 2 starts 48 bytes later
    pm::ram_at(*w.ram, 0x0400 + 40 + 4) = 1; // (where a 40-byte row would have put it)
    w.render();
    PM_CHECK(w.at(24, 0x30) == 0x22 && w.at(32, 0x30) == 0x44);
    pm::ram_at(*w.ram, 0x0400 + 5) = 2;
    w.video.write(0xD404, 4); // HSCROL = 4 clocks: the data moves right by 4 clocks
    w.render();
    PM_CHECK(w.at(24, 0x30) == 0x0E && w.at(24, 0x30 + 3) == 0x0E && w.at(24, 0x30 + 4 + 4) == 0x44);
    PM_CHECK(w.at(24, 0x30 + 3) == 0x0E);
    w.video.write(0xD404, 0);
}

PM_TEST(only_the_supported_5200_rom_is_taken_as_the_firmware) {
    if (g_firmware_path == nullptr) {
        PM_SKIP("no firmware given");
    }
    std::vector<std::uint8_t> firmware = read_file(g_firmware_path);
    if (firmware.size() != pm::kFirmwareSize) {
        PM_SKIP("5200.rom not found");
    }
    PM_CHECK(pm::firmware_is_valid({firmware.data(), firmware.size()}));
    PM_CHECK(!pm::firmware_is_valid({firmware.data(), firmware.size() - 1}));
    PM_CHECK(!pm::firmware_is_valid({nullptr, firmware.size()}));
    firmware[100] ^= 1;
    PM_CHECK(!pm::firmware_is_valid({firmware.data(), firmware.size()}));
}

int main(int argc, char **argv) {
    if (argc > 3) {
        g_rom_path = argv[1];
        g_firmware_path = argv[2];
        g_scene_dir = argv[3];
    }
    return pmt::run_all();
}
