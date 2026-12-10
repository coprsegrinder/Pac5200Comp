// The pictures the program draws over the game (the pause menu's pages in their states, the achievement notice), each
// one pinned by a checksum of its pixels (Step 76). The pictures were looked at and approved by the user when each was
// made; the checksums keep them as they were: a change of a single pixel, of the position of a line or of a colour
// fails the test and prints the new checksum. After a change that was meant (and looked at), the table is made again:
//
//   test_pinned_pictures --write tests/pinned_pictures.hpp
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../src/port/app/menu.hpp"
#include "../src/port/app/toast.hpp"
#include "pinned_pictures.hpp"
#include "pm_test.hpp"

using pm::app::Achievement;
using pm::app::Command;
using pm::app::Device;
using pm::app::Menu;
using pm::app::Toasts;

namespace {

constexpr int kW = 336, kH = 240;

std::uint64_t checksum(const std::vector<std::uint32_t> &pixels) { // FNV-1a over the four bytes of each pixel
    std::uint64_t h = 1469598103934665603ULL;
    for (const std::uint32_t p : pixels) {
        for (int shift = 0; shift < 32; shift += 8) {
            h = (h ^ (p >> shift & 0xFFu)) * 1099511628211ULL;
        }
    }
    return h;
}

struct Picture {
    std::string name;
    std::uint64_t sum;
};

std::vector<Picture> all_pictures() {
    std::vector<Picture> out;
    const auto menu_picture = [&](const std::string &name, const Menu &menu) {
        std::vector<std::uint32_t> pixels(kW * kH, 0x808080);
        menu.draw({pixels.data(), kW, kH});
        out.push_back({name, checksum(pixels)});
        if (const char *dir = std::getenv("PM_DUMP_PICTURES")) { // to look at them: PM_DUMP_PICTURES=folder test_pinned_pictures
            std::string file = std::string(dir) + "/" + name + ".ppm";
            for (char &c : file) {
                if (c == ',') c = '_';
            }
            if (std::FILE *f = std::fopen(file.c_str(), "wb")) {
                std::fprintf(f, "P6\n%d %d\n255\n", kW, kH);
                for (std::uint32_t px : pixels) {
                    const unsigned char rgb[3] = {static_cast<unsigned char>(px >> 16), static_cast<unsigned char>(px >> 8), static_cast<unsigned char>(px)};
                    std::fwrite(rgb, 1, 3, f);
                }
                std::fclose(f);
            }
        }
    };
    const auto down = [](Menu &m, int n) {
        for (int i = 0; i < n; ++i) {
            m.handle(Command::kDown);
        }
    };
    // the main page, each item chosen
    for (int i = 0; i < 9; ++i) {
        Menu m;
        m.open();
        down(m, i);
        menu_picture("main item " + std::to_string(i), m);
    }
    // the question pages (New Game, Restore Defaults and Exit Game), each answer chosen
    for (const int item : {1, 7, 8}) {
        for (int answer = 0; answer < 2; ++answer) {
            Menu m;
            m.open();
            down(m, item);
            m.handle(Command::kSelect);
            down(m, answer);
            menu_picture("question item " + std::to_string(item) + " answer " + std::to_string(answer), m);
        }
    }
    // the graphics page: each item chosen, both display modes, both frame rates, each shader, with and without OpenGL
    for (int item = 0; item < 6; ++item) {
        Menu m;
        m.show(Menu::Page::kGraphics);
        down(m, item);
        menu_picture("graphics item " + std::to_string(item), m);
    }
    for (int borderless = 0; borderless < 2; ++borderless) {
        for (int unlocked = 0; unlocked < 2; ++unlocked) {
            for (int crt = 0; crt < 4; ++crt) {
                Menu m;
                m.set_borderless(borderless != 0);
                m.set_unlocked(unlocked != 0);
                m.set_crt(crt);
                m.show(Menu::Page::kGraphics);
                menu_picture("graphics " + std::to_string(borderless) + std::to_string(unlocked) + std::to_string(crt),
                             m);
            }
        }
    }
    {
        Menu m;
        m.set_crt_available(false);
        m.show(Menu::Page::kGraphics);
        menu_picture("graphics without OpenGL", m);
        m.set_frame_counter(true);
        menu_picture("graphics with the frame counter on", m);
        m.set_frame_counter(false);
        m.set_save_failed(true);
        menu_picture("graphics, settings not saved", m);
    }
    // the sound page
    for (int item = 0; item < 4; ++item) {
        Menu m;
        m.show(Menu::Page::kSound);
        down(m, item);
        menu_picture("sound item " + std::to_string(item), m);
    }
    for (int volume : {0, 3, 7, 10}) {
        for (int mute = 0; mute < 2; ++mute) {
            Menu m;
            m.set_volume(volume);
            m.set_mute(mute != 0);
            m.show(Menu::Page::kSound);
            menu_picture("sound volume " + std::to_string(volume) + " mute " + std::to_string(mute), m);
        }
    }
    for (int filter = 0; filter < 3; ++filter) {
        Menu m;
        m.set_filter(filter);
        m.show(Menu::Page::kSound);
        menu_picture("sound filter " + std::to_string(filter), m);
    }
    // the controls page: the four devices, no pad, one pad that can do everything, two pads, each setting level
    for (Device d : {Device::kKeyboard, Device::kXbox, Device::kDualShock4, Device::kDualSense}) {
        for (int pads = 0; pads < 3; ++pads) {
            Menu m;
            m.set_device(d);
            m.set_pads(pads, 0, pads > 0, pads > 0 && d != Device::kXbox);
            m.show(Menu::Page::kControls);
            menu_picture("controls device " + std::to_string(static_cast<int>(d)) + " pads " + std::to_string(pads), m);
        }
    }
    for (int level = 0; level < 3; ++level) {
        Menu m;
        m.set_device(Device::kDualSense);
        m.set_pads(2, 0, true, true);
        m.set_vibration(level);
        m.set_light_bar(2 - level);
        m.show(Menu::Page::kControls);
        menu_picture("controls levels " + std::to_string(level), m);
        down(m, 1 + level);
        menu_picture("controls levels " + std::to_string(level) + " chosen", m);
    }
    {
        Menu m;
        m.set_device(Device::kKeyboard);
        m.show(Menu::Page::kControls);
        m.handle(Command::kRight);
        menu_picture("controls the next device", m);
        m.handle(Command::kLeft);
        m.handle(Command::kLeft);
        menu_picture("controls the device before", m);
    }
    {
        Menu m; // one step to the left from the keyboard goes round to the last, not to the next
        m.set_device(Device::kKeyboard);
        m.show(Menu::Page::kControls);
        m.handle(Command::kLeft);
        menu_picture("controls one to the left", m);
    }
    // help and the achievements
    {
        Menu m;
        m.show(Menu::Page::kTips);
        menu_picture("help", m);
    }
    for (int page = 0; page < 4; ++page) {
        for (int earned = 0; earned < 2; ++earned) {
            Menu m;
            pm::app::AchievementProgress progress;
            progress.unlocked = earned != 0 ? 0x0555555u : 0u;
            progress.dots = 1234;
            progress.stat_dots = 1234;
            progress.ghosts = 17;
            progress.stat_ghosts = 17;
            progress.games = 3;
            m.set_achievements(progress);
            m.show(Menu::Page::kAchievementList);
            for (int i = 0; i < page; ++i) {
                m.handle(Command::kRight);
            }
            menu_picture("achievements page " + std::to_string(page) + " earned " + std::to_string(earned), m);
            m.handle(Command::kDown);
            m.handle(Command::kDown);
            menu_picture("achievements page " + std::to_string(page) + " earned " + std::to_string(earned) + " chosen",
                         m);
        }
    }
    {
        Menu m;
        m.set_achievements_unsaved(true);
        m.show(Menu::Page::kAchievementList);
        menu_picture("achievements not saved", m);
    }
    {   // the Statistics page (G9): nothing yet, then a lifetime of play
        Menu m;
        m.show(Menu::Page::kStatistics);
        menu_picture("statistics none", m);
        pm::app::AchievementProgress progress;
        progress.started = 12;
        progress.play_frames = 215000;
        progress.dots = 4321;
        progress.stat_dots = 4321;
        progress.pills = 87;
        progress.ghosts = 345;
        progress.stat_ghosts = 345;
        progress.deaths = 29;
        progress.most_lives = 4;
        progress.longest = 61000;
        progress.best = 123450;
        m.set_achievements(progress);
        menu_picture("statistics played", m);
        m.set_achievements_unsaved(true);
        menu_picture("statistics not saved", m);
    }
    // the notice of an achievement: at several moments of its time, on a picture of one and of two times the size
    for (int scale = 1; scale <= 2; ++scale) {
        for (Achievement a : {Achievement::kFirstBite, Achievement::kPowerUp}) {
            Toasts t;
            t.push(a);
            t.tick();
            for (int age = 0; age < Toasts::kFrames; ++age) {
                if (age == 0 || age == 4 || age == 20 || age == 150 || age == 240 || age == 262 || age == 269) {
                    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(kW * scale * kH * scale), 0x204060);
                    t.draw({pixels.data(), kW * scale, kH * scale}, scale);
                    out.push_back({"toast " + std::to_string(static_cast<int>(a)) + " scale " + std::to_string(scale) +
                                       " age " + std::to_string(age),
                                   checksum(pixels)});
                }
                t.tick();
            }
        }
    }
    return out;
}

} // namespace

