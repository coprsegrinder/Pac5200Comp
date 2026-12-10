// The pause menu (Step 58): the order of the items, what each command does, the default display mode and the pictures
// of the pages.
#include <cstdint>
#include <vector>

#include "../src/port/app/menu.hpp"
#include "pm_test.hpp"

using pm::app::Command;
using pm::app::Menu;

namespace {

unsigned lit(const Menu &menu) { // pixels of a page that differ from the picture behind it, dimmed
    std::vector<std::uint32_t> pixels(336 * 240, 0x808080);
    menu.draw({pixels.data(), 336, 240});
    unsigned n = 0;
    for (std::uint32_t p : pixels) {
        n += p != 0x2A2A2A ? 1u : 0u;
    }
    return n;
}

std::vector<std::uint32_t> picture(const Menu &menu) {
    std::vector<std::uint32_t> pixels(336 * 240, 0x808080);
    menu.draw({pixels.data(), 336, 240});
    return pixels;
}

} // namespace

PM_TEST(the_menu_opens_on_resume_and_borderless_fullscreen_is_the_default) {
    Menu menu;
    PM_CHECK(!menu.is_open());
    PM_CHECK(menu.borderless());
    menu.open();
    PM_CHECK(menu.is_open() && menu.page() == Menu::Page::kMain && menu.selected() == 0);
}

PM_TEST(escape_resumes_and_the_items_resume_graphics_help_exit_do_what_they_say) {
    Menu menu;
    menu.open();
    PM_CHECK(menu.handle(Command::kBack).resume && !menu.is_open());
    menu.open();
    PM_CHECK(menu.handle(Command::kSelect).resume && !menu.is_open()); // Resume
    menu.open();
    menu.handle(Command::kDown);
    menu.handle(Command::kSelect); // New Game asks first, on NO
    PM_CHECK(menu.page() == Menu::Page::kConfirm && menu.selected() == 0);
    menu.handle(Command::kBack);
    PM_CHECK(menu.page() == Menu::Page::kMain && menu.selected() == 1);
    menu.handle(Command::kDown);
    menu.handle(Command::kSelect); // Graphics Options
    PM_CHECK(menu.page() == Menu::Page::kGraphics && menu.selected() == 0);
    menu.handle(Command::kBack);
    PM_CHECK(menu.page() == Menu::Page::kMain && menu.selected() == 2);
    menu.handle(Command::kDown);
    menu.handle(Command::kSelect); // Sound
    PM_CHECK(menu.page() == Menu::Page::kSound && menu.selected() == 0);
    menu.handle(Command::kBack);
    PM_CHECK(menu.page() == Menu::Page::kMain && menu.selected() == 3);
    menu.handle(Command::kDown);
    menu.handle(Command::kSelect); // Controls
    PM_CHECK(menu.page() == Menu::Page::kControls);
    menu.handle(Command::kBack);
    PM_CHECK(menu.page() == Menu::Page::kMain && menu.selected() == 4);
    menu.handle(Command::kDown);
    menu.handle(Command::kSelect); // Achievements
    PM_CHECK(menu.page() == Menu::Page::kAchievementList);
    menu.handle(Command::kBack);
    PM_CHECK(menu.page() == Menu::Page::kMain && menu.selected() == 5);
    menu.handle(Command::kDown);
    menu.handle(Command::kSelect); // Statistics (G9)
    PM_CHECK(menu.page() == Menu::Page::kStatistics);
    menu.handle(Command::kBack);
    PM_CHECK(menu.page() == Menu::Page::kMain && menu.selected() == 6);
    menu.handle(Command::kDown);
    menu.handle(Command::kSelect); // Help
    PM_CHECK(menu.page() == Menu::Page::kTips);
    menu.handle(Command::kRight); // nothing to turn to: Help is one page
    PM_CHECK(menu.page() == Menu::Page::kTips);
    menu.handle(Command::kBack);
    PM_CHECK(menu.page() == Menu::Page::kMain && menu.selected() == 7);
    menu.handle(Command::kDown); // Restore Defaults
    PM_CHECK(menu.selected() == 8);
    menu.handle(Command::kDown);
    PM_CHECK(menu.selected() == 9);
    PM_CHECK(!menu.handle(Command::kSelect).exit); // Exit Game asks first
    PM_CHECK(menu.page() == Menu::Page::kConfirm && menu.selected() == 0 && menu.is_open());
    PM_CHECK(!menu.handle(Command::kSelect).exit && menu.page() == Menu::Page::kMain && menu.selected() == 9); // NO
    menu.handle(Command::kSelect);
    PM_CHECK(!menu.handle(Command::kBack).exit && menu.page() == Menu::Page::kMain && menu.selected() == 9); // Esc: back
    menu.handle(Command::kSelect);
    menu.handle(Command::kDown);
    PM_CHECK(menu.selected() == 1);
    menu.handle(Command::kUp);
    PM_CHECK(menu.selected() == 0);
    menu.handle(Command::kRight);
    PM_CHECK(menu.selected() == 1 && menu.handle(Command::kSelect).exit); // YES
}

