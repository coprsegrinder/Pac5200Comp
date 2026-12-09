// The settings file (Step 61): the text format, what a bad file does, writing and reading back through the disk, and a
// folder that cannot be written.
#include <cstdio>
#include <filesystem>
#include <string>

#include "../src/port/app/settings.hpp"
#include "pm_test.hpp"

using pm::app::Settings;
using pm::app::SettingsGiven;

namespace {

std::string scratch_dir() {
    const std::filesystem::path p = std::filesystem::temp_directory_path() / "pm_settings_test";
    std::error_code ec;
    std::filesystem::remove_all(p, ec);
    std::filesystem::create_directories(p, ec);
    return p.string();
}

} // namespace

PM_TEST(the_defaults_are_borderless_fullscreen_and_unlocked_and_survive_a_round_trip) {
    Settings defaults;
    PM_CHECK(defaults.borderless && defaults.unlocked && defaults.volume == 10 && !defaults.mute &&
             defaults.filter == 1);
    Settings a;
    a.borderless = false;
    a.unlocked = false;
    for (int i = 0; i < 4; ++i) {
        Settings s = i & 1 ? Settings() : a;
        s.borderless = (i & 2) != 0;
        s.unlocked = (i & 1) != 0;
        Settings back;
        back.borderless = !s.borderless; // so that a missing line shows
        back.unlocked = !s.unlocked;
        const SettingsGiven given = pm::app::parse_settings(pm::app::format_settings(s), back);
        PM_CHECK(given.borderless && given.unlocked && back.borderless == s.borderless && back.unlocked == s.unlocked);
    }
}

PM_TEST(empty_junk_and_damaged_text_change_nothing) {
    const char *texts[] = {"",
                           "\n\n",
                           "junk",
                           "=",
                           "display_mode",
                           "display_mode=sideways\nfps=fast\n",
                           "\xFF\xFE\x01\x02garbage=\x80",
                           "display_mode=\nfps=\n",
                           "[section]\nx=y\n"};
    for (const char *t : texts) {
        Settings s;
        s.borderless = false;
        s.unlocked = false;
        const SettingsGiven given = pm::app::parse_settings(t, s);
        PM_CHECK(!given.borderless && !given.unlocked && !s.borderless && !s.unlocked);
    }
}

PM_TEST(spaces_capitals_crlf_comments_unknown_keys_and_the_last_good_line_are_fine) {
    Settings s;
    const SettingsGiven given =
        pm::app::parse_settings("# a comment\r\n; another\r\n  Display_Mode = WINDOWED \r\n"
                                "volume=7\r\nfps=native\r\nfps=bogus\r\ndisplay_mode=fullscreen\r\n"
                                "display_mode=windowed",
                                s);
    PM_CHECK(given.borderless && given.unlocked);
    PM_CHECK(!s.borderless && !s.unlocked); // the last good lines: windowed, native
}

PM_TEST(a_line_with_a_bad_value_leaves_the_other_settings_alone) {
    Settings s;
    const SettingsGiven given = pm::app::parse_settings("display_mode=windowed\nfps=warp\n", s);
    PM_CHECK(given.borderless && !given.unlocked && !s.borderless && s.unlocked);
}

PM_TEST(the_file_is_written_read_back_replaced_and_the_folder_made) {
    const std::string dir = scratch_dir();
    const std::string path = dir + "/save/settings.ini"; // the folder `save` does not exist yet
    PM_CHECK(pm::app::can_write_settings(path));
    Settings a;
    a.borderless = false;
    PM_CHECK(pm::app::write_settings_file(path, a));
    std::string text;
    PM_CHECK(pm::app::read_settings_text(path, text));
    Settings back;
    pm::app::parse_settings(text, back);
    PM_CHECK(!back.borderless && back.unlocked);
    Settings b = a;
    b.unlocked = false;
    PM_CHECK(pm::app::write_settings_file(path, b)); // replaces the file
    PM_CHECK(pm::app::read_settings_text(path, text));
    Settings again;
    pm::app::parse_settings(text, again);
    PM_CHECK(!again.borderless && !again.unlocked);
    PM_CHECK(!std::filesystem::exists(path + ".tmp") && !std::filesystem::exists(path + ".probe")); // nothing left over
    PM_CHECK(!pm::app::read_settings_text(dir + "/nothing.ini", text));
}

