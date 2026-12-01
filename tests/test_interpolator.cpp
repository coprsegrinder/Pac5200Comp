// The smoothing of motion (Step 59): the sprites found in a frame, the pairing with the previous frame, the pictures in
// between; and, with the game running (the user's ROM and firmware), that the last picture of a frame is exactly the
// machine's frame, and how many of the sprites of real play could be followed.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

#include "pm/hw/controls.hpp"
#include "pm/hw/interpolator.hpp"
#include "pm/hw/machine.hpp"
#include "pm/hw/palette.hpp"
#include "pm/rom.hpp"
#include "pm_test.hpp"

namespace {

const char *g_rom_path = nullptr;
const char *g_firmware_path = nullptr;

std::vector<std::uint8_t> read_file(const char *path) {
    std::ifstream f(path != nullptr ? path : "", std::ios::binary);
    return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// A layer set with a block of `w` x `h` pixels of player `player` at (x, y) in colour `colour`.
void block(pm::hw::Layers &layers, unsigned player, unsigned x, unsigned y, unsigned w, unsigned h,
           std::uint8_t colour) {
    for (unsigned j = 0; j < h; ++j) {
        for (unsigned i = 0; i < w; ++i) {
            layers.sprites[y + j][x + i] = static_cast<std::uint8_t>(layers.sprites[y + j][x + i] | 1u << player);
            layers.sprite_colour[player][y + j][x + i] = colour;
        }
    }
}

std::uint32_t rgb(std::uint8_t colour) {
    const pm::hw::Rgb c = pm::hw::palette_rgb(colour);
    return static_cast<std::uint32_t>(c.r) << 16 | static_cast<std::uint32_t>(c.g) << 8 | c.b;
}

void clear(pm::hw::Layers &layers) {
    std::memset(&layers, 0, sizeof layers);
    std::memset(layers.pf_class, 4, sizeof layers.pf_class);
    std::memset(layers.priority, 1, sizeof layers.priority);
    std::memset(layers.background, 0x00, sizeof layers.background);
}

} // namespace

PM_TEST(a_sprite_that_moved_is_drawn_part_of_the_way_between_its_two_places) {
    static pm::hw::Layers a, b;
    clear(a);
    clear(b);
    block(a, 0, 100, 50, 8, 10, 0x1E);
    block(b, 0, 104, 50, 8, 10, 0x1E); // four pixels to the right
    pm::hw::Interpolator interpolator;
    interpolator.push(a);
    interpolator.push(b);
    PM_CHECK(interpolator.paired() == 1 && interpolator.unpaired() == 0);
    std::vector<std::uint32_t> canvas(pm::hw::Interpolator::kCanvasWidth * pm::hw::Interpolator::kCanvasHeight);
    const auto lit = [&](unsigned canvas_x, unsigned canvas_y) {
        return canvas[canvas_y * pm::hw::Interpolator::kCanvasWidth + canvas_x] == rgb(0x1E);
    };
    const unsigned s = pm::hw::Interpolator::kScale;
    interpolator.compose(1.0, canvas.data());
    PM_CHECK(lit(104 * s, 52 * s) && lit(111 * s + s - 1, 52 * s) && !lit(104 * s - 1, 52 * s) &&
             !lit(112 * s, 52 * s));
    interpolator.compose(0.0, canvas.data());
    PM_CHECK(lit(100 * s, 52 * s) && !lit(99 * s + s - 1, 52 * s) && !lit(108 * s, 52 * s));
    interpolator.compose(0.5, canvas.data());
    PM_CHECK(lit(102 * s, 52 * s) && !lit(102 * s - 1, 52 * s) && lit(109 * s + s - 1, 52 * s) &&
             !lit(110 * s, 52 * s));
}

PM_TEST(a_sprite_in_the_lowest_corridor_is_whole) {
    // below scan line 203 the index of a pixel (row * 336 + column) no longer fits in 16 bits: Pac-Man there was cut in
    // two
    static pm::hw::Layers a, b;
    clear(a);
    clear(b);
    block(a, 4, 60, 191, 14, 10, 0x2E);
    block(b, 4, 62, 191, 14, 10, 0x2E);
    pm::hw::Interpolator interpolator;
    interpolator.push(a);
    interpolator.push(b);
    PM_CHECK(interpolator.paired() == 1);
    PM_CHECK(interpolator.sprites().size() == 1 && interpolator.sprites()[0].top == 191 &&
             interpolator.sprites()[0].bottom == 200);
    std::vector<std::uint32_t> canvas(pm::hw::Interpolator::kCanvasWidth * pm::hw::Interpolator::kCanvasHeight);
    interpolator.compose(1.0, canvas.data());
    const unsigned s = pm::hw::Interpolator::kScale;
    PM_CHECK(canvas[200 * s * pm::hw::Interpolator::kCanvasWidth + 70 * s] == rgb(0x2E));
}

PM_TEST(a_sprite_that_jumped_far_or_has_no_partner_is_not_moved) {
    static pm::hw::Layers a, b;
    clear(a);
    clear(b);
    block(a, 1, 10, 50, 8, 10, 0x2E);
    block(b, 1, 300, 50, 8, 10, 0x2E);  // through the tunnel
    block(b, 2, 100, 100, 8, 10, 0x3E); // new
    pm::hw::Interpolator interpolator;
    interpolator.push(a);
    interpolator.push(b);
    PM_CHECK(interpolator.paired() == 0 && interpolator.unpaired() == 2);
    std::vector<std::uint32_t> canvas(pm::hw::Interpolator::kCanvasWidth * pm::hw::Interpolator::kCanvasHeight);
    interpolator.compose(0.25, canvas.data());
    const unsigned s = pm::hw::Interpolator::kScale;
    PM_CHECK(canvas[50 * s * pm::hw::Interpolator::kCanvasWidth + 300 * s] == rgb(0x2E));
    PM_CHECK(canvas[100 * s * pm::hw::Interpolator::kCanvasWidth + 100 * s] == rgb(0x3E));
    PM_CHECK(canvas[50 * s * pm::hw::Interpolator::kCanvasWidth + 10 * s] == rgb(0x00));
}

PM_TEST(a_sprite_is_paired_only_with_a_sprite_of_the_same_player) {
    static pm::hw::Layers a, b;
    clear(a);
    clear(b);
    block(a, 0, 100, 50, 8, 10, 0x1E);
    block(b, 1, 102, 50, 8, 10, 0x1E); // another player at nearly the same place
    pm::hw::Interpolator interpolator;
    interpolator.push(a);
    interpolator.push(b);
    PM_CHECK(interpolator.paired() == 0 && interpolator.unpaired() == 1);
}

PM_TEST(a_sprite_behind_the_playfield_stays_behind_it_as_it_moves) {
    static pm::hw::Layers a, b;
    clear(a);
    clear(b);
    // priority 4 (register bit 2): the playfield in front of the players; a wall of playfield colour 1 at x 106-109
    for (pm::hw::Layers *l : {&a, &b}) {
        std::memset(l->priority, 4, sizeof l->priority);
        for (unsigned y = 40; y < 70; ++y) {
            for (unsigned x = 106; x < 110; ++x) {
                l->pf_class[y][x] = 1;
                l->background[y][x] = 0x44;
            }
        }
    }
    block(a, 0, 100, 50, 8, 10, 0x1E);
    block(b, 0, 103, 50, 8, 10, 0x1E);
    pm::hw::Interpolator interpolator;
    interpolator.push(a);
    interpolator.push(b);
    std::vector<std::uint32_t> canvas(pm::hw::Interpolator::kCanvasWidth * pm::hw::Interpolator::kCanvasHeight);
    interpolator.compose(0.5, canvas.data());
    const unsigned s = pm::hw::Interpolator::kScale;
    PM_CHECK(canvas[52 * s * pm::hw::Interpolator::kCanvasWidth + 107 * s] == rgb(0x44)); // the wall is in front
    PM_CHECK(canvas[52 * s * pm::hw::Interpolator::kCanvasWidth + 103 * s] == rgb(0x1E)); // the sprite elsewhere
}

PM_TEST(in_real_play_the_last_picture_of_a_frame_is_the_machines_frame_and_most_sprites_are_followed) {
    if (g_rom_path == nullptr || g_firmware_path == nullptr) {
        PM_SKIP("no ROM or firmware given");
    }
    const std::vector<std::uint8_t> rom = read_file(g_rom_path);
    const std::vector<std::uint8_t> firmware = read_file(g_firmware_path);
    if (rom.size() != pm::kRomSize || firmware.size() != 2048) {
        PM_SKIP("ROM or firmware not found");
    }
    const pm::Tables tables = {rom.data()};
    pm::hw::Machine machine(tables, firmware.data());
    machine.power_on();
    machine.enable_layers(true);
    pm::hw::Interpolator interpolator;
    std::vector<std::uint32_t> canvas(pm::hw::Interpolator::kCanvasWidth * pm::hw::Interpolator::kCanvasHeight);
    double push_us = 0, compose_us = 0;
    std::vector<std::uint32_t> previous(pm::hw::kFrameWidth * pm::hw::kFrameHeight, 0); // the frame before, as colours
    unsigned long first_differences = 0, sprite_cells = 0, alike_cells = 0;
    unsigned frames = 0, wrong_frames = 0, paired = 0, unpaired = 0, moved_pictures = 0;
    pm::hw::Stick stick;
    for (unsigned k = 0; k < 1800; ++k) {
        const bool start = machine.next_vbi_frame() == 700;
        stick = pm::hw::Stick();
        stick.right = (k / 90) % 4 == 0 || (k / 90) % 4 == 1;
        stick.up = (k / 90) % 4 == 2;
        stick.left = (k / 90) % 4 == 3;
        machine.run_frame(pm::hw::make_input(stick), start ? 0x0C : pm::hw::kNoKey, nullptr, 0);
        if (machine.next_vbi_frame() < 760) {
            continue;
        }
        const auto t0 = std::chrono::steady_clock::now();
        for (unsigned y = 0; y < pm::hw::kFrameHeight;
             ++y) { // the playfield layer has no sprite in it: under a sprite it is not the sprite's colour
            for (unsigned x = 0; x < pm::hw::kFrameWidth; ++x) {
                if ((machine.layers().sprites[y][x] & 0x0F) != 0) {
                    ++sprite_cells;
                    alike_cells += machine.layers().background[y][x] == machine.picture().colour[y][x] ? 1u : 0u;
                }
            }
        }
        interpolator.push(machine.layers());
        const auto t1 = std::chrono::steady_clock::now();
        interpolator.compose(1.0, canvas.data());
        const auto t2 = std::chrono::steady_clock::now();
        push_us += std::chrono::duration<double, std::micro>(t1 - t0).count();
        compose_us += std::chrono::duration<double, std::micro>(t2 - t1).count();
        ++frames;
        bool same = true;
        const unsigned s = pm::hw::Interpolator::kScale;
        for (unsigned y = 0; y < pm::hw::kFrameHeight && same; ++y) {
            for (unsigned x = 0; x < pm::hw::kFrameWidth && same; ++x) {
                const std::uint32_t want = rgb(machine.picture().colour[y][x]);
                same = canvas[(y * s + 1) * pm::hw::Interpolator::kCanvasWidth + x * s + 2] == want &&
                       canvas[(y * s + 3) * pm::hw::Interpolator::kCanvasWidth + x * s] == want;
            }
        }
        wrong_frames += same ? 0u : 1u;
        if (!same && std::getenv("PM_SHOW") != nullptr && wrong_frames < 4) {
            unsigned shown = 0;
            for (unsigned y = 0; y < pm::hw::kFrameHeight && shown < 5; ++y) {
                for (unsigned x = 0; x < pm::hw::kFrameWidth && shown < 5; ++x) {
                    const std::uint32_t want = rgb(machine.picture().colour[y][x]);
                    const std::uint32_t got = canvas[(y * s + 1) * pm::hw::Interpolator::kCanvasWidth + x * s + 2];
                    if (got != want) {
                        std::printf(
                            "  frame %llu cell (%u,%u): machine %06X canvas %06X sprites %02X pf %u prior %02X%c",
                            static_cast<unsigned long long>(machine.next_vbi_frame()), x, y, want, got,
                            machine.layers().sprites[y][x], machine.layers().pf_class[y][x],
                            machine.layers().priority[y], 10);
                        ++shown;
                    }
                }
            }
        }
        paired += interpolator.paired();
        unpaired += interpolator.unpaired();
        if (frames > 1) {
            // the first picture of the frame is the previous frame again, where the sprites kept their shape (a sprite
            // that changed its shape or appeared differs): few cells differ
            std::vector<std::uint32_t> first(canvas.size());
            interpolator.compose(0.0, first.data());
            unsigned differ = 0;
            for (unsigned y = 0; y < pm::hw::kFrameHeight; ++y) {
                for (unsigned x = 0; x < pm::hw::kFrameWidth; ++x) {
                    differ += first[(y * pm::hw::Interpolator::kScale + 1) * pm::hw::Interpolator::kCanvasWidth +
                                    x * pm::hw::Interpolator::kScale + 2] != previous[y * pm::hw::kFrameWidth + x]
                                  ? 1u
                                  : 0u;
                }
            }
            first_differences += differ;
            std::vector<std::uint32_t> half(canvas.size());
            interpolator.compose(0.5, half.data());
            moved_pictures += half != canvas ? 1u : 0u;
        }
        for (unsigned y = 0; y < pm::hw::kFrameHeight; ++y) {
            for (unsigned x = 0; x < pm::hw::kFrameWidth; ++x) {
                previous[y * pm::hw::kFrameWidth + x] = rgb(machine.picture().colour[y][x]);
            }
        }
    }
    std::printf("  %u frames: the last picture differs from the machine's frame in %u; %u sprites followed, %u not; %u "
                "frames with a picture between%c",
                frames, wrong_frames, paired, unpaired, moved_pictures, 10);
    std::printf(
        "  a frame is taken in %.0f microseconds and a picture between composed in %.0f microseconds on average%c",
        push_us / frames, compose_us / frames, 10);
    std::printf("  the first picture of a frame differs from the frame before in %.1f cells on average%c",
                static_cast<double>(first_differences) / frames, 10);
    PM_CHECK(sprite_cells > 10000 && alike_cells * 4 < sprite_cells); // the playfield layer is not the whole picture
    PM_CHECK(frames > 1000 && first_differences < 100ul * frames);
    PM_CHECK(wrong_frames == 0);
    PM_CHECK(paired > 0 && paired * 10 >= (paired + unpaired) * 8); // 80 % or more
    PM_CHECK(moved_pictures > 100);
}

int main(int argc, char **argv) {
    if (argc > 2) {
        g_rom_path = argv[1];
        g_firmware_path = argv[2];
    }
    return pmt::run_all();
}

PM_TEST(in_the_intermissions_the_smoothed_pictures_stay_near_the_machines_frames) {
    if (g_rom_path == nullptr || g_firmware_path == nullptr) {
        PM_SKIP("no ROM or firmware given");
    }
    const std::vector<std::uint8_t> rom = read_file(g_rom_path);
    const std::vector<std::uint8_t> firmware = read_file(g_firmware_path);
    if (rom.size() != pm::kRomSize || firmware.size() != 2048) {
        PM_SKIP("ROM or firmware not found");
    }
    const pm::Tables tables = {rom.data()};
    std::vector<std::uint32_t> canvas(pm::hw::Interpolator::kCanvasWidth * pm::hw::Interpolator::kCanvasHeight);
    for (unsigned n = 1; n <= 3; ++n) {
        pm::hw::Machine machine(tables, firmware.data());
        machine.power_on();
        machine.enable_layers(true);
        pm::hw::Interpolator interpolator;
        std::vector<std::uint32_t> previous(pm::hw::kFrameWidth * pm::hw::kFrameHeight, 0);
        bool asked = false, seen = false;
        static pm::hw::Layers last_layers;
        unsigned movie_frames = 0, bg_changes = 0, bg_cells = 0;
        unsigned long differ_total = 0, worst = 0, unpaired = 0, paired = 0, inexact = 0, moved = 0;
        for (unsigned k = 0; k < 6000; ++k) {
            std::uint8_t key = pm::hw::kNoKey;
            if (!asked && machine.on_title() && machine.started() && k % 30 == 0) {
                key = 0x0C;
            }
            if (!asked && machine.play_intermission(n)) {
                asked = true;
            }
            machine.run_frame(pm::hw::make_input(pm::hw::Stick()), key, nullptr, 0);
            seen = seen || machine.in_intermission();
            const bool movie = machine.in_intermission();
            interpolator.push(machine.layers(), !machine.in_intermission());
            if (movie && movie_frames > 0) {
                unsigned c = 0;
                for (unsigned y = 0; y < pm::hw::kFrameHeight; ++y) {
                    for (unsigned x = 0; x < pm::hw::kFrameWidth; ++x) {
                        c += last_layers.background[y][x] != machine.layers().background[y][x] ? 1u : 0u;
                    }
                }
                bg_changes += c > 0 ? 1u : 0u;
                bg_cells += c;
            }
            std::memcpy(&last_layers, &machine.layers(), sizeof last_layers);
            if (movie) {
                interpolator.compose(1.0, canvas.data());
                for (unsigned y = 0; y < pm::hw::kFrameHeight; ++y) {
                    for (unsigned x = 0; x < pm::hw::kFrameWidth; ++x) {
                        if (canvas[(y * 4 + 1) * pm::hw::Interpolator::kCanvasWidth + x * 4 + 2] !=
                            rgb(machine.picture().colour[y][x])) {
                            ++inexact;
                        }
                    }
                }
                std::vector<std::uint32_t> half(canvas.size());
                interpolator.compose(0.5, half.data());
                moved += half != canvas ? 1u : 0u; // (canvas holds the t = 1 picture)
                interpolator.compose(0.0, canvas.data());
                unsigned differ = 0;
                for (unsigned y = 0; y < pm::hw::kFrameHeight; ++y) {
                    for (unsigned x = 0; x < pm::hw::kFrameWidth; ++x) {
                        differ += canvas[(y * 4 + 1) * pm::hw::Interpolator::kCanvasWidth + x * 4 + 2] !=
                                          previous[y * pm::hw::kFrameWidth + x]
                                      ? 1u
                                      : 0u;
                    }
                }
                if (movie_frames > 0) {
                    differ_total += differ;
                    worst = differ > worst ? differ : worst;
                    paired += interpolator.paired();
                    unpaired += interpolator.unpaired();
                    if (differ > 300 && std::getenv("PM_SHOW") != nullptr) {
                        std::printf("   movie frame %u: %u cells, paired %u unpaired %u%c", movie_frames, differ,
                                    interpolator.paired(), interpolator.unpaired(), 10);
                    }
                }
                ++movie_frames;
            }
            for (unsigned y = 0; y < pm::hw::kFrameHeight; ++y) {
                for (unsigned x = 0; x < pm::hw::kFrameWidth; ++x) {
                    previous[y * pm::hw::kFrameWidth + x] = rgb(machine.picture().colour[y][x]);
                }
            }
            if (seen && !machine.in_intermission()) {
                break;
            }
        }
        std::printf("  intermission %u: %u movie frames; first picture differs in %.1f cells on average, %lu at worst; "
                    "%lu sprites followed, %lu not; last picture wrong in %lu cells; playfield changed in %u frames "
                    "(%u cells); a picture between differs from the frame in %lu frames%c",
                    n, movie_frames, movie_frames > 1 ? static_cast<double>(differ_total) / (movie_frames - 1) : 0.0,
                    worst, paired, unpaired, inexact, bg_changes, bg_cells, moved, 10);
        PM_CHECK(seen && movie_frames > 100 && moved == 0 && inexact == 0);
    }
}

PM_TEST(uneven_steps_of_the_game_are_spread_over_several_frames_when_smoothing_is_on) {
    static pm::hw::Layers frame;
    std::vector<std::uint32_t> canvas(pm::hw::Interpolator::kCanvasWidth * pm::hw::Interpolator::kCanvasHeight);
    const auto left_edge = [&](double t, pm::hw::Interpolator &in) { // canvas column of the sprite's left edge
        in.compose(t, canvas.data());
        for (unsigned x = 0; x < pm::hw::Interpolator::kCanvasWidth; ++x) {
            if (canvas[55 * pm::hw::Interpolator::kScale * pm::hw::Interpolator::kCanvasWidth + x] == rgb(0x1E)) {
                return static_cast<double>(x);
            }
        }
        return -1.0;
    };
    // the game's pattern: a step of 2 half colour clocks in some frames, a rest in the others
    const unsigned pattern[] = {2, 0, 2, 2, 0, 0, 2, 0, 2, 2, 0, 2, 0, 0, 2, 2};
    // the variation of the speed (per frame) of the drawn sprite, with and without smoothing
    const auto roughness = [&](double k) {
        pm::hw::Interpolator in;
        in.set_smoothing(k);
        unsigned x = 60;
        double last = -1, sum = 0, sum2 = 0;
        unsigned n = 0;
        for (unsigned f = 0; f < 64; ++f) {
            x += pattern[f % 16];
            clear(frame);
            block(frame, 0, x, 50, 8, 10, 0x1E);
            in.push(frame);
            if (f < 16) {
                continue; // the filter settles
            }
            const double e = left_edge(1.0, in); // where the picture of this frame ends
            if (last >= 0) {
                sum += e - last;
                sum2 += (e - last) * (e - last);
                ++n;
            }
            last = e;
        }
        const double mean = sum / n;
        return sum2 / n - mean * mean;
    };
    const double rough = roughness(1.0), smooth = roughness(0.35);
    std::printf("speed variance: %.3f exact, %.3f smoothed%c", rough, smooth, 10);
    PM_CHECK(smooth < 0.5 * rough);
}

PM_TEST(a_ghost_that_becomes_a_score_is_a_new_thing_and_pops_in_place) {
    static pm::hw::Layers a, b;
    clear(a);
    clear(b);
    block(a, 1, 100, 50, 10, 12, 0x44); // a ghost
    block(b, 1, 102, 52, 6, 5, 0x1E);   // the score of the ghost eaten: smaller, in another colour
    pm::hw::Interpolator interpolator;
    interpolator.set_smoothing(0.35);
    interpolator.push(a);
    interpolator.push(b);
    PM_CHECK(interpolator.paired() == 0 && interpolator.unpaired() == 1);
    std::vector<std::uint32_t> canvas(pm::hw::Interpolator::kCanvasWidth * pm::hw::Interpolator::kCanvasHeight),
        exact(canvas.size());
    interpolator.compose(0.1, canvas.data());
    interpolator.compose(1.0, exact.data());
    PM_CHECK(canvas == exact); // at every moment of the frame the score is where the machine has it
}