PM_TEST(new_game_asks_first_and_yes_asks_the_program_to_start_over) {
    Menu menu;
    menu.open();
    menu.handle(Command::kDown);
    PM_CHECK(menu.selected() == 1);
    const pm::app::Outcome asked = menu.handle(Command::kSelect);
    PM_CHECK(!asked.new_game && !asked.resume && menu.page() == Menu::Page::kConfirm && menu.selected() == 0);
    const pm::app::Outcome no = menu.handle(Command::kSelect);
    PM_CHECK(!no.new_game && !no.resume && menu.is_open() && menu.page() == Menu::Page::kMain && menu.selected() == 1);
    menu.handle(Command::kSelect);
    menu.handle(Command::kDown); // YES
    const pm::app::Outcome yes = menu.handle(Command::kSelect);
    PM_CHECK(yes.new_game && yes.resume && !yes.exit && !menu.is_open());
    menu.open();
    menu.handle(Command::kDown);
    menu.handle(Command::kSelect);
    menu.show(Menu::Page::kConfirm);
    PM_CHECK(lit(menu) > 2000);
}

PM_TEST(restore_defaults_asks_then_puts_every_setting_back_and_keeps_what_the_program_told) {
    Menu menu;
    menu.set_volume(3);
    menu.set_mute(true);
    menu.set_crt(2);
    menu.set_filter(0);
    menu.set_vibration(0);
    menu.set_light_bar(0);
    menu.set_focus_pause(false);
    menu.set_borderless(false);
    menu.set_unlocked(false);
    menu.set_pads(2, 0, true, true);
    menu.set_crt_available(true);
    menu.open();
    menu.handle(Command::kUp);
    menu.handle(Command::kUp);
    PM_CHECK(menu.selected() == 8);
    PM_CHECK(!menu.handle(Command::kSelect).display_changed && menu.page() == Menu::Page::kConfirm);
    PM_CHECK(menu.volume() == 3 && menu.mute()); // nothing yet
    PM_CHECK(!menu.handle(Command::kSelect).display_changed && menu.page() == Menu::Page::kMain); // NO
    PM_CHECK(menu.volume() == 3 && menu.selected() == 8);
    menu.handle(Command::kSelect);
    menu.handle(Command::kDown); // YES
    const pm::app::Outcome out = menu.handle(Command::kSelect);
    PM_CHECK(out.display_changed && !out.exit && !out.resume && menu.is_open());
    PM_CHECK(menu.page() == Menu::Page::kMain && menu.selected() == 8);
    PM_CHECK(menu.volume() == 10 && !menu.mute() && menu.crt() == 0 && menu.filter() == 1 && menu.vibration() == 2);
    PM_CHECK(menu.light_bar() == 2 && menu.focus_pause() && menu.borderless() && menu.unlocked());
    PM_CHECK(menu.crt_available()); // what the program told the menu is kept
    menu.show(Menu::Page::kConfirm);
    PM_CHECK(lit(menu) > 2000);
}

PM_TEST(the_menu_wraps_around_at_both_ends) {
    Menu menu;
    menu.open();
    menu.handle(Command::kUp);
    PM_CHECK(menu.selected() == 9);
    menu.handle(Command::kDown);
    PM_CHECK(menu.selected() == 0);
}