PM_TEST(a_folder_that_cannot_be_made_is_reported_not_a_crash) {
    const std::string dir = scratch_dir();
    const std::string blocker = dir + "/blocker"; // a file where a folder should be
    std::FILE *f = std::fopen(blocker.c_str(), "wb");
    PM_CHECK(f != nullptr);
    std::fclose(f);
    const std::string path = blocker + "/save/settings.ini";
    PM_CHECK(!pm::app::can_write_settings(path));
    PM_CHECK(!pm::app::write_settings_file(path, Settings()));
}

int main() { return pmt::run_all(); }

PM_TEST(the_volume_and_the_mute_are_kept_in_percent_and_on_off) {
    Settings s;
    s.volume = 6;
    s.mute = true;
    const std::string text = pm::app::format_settings(s);
    PM_CHECK(text.find("volume=60") != std::string::npos && text.find("mute=on") != std::string::npos);
    Settings back;
    const SettingsGiven given = pm::app::parse_settings(text, back);
    PM_CHECK(given.volume && given.mute && back.volume == 6 && back.mute);
    // rounded to a tenth; the ends; what is not a volume is ignored
    const struct {
        const char *text;
        int tenths;
        bool given;
    } cases[] = {{"volume=0", 0, true},     {"volume=100", 10, true},  {"volume=44", 4, true},
                 {"volume=45", 5, true},    {"volume=101", 10, false}, {"volume=-5", 10, false},
                 {"volume=abc", 10, false}, {"volume=", 10, false},    {"volume=1000", 10, false},
                 {"volume=5%", 10, false}};
    for (const auto &c : cases) {
        Settings x;
        const SettingsGiven g = pm::app::parse_settings(c.text, x);
        PM_CHECK(g.volume == c.given && x.volume == c.tenths);
    }
    Settings y;
    PM_CHECK(!pm::app::parse_settings("mute=maybe", y).mute && !y.mute);
}

PM_TEST(the_output_filter_is_kept_as_off_soft_or_warm) {
    for (int mode = 0; mode < 3; ++mode) {
        Settings s;
        s.filter = mode;
        const std::string text = pm::app::format_settings(s);
        Settings back;
        back.filter = (mode + 1) % 3;
        PM_CHECK(pm::app::parse_settings(text, back).filter && back.filter == mode);
    }
    Settings x;
    PM_CHECK(!pm::app::parse_settings("output_filter=loud", x).filter && x.filter == 1);
    PM_CHECK(pm::app::parse_settings(" Output_Filter = WARM ", x).filter && x.filter == 2);
}

PM_TEST(a_file_is_read_whole_whatever_its_length_and_a_huge_one_only_so_far) {
    const std::string path = std::filesystem::temp_directory_path().string() + "/pm_test_settings_sizes.ini";
    for (const std::size_t size : {std::size_t{1}, std::size_t{1023}, std::size_t{1024}, std::size_t{1025},
                                   std::size_t{2049}, std::size_t{65536}}) {
        {
            std::FILE *f = std::fopen(path.c_str(), "wb");
            PM_CHECK(f != nullptr);
            if (f == nullptr) {
                return;
            }
            const std::string body(size, 'a');
            std::fwrite(body.data(), 1, body.size(), f);
            std::fclose(f);
        }
        std::string text;
        PM_CHECK(pm::app::read_settings_text(path, text) && text.size() == size);
    }
    {
        std::FILE *f = std::fopen(path.c_str(), "wb");
        const std::string body(300000, 'a');
        std::fwrite(body.data(), 1, body.size(), f);
        std::fclose(f);
        std::string text;
        PM_CHECK(pm::app::read_settings_text(path, text) && text.size() >= 65536 && text.size() < 70000);
    }
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
}

PM_TEST(the_crt_shader_is_kept_as_off_aperture_zfast_or_guest) {
    Settings d;
    PM_CHECK(d.crt == 0); // the default: off
    for (int mode = 0; mode < 4; ++mode) {
        Settings s;
        s.crt = mode;
        const std::string text = pm::app::format_settings(s);
        Settings back;
        back.crt = (mode + 1) % 4;
        PM_CHECK(pm::app::parse_settings(text, back).crt && back.crt == mode);
    }
    Settings x;
    PM_CHECK(!pm::app::parse_settings("crt_shader=neon", x).crt && x.crt == 0);
    PM_CHECK(pm::app::parse_settings(" CRT_Shader = Guest ", x).crt && x.crt == 3);
    PM_CHECK(!pm::app::parse_settings("", x).crt); // a file without the line gives nothing
}