PM_TEST(every_picture_drawn_over_the_game_is_as_it_was_when_it_was_approved) {
    const std::vector<Picture> now = all_pictures();
    PM_CHECK(now.size() == sizeof pinned::pictures / sizeof pinned::pictures[0]);
    unsigned differ = 0;
    for (std::size_t i = 0; i < now.size() && i < sizeof pinned::pictures / sizeof pinned::pictures[0]; ++i) {
        if (now[i].name != pinned::pictures[i].name || now[i].sum != pinned::pictures[i].sum) {
            if (++differ <= 8) {
                std::printf("  %s: %016llx, pinned %s %016llx\n", now[i].name.c_str(),
                            static_cast<unsigned long long>(now[i].sum), pinned::pictures[i].name,
                            static_cast<unsigned long long>(pinned::pictures[i].sum));
            }
        }
    }
    PM_CHECK(differ == 0);
}

PM_TEST(the_pictures_differ_from_each_other_where_they_should) {
    // (a table of equal checksums would pin nothing)
    const std::vector<Picture> now = all_pictures();
    unsigned same_as_first = 0;
    for (const Picture &p : now) {
        same_as_first += p.sum == now[0].sum ? 1u : 0u;
    }
    PM_CHECK(same_as_first == 1);
}

int main(int argc, char **argv) {
    if (argc == 3 && std::strcmp(argv[1], "--write") == 0) {
        std::FILE *f = std::fopen(argv[2], "wb");
        if (f == nullptr) {
            return 1;
        }
        std::fprintf(
            f,
            "#pragma once\n// Made by `test_pinned_pictures --write`: the checksums of the pictures, as looked at.\n");
        std::fprintf(f, "#include <cstdint>\n\nnamespace pinned {\n\nstruct Entry {\n    const char *name;\n");
        std::fprintf(f, "    std::uint64_t sum;\n};\n\ninline const Entry pictures[] = {\n");
        for (const Picture &p : all_pictures()) {
            std::fprintf(f, "    {\"%s\", 0x%016llxULL},\n", p.name.c_str(), static_cast<unsigned long long>(p.sum));
        }
        std::fprintf(f, "};\n\n} // namespace pinned\n");
        std::fclose(f);
        return 0;
    }
    return pmt::run_all();
}