PM_TEST(the_first_graphics_option_switches_between_borderless_fullscreen_and_windowed) {
    Menu menu;
    menu.open();
    menu.handle(Command::kDown);
    menu.handle(Command::kDown);
    menu.handle(Command::kSelect);
    PM_CHECK(menu.selected() == 0 && menu.unlocked()); // the frame rate is the first row (the default: unlocked)
    PM_CHECK(!menu.handle(Command::kSelect).display_changed && !menu.unlocked());
    menu.handle(Command::kLeft);
    PM_CHECK(menu.unlocked());
    menu.handle(Command::kRight);
    PM_CHECK(!menu.unlocked());
    menu.handle(Command::kRight);
    PM_CHECK(menu.unlocked());
    menu.handle(Command::kDown); // the frame counter, the second row
    PM_CHECK(!menu.frame_counter());
    PM_CHECK(!menu.handle(Command::kSelect).display_changed && menu.frame_counter());
    menu.handle(Command::kLeft);
    PM_CHECK(!menu.frame_counter());
    menu.handle(Command::kRight);
    PM_CHECK(menu.frame_counter());
    menu.handle(Command::kDown); // the display mode
    PM_CHECK(menu.borderless());
    pm::app::Outcome out = menu.handle(Command::kSelect);
    PM_CHECK(out.display_changed && !menu.borderless());
    out = menu.handle(Command::kRight);
    PM_CHECK(out.display_changed && menu.borderless());
    out = menu.handle(Command::kLeft);
    PM_CHECK(out.display_changed && !menu.borderless());
    menu.handle(Command::kDown); // the resolution (P2)
    PM_CHECK(menu.resolution() == -1);
    out = menu.handle(Command::kRight);
    PM_CHECK(out.resolution_changed && menu.resolution() == 0 && !menu.borderless());
    out = menu.handle(Command::kLeft);
    PM_CHECK(out.resolution_changed && menu.resolution() == pm::app::kResolutionCount - 1);
    menu.handle(Command::kSelect);
    PM_CHECK(menu.resolution() == 0);
    menu.handle(Command::kDown); // Scaling (P3)
    PM_CHECK(!menu.sharp());
    menu.handle(Command::kRight);
    PM_CHECK(menu.sharp());
    menu.handle(Command::kSelect);
    PM_CHECK(!menu.sharp());
    menu.handle(Command::kDown); // the CRT shader
    PM_CHECK(menu.crt() == 0);   // the default: off
    menu.handle(Command::kSelect);
    PM_CHECK(menu.crt() == 1);
    menu.handle(Command::kRight);
    menu.handle(Command::kRight);
    PM_CHECK(menu.crt() == 3); // aperture, zfast, guest
    menu.handle(Command::kRight);
    PM_CHECK(menu.crt() == 0); // and round
    menu.handle(Command::kLeft);
    PM_CHECK(menu.crt() == 3);
    menu.handle(Command::kDown); // pause when the window is left
    menu.handle(Command::kDown); // Back
    PM_CHECK(!menu.handle(Command::kSelect).display_changed && menu.page() == Menu::Page::kMain);
    menu.handle(Command::kSelect); // Graphics Options again: the settings stay
    PM_CHECK(menu.unlocked() && menu.frame_counter() && menu.borderless() == false && menu.crt() == 3);
}

PM_TEST(the_crt_shader_cannot_be_chosen_without_opengl) {
    Menu menu;
    menu.set_crt_available(false);
    menu.open();
    menu.handle(Command::kDown);
    menu.handle(Command::kSelect);
    menu.handle(Command::kDown);
    menu.handle(Command::kDown);
    menu.handle(Command::kDown); // the CRT shader (under Scaling)
    menu.handle(Command::kSelect);
    menu.handle(Command::kRight);
    PM_CHECK(menu.crt() == 0);
    menu.set_crt(9); // out of range: the last
    PM_CHECK(menu.crt() == 3);
    menu.set_crt(-1);
    PM_CHECK(menu.crt() == 0);
}

PM_TEST(commands_do_nothing_while_the_menu_is_closed_and_every_page_draws) {
    Menu menu;
    PM_CHECK(!menu.handle(Command::kSelect).exit && !menu.is_open());
    {
        std::vector<std::uint32_t> pixels(336 * 240, 0x808080);
        menu.draw({pixels.data(), 336, 240});
        PM_CHECK(pixels[0] == 0x808080 &&
                 pixels[336 * 120 + 168] == 0x808080); // a closed menu leaves the picture alone
    }
    for (Menu::Page page : {Menu::Page::kMain, Menu::Page::kGraphics, Menu::Page::kSound, Menu::Page::kControls,
                            Menu::Page::kTips, Menu::Page::kAchievementList, Menu::Page::kConfirm}) {
        menu.show(page);
        PM_CHECK(lit(menu) > 2000);
    }
}

PM_TEST(text_is_wrapped_at_word_boundaries) {
    const std::vector<std::string> lines = pm::app::wrap("ONE TWO THREE FOUR", 11);
    PM_CHECK(lines.size() == 2 && lines[0] == "ONE TWO" && lines[1] == "THREE FOUR");
    PM_CHECK(pm::app::font::find('a') == pm::app::font::find('A') && pm::app::font::find('A') != nullptr);
}

int main() { return pmt::run_all(); }