PM_TEST(the_vibration_is_kept_as_off_light_or_heavy) {
    pm::app::Settings s;
    PM_CHECK(s.vibration == 2);
    for (int level = 0; level < 3; ++level) {
        s.vibration = level;
        pm::app::Settings back;
        back.vibration = (level + 1) % 3;
        PM_CHECK(pm::app::parse_settings(pm::app::format_settings(s), back).vibration && back.vibration == level);
    }
    pm::app::Settings x;
    PM_CHECK(!pm::app::parse_settings("vibration=strong", x).vibration && x.vibration == 2);
    PM_CHECK(pm::app::parse_settings(" Vibration = LIGHT ", x).vibration && x.vibration == 1);
}

PM_TEST(the_light_bar_is_kept_as_off_or_on) {
    pm::app::Settings s;
    PM_CHECK(s.light_bar == 2);
    for (int level = 0; level <= 2; level += 2) { // off, on
        s.light_bar = level;
        pm::app::Settings back;
        back.light_bar = 2 - level;
        PM_CHECK(pm::app::parse_settings(pm::app::format_settings(s), back).light_bar && back.light_bar == level);
    }
    PM_CHECK(pm::app::format_settings(s).find("light_bar=on") != std::string::npos);
    pm::app::Settings old; // the words of earlier versions mean on
    old.light_bar = 0;
    PM_CHECK(pm::app::parse_settings("light_bar=light", old).light_bar && old.light_bar == 2);
    old.light_bar = 0;
    PM_CHECK(pm::app::parse_settings("light_bar=heavy", old).light_bar && old.light_bar == 2);
    pm::app::Settings x;
    PM_CHECK(!pm::app::parse_settings("light_bar=red", x).light_bar && x.light_bar == 2);
}

PM_TEST(the_chosen_keys_are_written_and_read_back_as_words) {
    pm::app::Settings s;
    PM_CHECK(pm::app::format_settings(s).find("key_") == std::string::npos); // nothing chosen, nothing written
    s.key_text[0][0] = "up";
    s.key_text[0][1] = "none";
    s.key_text[7][1] = "keypad *";
    const std::string text = pm::app::format_settings(s);
    PM_CHECK(text.find("key_up=up\n") != std::string::npos && text.find("key_up2=none\n") != std::string::npos &&
             text.find("key_players2=keypad *\n") != std::string::npos);
    pm::app::Settings back;
    pm::app::parse_settings(text, back);
    PM_CHECK(back.key_text == s.key_text);
    pm::app::Settings odd;
    pm::app::parse_settings("KEY_Fire = Z \nkey_nonsense=q\nkey_start=\n", odd);
    PM_CHECK(odd.key_text[4][0].empty() && odd.key_text[4][1].empty()); // "fire" is not an action here; an empty word is not given
}

PM_TEST(pause_on_focus_loss_is_kept_and_on_by_default) {
    pm::app::Settings s;
    PM_CHECK(s.pause_on_focus_loss);
    s.pause_on_focus_loss = false;
    pm::app::Settings back;
    PM_CHECK(pm::app::parse_settings(pm::app::format_settings(s), back).pause_on_focus_loss && !back.pause_on_focus_loss);
    pm::app::Settings x;
    PM_CHECK(!pm::app::parse_settings("pause_on_focus_loss=maybe", x).pause_on_focus_loss && x.pause_on_focus_loss);
}

PM_TEST(the_window_place_is_kept_only_when_complete_and_used_only_when_reachable) {
    pm::app::Settings s;
    PM_CHECK(!s.window_known && pm::app::format_settings(s).find("window_") == std::string::npos);
    s.window_known = true;
    s.window_x = -1200;
    s.window_y = 50;
    s.window_w = 960;
    s.window_h = 720;
    pm::app::Settings back;
    pm::app::parse_settings(pm::app::format_settings(s), back);
    PM_CHECK(back.window_known && back.window_x == -1200 && back.window_y == 50 && back.window_w == 960 &&
             back.window_h == 720);
    pm::app::Settings part;
    pm::app::parse_settings("window_x=1\nwindow_y=2\nwindow_w=900\n", part);
    PM_CHECK(!part.window_known);
    pm::app::Settings bad;
    pm::app::parse_settings("window_x=1\nwindow_y=2\nwindow_w=10\nwindow_h=abc\n", bad);
    PM_CHECK(!bad.window_known);
    PM_CHECK(pm::app::window_reachable(back, -1920, 0, 1920, 1080)); // on a second screen to the left
    PM_CHECK(!pm::app::window_reachable(back, 0, 0, 1920, 1080));    // that screen is gone
    back.window_x = 100;
    back.window_y = 0; // the title bar would be above the screen
    PM_CHECK(!pm::app::window_reachable(back, 0, 0, 1920, 1080));
}
