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
    PM_CHECK(defaults.borderless && defaults.unlocked);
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