PM_TEST(the_sound_page_changes_the_volume_in_tenths_and_the_mute) {
    Menu menu;
    PM_CHECK(menu.volume() == 10 && !menu.mute()); // the defaults: 100 %, not muted
    menu.open();
    menu.handle(Command::kDown);
    menu.handle(Command::kDown);
    menu.handle(Command::kDown);
    menu.handle(Command::kSelect); // Sound
    PM_CHECK(menu.page() == Menu::Page::kSound);
    menu.handle(Command::kRight); // already at the top: stays
    PM_CHECK(menu.volume() == 10);
    menu.handle(Command::kLeft);
    menu.handle(Command::kLeft);
    PM_CHECK(menu.volume() == 8);
    menu.handle(Command::kSelect); // Enter does nothing on the volume
    PM_CHECK(menu.volume() == 8);
    for (int i = 0; i < 20; ++i) {
        menu.handle(Command::kLeft);
    }
    PM_CHECK(menu.volume() == 0); // stops at the bottom
    menu.handle(Command::kRight);
    PM_CHECK(menu.volume() == 1);
    menu.handle(Command::kDown); // Mute
    PM_CHECK(!menu.mute());
    menu.handle(Command::kSelect);
    PM_CHECK(menu.mute());
    menu.handle(Command::kLeft);
    PM_CHECK(!menu.mute());
    menu.handle(Command::kRight);
    PM_CHECK(menu.mute() && menu.volume() == 1);
    menu.handle(Command::kDown);  // Output Filter
    PM_CHECK(menu.filter() == 1); // soft: the default
    menu.handle(Command::kRight);
    PM_CHECK(menu.filter() == 2); // warm
    menu.handle(Command::kRight);
    PM_CHECK(menu.filter() == 0); // round: off
    menu.handle(Command::kLeft);
    PM_CHECK(menu.filter() == 2); // and back round
    menu.handle(Command::kSelect);
    PM_CHECK(menu.filter() == 0);
    menu.handle(Command::kSelect);
    PM_CHECK(menu.filter() == 1);
    menu.handle(Command::kDown); // Back
    PM_CHECK(!menu.handle(Command::kSelect).exit && menu.page() == Menu::Page::kMain && menu.selected() == 3);
    menu.handle(Command::kSelect); // the settings stay
    PM_CHECK(menu.volume() == 1 && menu.mute() && menu.filter() == 1);
}

PM_TEST(the_controls_page_starts_with_the_device_in_use_and_the_others_are_a_press_away) {
    using pm::app::Device;
    Menu menu;
    PM_CHECK(menu.device() == Device::kKeyboard); // the default
    menu.set_device(Device::kDualShock4);
    menu.open();
    for (int i = 0; i < 4; ++i) {
        menu.handle(Command::kDown);
    }
    menu.handle(Command::kSelect); // Controls
    PM_CHECK(menu.page() == Menu::Page::kControls && menu.view() == Device::kDualShock4);
    menu.handle(Command::kRight);
    PM_CHECK(menu.view() == Device::kDualSense);
    menu.handle(Command::kRight); // round: the keyboard
    PM_CHECK(menu.view() == Device::kKeyboard);
    menu.handle(Command::kRight);
    PM_CHECK(menu.view() == Device::kXbox);
    menu.handle(Command::kLeft);
    menu.handle(Command::kLeft); // round the other way: the last
    PM_CHECK(menu.view() == Device::kDualSense);
    PM_CHECK(menu.device() == Device::kDualShock4); // looking does not change the device in use
    menu.handle(Command::kUp);                      // up and down move between the rows, not between the devices
    menu.handle(Command::kDown);
    PM_CHECK(menu.page() == Menu::Page::kControls && menu.view() == Device::kDualSense && menu.selected() == 0);
    menu.handle(Command::kBack);
    PM_CHECK(menu.page() == Menu::Page::kMain && menu.selected() == 4);
    menu.set_device(Device::kOtherPad); // a pad of another make: shown with the Xbox layout, as GAMEPAD
    menu.handle(Command::kSelect);
    PM_CHECK(menu.view() == Device::kOtherPad);
    menu.handle(Command::kRight);
    PM_CHECK(menu.view() == Device::kDualShock4); // the next after the Xbox layout
}

PM_TEST(a_closed_menu_is_not_moved_by_any_command) {
    for (Command c :
         {Command::kUp, Command::kDown, Command::kLeft, Command::kRight, Command::kSelect, Command::kBack}) {
        Menu menu;
        const pm::app::Outcome out = menu.handle(c);
        PM_CHECK(!out.exit && !out.display_changed && !out.swap_pads);
        PM_CHECK(!menu.is_open() && menu.page() == Menu::Page::kMain && menu.selected() == 0);
        menu.open();
        PM_CHECK(menu.selected() == 0 && menu.page() == Menu::Page::kMain);
    }
}

PM_TEST(the_four_devices_draw_four_different_pages) {
    using pm::app::Device;
    Menu menu;
    std::vector<std::vector<std::uint32_t>> pictures;
    for (Device d : {Device::kKeyboard, Device::kXbox, Device::kDualShock4, Device::kDualSense}) {
        menu.set_device(d);
        menu.show(Menu::Page::kControls);
        pictures.emplace_back(336 * 240, 0x808080);
        menu.draw({pictures.back().data(), 336, 240});
    }
    for (std::size_t a = 0; a < pictures.size(); ++a) {
        for (std::size_t b = a + 1; b < pictures.size(); ++b) {
            PM_CHECK(pictures[a] != pictures[b]);
        }
    }
}

PM_TEST(the_controls_page_swaps_the_pads_only_when_there_are_two) {
    Menu menu;
    menu.show(Menu::Page::kControls);
    menu.set_pads(1, 0);
    menu.handle(Command::kDown); // one pad, the keyboard shown: only the Change bindings row to choose
    PM_CHECK(menu.selected() == 1);
    menu.handle(Command::kUp);
    PM_CHECK(menu.selected() == 0);
    PM_CHECK(!menu.handle(Command::kBack).swap_pads && menu.page() == Menu::Page::kMain);
    menu.show(Menu::Page::kControls);
    menu.set_pads(2, 0);
    const std::vector<std::uint32_t> plain = picture(menu);
    PM_CHECK(!menu.handle(Command::kBack).swap_pads && menu.page() == Menu::Page::kMain);
    menu.show(Menu::Page::kControls);
    menu.handle(Command::kUp); // the Back row
    menu.handle(Command::kUp);
    PM_CHECK(menu.selected() == 4 && picture(menu) != plain);
    PM_CHECK(menu.handle(Command::kSelect).swap_pads && menu.page() == Menu::Page::kControls); // stays on the page
    menu.set_pads(1, 0);                                                                       // a pad is unplugged
    PM_CHECK(menu.selected() == 0 && !menu.handle(Command::kSelect).swap_pads);
}

PM_TEST(the_vibration_setting_is_on_the_controls_page_when_a_pad_can_rumble) {
    Menu menu;
    PM_CHECK(menu.vibration() == 2); // heavy
    menu.show(Menu::Page::kControls);
    menu.set_pads(1, 0, false);
    menu.handle(Command::kDown);
    PM_CHECK(menu.selected() == 1); // the Change bindings row, then Back
    menu.handle(Command::kDown);
    PM_CHECK(menu.selected() == 5);
    menu.handle(Command::kDown);
    PM_CHECK(menu.selected() == 0);
    const std::vector<std::uint32_t> without = picture(menu);
    menu.set_pads(1, 0, true);
    PM_CHECK(picture(menu) != without);
    menu.handle(Command::kDown);
    menu.handle(Command::kDown);
    PM_CHECK(menu.selected() == 2);
    const pm::app::Device shown = menu.view();
    menu.handle(Command::kRight); // heavy -> off, and the page does not turn to another device
    PM_CHECK(menu.vibration() == 0 && menu.view() == shown);
    menu.handle(Command::kSelect);
    PM_CHECK(menu.vibration() == 1 && menu.page() == Menu::Page::kControls);
    menu.handle(Command::kLeft);
    menu.handle(Command::kLeft);
    PM_CHECK(menu.vibration() == 2);
    menu.set_pads(2, 0, true); // vibration and swap, round
    menu.handle(Command::kDown);
    PM_CHECK(menu.selected() == 4);
    menu.handle(Command::kDown);
    PM_CHECK(menu.selected() == 5);
    menu.handle(Command::kDown);
    PM_CHECK(menu.selected() == 0);
    menu.handle(Command::kUp);
    menu.handle(Command::kUp);
    menu.handle(Command::kUp);
    PM_CHECK(menu.selected() == 2);
    menu.set_pads(0, -1, false); // unplugged
    PM_CHECK(menu.selected() == 0 && menu.vibration() == 2);
    menu.handle(Command::kBack);
    PM_CHECK(menu.page() == Menu::Page::kMain);
}

PM_TEST(the_change_keys_page_binds_two_keys_for_each_action) {
    using pm::app::KeyAction;
    using pm::app::KeyTable;
    namespace kc = pm::app::kc;
    Menu menu;
    PM_CHECK(menu.keys() == pm::app::default_keys());
    menu.show(Menu::Page::kControls);
    menu.handle(Command::kDown); // the Change bindings row (the keyboard is shown)
    PM_CHECK(menu.selected() == 1);
    PM_CHECK(menu.handle(Command::kSelect).keys_changed == false && menu.page() == Menu::Page::kKeys && menu.selected() == 0);
    PM_CHECK(menu.key_slot() == 0 && !menu.capturing());
    menu.handle(Command::kRight);
    PM_CHECK(menu.key_slot() == 1);
    menu.handle(Command::kSelect);
    PM_CHECK(menu.capturing());
    PM_CHECK(!menu.capture_key(kc::kEscape).keys_changed && !menu.capturing() && menu.keys() == pm::app::default_keys()); // Esc cancels
    menu.handle(Command::kSelect);
    const KeyTable before = menu.keys();
    PM_CHECK(!menu.capture_key(kc::kF11).keys_changed && menu.capturing() && !menu.note().empty() && menu.keys() == before); // refused
    PM_CHECK(menu.capture_key('i').keys_changed && !menu.capturing() && menu.keys()[0][1] == 'i');
    menu.handle(Command::kDown);
    menu.handle(Command::kSelect);
    PM_CHECK(menu.capture_key('i').keys_changed && menu.keys()[1][1] == 'i' && menu.keys()[0][1] == 's'); // changes places
    menu.handle(Command::kSelect);
    menu.handle(Command::kUp); // a command while waiting cancels
    PM_CHECK(!menu.capturing() && menu.selected() == 1);
    menu.handle(Command::kSelect);
    PM_CHECK(menu.capture_key(kc::kDelete).keys_changed && menu.keys()[1][1] == 0); // Delete empties the place
    // reset
    for (int i = 0; i < 8; ++i) {
        menu.handle(Command::kDown);
    }
    PM_CHECK(menu.selected() == 9);
    PM_CHECK(menu.handle(Command::kSelect).keys_changed && menu.keys() == pm::app::default_keys());
    menu.handle(Command::kDown);
    menu.handle(Command::kSelect); // back
    PM_CHECK(menu.page() == Menu::Page::kControls && menu.selected() == 1);
    menu.show(Menu::Page::kKeys);
    menu.handle(Command::kBack);
    PM_CHECK(menu.page() == Menu::Page::kControls);
    // Restore Defaults leaves the keys alone
    menu.show(Menu::Page::kKeys);
    menu.handle(Command::kSelect);
    menu.capture_key('x');
    const KeyTable mine = menu.keys();
    menu.show(Menu::Page::kMain);
    for (int i = 0; i < 6; ++i) {
        menu.handle(Command::kDown);
    }
    menu.handle(Command::kSelect);
    menu.handle(Command::kDown);
    menu.handle(Command::kSelect);
    PM_CHECK(menu.keys() == mine);
    // both pages draw, and the keys page differs from the controls page
    std::vector<std::uint32_t> a(336 * 240, 0x808080), b(336 * 240, 0x808080);
    menu.show(Menu::Page::kKeys);
    menu.draw({a.data(), 336, 240});
    menu.show(Menu::Page::kControls);
    menu.draw({b.data(), 336, 240});
    PM_CHECK(a != b);
}

PM_TEST(the_light_bar_setting_is_on_the_controls_page_when_a_pad_has_a_light) {
    Menu menu;
    PM_CHECK(menu.light_bar() == 2);
    menu.show(Menu::Page::kControls);
    menu.set_pads(1, 0, true, false);
    menu.handle(Command::kDown);
    menu.handle(Command::kDown);
    PM_CHECK(menu.selected() == 2); // the vibration row to choose
    const std::vector<std::uint32_t> without = picture(menu);
    menu.set_pads(1, 0, true, true);
    PM_CHECK(picture(menu) != without);
    menu.handle(Command::kDown);
    PM_CHECK(menu.selected() == 3);
    menu.handle(Command::kRight); // on -> off
    PM_CHECK(menu.light_bar() == 0 && menu.vibration() == 2);
    menu.handle(Command::kSelect);
    PM_CHECK(menu.light_bar() == 2);
    menu.handle(Command::kLeft);
    PM_CHECK(menu.light_bar() == 0 && menu.page() == Menu::Page::kControls);
    menu.set_pads(1, 0, true, false); // unplugged: an Xbox pad is left
    PM_CHECK(menu.selected() == 0 && menu.light_bar() == 0);
}

namespace {

// The Achievements page, opened from the main menu, with the cursor moved down to entry `at`.
Menu at_achievement(const pm::app::AchievementProgress &progress, int at) {
    Menu menu;
    menu.set_achievements(progress);
    menu.show(Menu::Page::kAchievementList);
    for (int i = 0; i < at; ++i) {
        menu.handle(Command::kDown);
    }
    return menu;
}

} // namespace

PM_TEST(the_achievements_cursor_goes_round_and_by_pages) {
    Menu menu = at_achievement({}, 0);
    menu.handle(Command::kUp);
    PM_CHECK(menu.selected() == 26);
    menu.handle(Command::kDown);
    PM_CHECK(menu.selected() == 0);
    menu.handle(Command::kRight);
    PM_CHECK(menu.selected() == 8);
    menu.handle(Command::kRight);
    menu.handle(Command::kRight);
    PM_CHECK(menu.selected() == 24);
    menu.handle(Command::kRight); // round to the first page
    PM_CHECK(menu.selected() == 0);
    menu.handle(Command::kLeft); // and back to the last
    PM_CHECK(menu.selected() == 24);
    menu = at_achievement({}, 7);
    menu.handle(Command::kLeft); // the last page has three entries: the last of them
    PM_CHECK(menu.selected() == 26);
    PM_CHECK(!menu.handle(Command::kSelect).exit && menu.page() == Menu::Page::kMain && menu.selected() == 5);
}

PM_TEST(the_achievements_page_shows_what_is_earned_and_how_far) {
    using pm::app::AchievementProgress;
    const auto shows = [](const AchievementProgress &a, const AchievementProgress &b, int at) {
        return picture(at_achievement(a, at)) != picture(at_achievement(b, at));
    };
    const AchievementProgress none;
    AchievementProgress one;
    one.unlocked = 1;
    PM_CHECK(shows(none, one, 0));
    AchievementProgress dated = one;
    dated.when[0] = 1699963200; // 2023-11-14, noon UTC
    PM_CHECK(shows(one, dated, 0));
    PM_CHECK(pm::app::day_of(1699963200) == "2023-11-14");
    AchievementProgress dots;
    dots.dots = 500;
    PM_CHECK(shows(none, dots, 20)); // Dot Collector
    AchievementProgress more = dots;
    more.dots = 2000000;
    AchievementProgress full = dots;
    full.dots = 1000000;
    PM_CHECK(!shows(more, full, 20)); // no further than its target
    AchievementProgress ghosts, games;
    ghosts.ghosts = 40;
    games.games = 4;
    PM_CHECK(shows(none, ghosts, 22) && shows(none, games, 23));
    // a hidden achievement earned is told
    AchievementProgress hidden;
    hidden.unlocked = 1u << static_cast<unsigned>(pm::app::Achievement::kQuickDraw);
    PM_CHECK(shows(none, hidden, 26));
    Menu menu = at_achievement(none, 0);
    const std::vector<std::uint32_t> saved = picture(menu);
    menu.set_achievements_unsaved(true);
    PM_CHECK(picture(menu) != saved);
}

PM_TEST(a_hidden_achievement_is_told_only_once_earned) {
    const std::size_t hidden = static_cast<std::size_t>(pm::app::Achievement::kQuickDraw);
    Menu menu;
    PM_CHECK(menu.shown_name(hidden) == "???" && menu.shown_description(hidden) == "HIDDEN ACHIEVEMENT");
    PM_CHECK(menu.shown_name(0) == pm::app::kAchievements[0].name); // the others are told from the start
    PM_CHECK(menu.shown_description(0) == pm::app::kAchievements[0].desc);
    pm::app::AchievementProgress progress;
    progress.unlocked = 1u << static_cast<unsigned>(hidden);
    menu.set_achievements(progress);
    PM_CHECK(menu.shown_name(hidden) == pm::app::kAchievements[hidden].name);
    PM_CHECK(menu.shown_description(hidden) == pm::app::kAchievements[hidden].desc);
}

PM_TEST(pause_when_the_window_is_left_is_on_the_graphics_page_and_on_by_default) {
    Menu menu;
    PM_CHECK(menu.focus_pause());
    menu.show(Menu::Page::kGraphics);
    menu.handle(Command::kUp); // Back
    menu.handle(Command::kUp);
    PM_CHECK(menu.selected() == 6);
    menu.handle(Command::kSelect);
    PM_CHECK(!menu.focus_pause() && menu.page() == Menu::Page::kGraphics);
    menu.handle(Command::kLeft);
    PM_CHECK(menu.focus_pause());
    menu.handle(Command::kDown);
    menu.handle(Command::kSelect);
    PM_CHECK(menu.page() == Menu::Page::kMain && menu.selected() == 2);
}

// C7: the mouse. The rows are found where `draw` puts them (the main page's rows are 16 pixels apart from y 52; the other pages have their own),
// a click does what Enter does, a click on a value row is Left or Right by the half of the row.
PM_TEST(the_mouse_marks_the_row_under_the_pointer_and_a_click_does_what_enter_does) {
    constexpr int w = 320;
    Menu menu;
    PM_CHECK(menu.item_at(w, 160, 70) == -1); // closed: nothing
    menu.open();
    for (int i = 0; i < 10; ++i) {
        PM_CHECK(menu.item_at(w, 160, 44 + i * 15 + 6) == i);
    }
    PM_CHECK(menu.item_at(w, 160, 40) == -1 && menu.item_at(w, 160, 44 + 10 * 15) == -1 && menu.item_at(w, 5, 70) == -1);
    menu.pointer_move(w, 160, 44 + 3 * 15 + 4);
    PM_CHECK(menu.selected() == 3);
    menu.pointer_move(w, 160, 5); // nowhere: the mark stays
    PM_CHECK(menu.selected() == 3);
    PM_CHECK(menu.pointer_click(w, 160, 44 + 2 * 15 + 4).resume == false && menu.page() == Menu::Page::kGraphics && menu.selected() == 0);
    // a value row: the left half steps back, the right half on (Windowed and Borderless are the two choices, so either half flips it)
    const bool borderless = menu.borderless();
    PM_CHECK(menu.pointer_click(w, 200, 77).display_changed && menu.borderless() != borderless);
    PM_CHECK(menu.pointer_click(w, 100, 77).display_changed && menu.borderless() == borderless);
    // the pause switch (item 4) and Back (item 5, big letters)
    const bool pause = menu.focus_pause();
    menu.pointer_click(w, 100, 133);
    PM_CHECK(menu.focus_pause() != pause && menu.selected() == 6);
    // the Scaling row (item 4): a click flips Fill and Sharp
    PM_CHECK(!menu.sharp());
    menu.pointer_click(w, 100, 105);
    PM_CHECK(menu.sharp() && menu.selected() == 4);
    menu.pointer_click(w, 200, 105);
    PM_CHECK(!menu.sharp());
    // the Resolution row (P2, item 3): a click steps the list and asks for a window of that size
    {
        const pm::app::Outcome o = menu.pointer_click(w, 200, 91);
        PM_CHECK(o.resolution_changed && menu.resolution() == 0 && menu.selected() == 3);
        PM_CHECK(menu.pointer_click(w, 100, 91).resolution_changed && menu.resolution() == pm::app::kResolutionCount - 1);
        menu.pointer_click(w, 200, 91);
        menu.set_window_size(1920, 1080);
        PM_CHECK(menu.resolution() == 8);
        menu.set_window_size(1000, 700);
        PM_CHECK(menu.resolution() == -1);
    }
    // the frame rate and the frame counter are the first two rows
    const bool unlocked = menu.unlocked(), counter = menu.frame_counter();
    menu.pointer_click(w, 100, 49);
    PM_CHECK(menu.unlocked() != unlocked && menu.selected() == 0);
    menu.pointer_click(w, 100, 63);
    PM_CHECK(menu.frame_counter() != counter && menu.selected() == 1 && !menu.unlocked() == unlocked);
    menu.pointer_click(w, 160, 156);
    PM_CHECK(menu.page() == Menu::Page::kMain && menu.selected() == 2);
    // the sound page: the volume steps by the half
    menu.pointer_click(w, 160, 44 + 3 * 15 + 4);
    PM_CHECK(menu.page() == Menu::Page::kSound);
    const int volume = menu.volume();
    menu.pointer_click(w, 100, 62);
    PM_CHECK(menu.volume() == volume - 1);
    menu.pointer_click(w, 250, 62);
    PM_CHECK(menu.volume() == volume);
    menu.pointer_click(w, 160, 182); // Back
    PM_CHECK(menu.page() == Menu::Page::kMain && menu.selected() == 3);
    // Quit asks first, on NO; a click on YES quits
    menu.pointer_click(w, 160, 44 + 9 * 15 + 4);
    PM_CHECK(menu.page() == Menu::Page::kConfirm && menu.selected() == 0);
    PM_CHECK(menu.item_at(w, 160, 124) == 0 && menu.item_at(w, 160, 150) == 1 && menu.item_at(w, 160, 100) == -1);
    PM_CHECK(menu.pointer_click(w, 160, 150).exit);
}

PM_TEST(the_mouse_on_the_controls_and_keys_pages) {
    constexpr int w = 320;
    Menu menu;
    menu.open();
    menu.pointer_click(w, 160, 44 + 4 * 15 + 4);
    PM_CHECK(menu.page() == Menu::Page::kControls);
    PM_CHECK(menu.item_at(w, 160, 34) == 0 && menu.item_at(w, 160, 174) == 1); // the Device row; Change bindings (the keyboard is viewed)
    PM_CHECK(menu.item_at(w, 160, 184) == -1 && menu.item_at(w, 160, 194) == -1 && menu.item_at(w, 160, 204) == -1); // no pad: not offered
    PM_CHECK(menu.item_at(w, 160, 216) == 5 && menu.item_at(w, 160, 100) == -1); // Back; the list of bindings is not an item
    menu.pointer_click(w, 250, 34); // the right half of the Device row: the next device
    PM_CHECK(menu.item_at(w, 160, 174) == -1); // a pad's buttons are fixed: Change bindings is not offered
    menu.pointer_click(w, 80, 34);  // and back to the keyboard
    PM_CHECK(menu.item_at(w, 160, 174) == 1);
    menu.pointer_click(w, 160, 174);
    PM_CHECK(menu.page() == Menu::Page::kKeys && !menu.capturing());
    PM_CHECK(menu.item_at(w, 160, 52 + 12 * 2 + 3) == 2 && menu.item_at(w, 160, 168) == 9);
    menu.pointer_click(w, 230, 52 + 12 * 2 + 3); // the second place of the third action
    PM_CHECK(menu.capturing() && menu.selected() == 2 && menu.key_slot() == 1);
    menu.pointer_click(w, 160, 60); // any click cancels the wait
    PM_CHECK(!menu.capturing());
    menu.pointer_click(w, 160, 182); // Back
    PM_CHECK(menu.page() == Menu::Page::kControls && menu.selected() == 1);
    menu.pointer_click(w, 160, 216); // Back
    PM_CHECK(menu.page() == Menu::Page::kMain && menu.selected() == 4);
}
