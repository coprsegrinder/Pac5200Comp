// The Controls page (Step 64): the device names and layouts, what each device's rows say, and the icons the program
// draws (their sizes, that each puts pixels where it should and none outside its box).
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <vector>

#include "../src/port/app/controls.hpp"
#include "pm_test.hpp"

using namespace pm::app;
using namespace pm::app::controls;

namespace {

constexpr int kW = 120, kH = 30;
constexpr std::uint32_t kBack = 0x123456;

// The pixels a part changes on a canvas of one colour, and the box they lie in.
struct Drawn {
    int count = 0, min_x = kW, max_x = -1, min_y = kH, max_y = -1, width = 0;
};

Drawn draw(const Part &part) {
    std::vector<std::uint32_t> pixels(kW * kH, kBack);
    const Canvas canvas{pixels.data(), kW, kH};
    Drawn d;
    d.width = draw_part(canvas, 10, 8, part, 0xFFFFFF);
    for (int y = 0; y < kH; ++y) {
        for (int x = 0; x < kW; ++x) {
            if (pixels[static_cast<std::size_t>(y * kW + x)] != kBack) {
                ++d.count;
                d.min_x = std::min(d.min_x, x);
                d.max_x = std::max(d.max_x, x);
                d.min_y = std::min(d.min_y, y);
                d.max_y = std::max(d.max_y, y);
            }
        }
    }
    return d;
}

} // namespace

PM_TEST(devices_have_names_and_another_pad_is_shown_with_the_xbox_layout) {
    PM_CHECK(std::strcmp(device_name(Device::kKeyboard), "KEYBOARD") == 0);
    PM_CHECK(std::strcmp(device_name(Device::kXbox), "XBOX PAD") == 0);
    PM_CHECK(std::strcmp(device_name(Device::kDualShock4), "DUALSHOCK 4") == 0);
    PM_CHECK(std::strcmp(device_name(Device::kDualSense), "DUALSENSE") == 0);
    PM_CHECK(std::strcmp(device_name(Device::kOtherPad), "GAMEPAD") == 0);
    PM_CHECK(!is_pad(Device::kKeyboard) && is_pad(Device::kXbox) && is_pad(Device::kOtherPad));
    PM_CHECK(layout_of(Device::kOtherPad) == Device::kXbox && layout_of(Device::kDualSense) == Device::kDualSense);
    PM_CHECK(&rows_for(Device::kOtherPad) == &rows_for(Device::kXbox));
}

PM_TEST(every_device_lists_its_controls_and_the_rows_fit_the_page) {
    for (Device d : {Device::kKeyboard, Device::kXbox, Device::kDualShock4, Device::kDualSense}) {
        const std::vector<Row> &rows = rows_for(d);
        PM_CHECK(rows.size() >= 7 && rows.size() <= 10); // 10 rows of 14 pixels fit above the footer
        for (const Row &r : rows) {
            PM_CHECK(std::strlen(r.action) > 0 && !r.parts.empty());
            PM_CHECK(row_width(r, 2) <= 336 - 152 - 12); // from the controls' column to the panel's edge
        }
    }
    PM_CHECK(rows_for(Device::kKeyboard).size() == 9);
    // the keyboard row of the start is the Enter key, the pads' is the menu button of the pad
    PM_CHECK(std::strcmp(rows_for(Device::kKeyboard)[1].parts[0].text, "ENTER") == 0);
    PM_CHECK(std::strcmp(rows_for(Device::kXbox)[1].parts[0].text, "MENU") == 0);
    PM_CHECK(std::strcmp(rows_for(Device::kDualShock4)[1].parts[0].text, "OPTIONS") == 0);
    PM_CHECK(std::strcmp(rows_for(Device::kDualSense)[7].parts[0].text, "CREATE") == 0);
    PM_CHECK(std::strcmp(rows_for(Device::kDualShock4)[7].parts[0].text, "SHARE") == 0);
}

PM_TEST(the_keyboard_rows_follow_the_keys_the_player_chose) {
    std::deque<std::string> caps;
    const pm::app::KeyTable usual = pm::app::default_keys();
    const auto namer = [](int code) { return pm::app::default_key_name(code); };
    const std::vector<Row> rows = pm::app::controls::keyboard_rows(usual, namer, caps);
    PM_CHECK(rows.size() == 10); // move, the other keys of move, five actions, the keypad, the menu, the full screen
    for (const Row &r : rows) {
        PM_CHECK(row_width(r, 2) <= 336 - 152 - 12);
    }
    PM_CHECK(std::strcmp(rows[0].parts[0].text, "UP") == 0 && std::strcmp(rows[1].parts[0].text, "W") == 0);
    pm::app::KeyTable mine = usual;
    pm::app::bind_key(mine, 4, 0, 'x');
    pm::app::bind_key(mine, 4, 1, 0);
    for (std::size_t a = 0; a < 4; ++a) {
        pm::app::bind_key(mine, a, 1, 0); // no other move keys: that row is left out
    }
    caps.clear();
    const std::vector<Row> changed = pm::app::controls::keyboard_rows(mine, namer, caps);
    PM_CHECK(changed.size() == 9 && std::strcmp(changed[1].parts[0].text, "X") == 0 && changed[1].parts.size() == 1);
    pm::app::bind_key(mine, 5, 0, 0);
    caps.clear();
    PM_CHECK(std::strcmp(pm::app::controls::keyboard_rows(mine, namer, caps)[2].parts[0].text, "NONE") == 0); // an action with no key says so
}

PM_TEST(keymap_binds_swaps_refuses_and_reads_the_settings_words) {
    namespace kc = pm::app::kc;
    pm::app::KeyTable keys = pm::app::default_keys();
    PM_CHECK(pm::app::bind_key(keys, 0, 1, 'i') && keys[0][1] == 'i');
    PM_CHECK(pm::app::bind_key(keys, 1, 0, 'i') && keys[1][0] == 'i' && keys[0][1] == kc::kDown); // changes places
    const pm::app::KeyTable before = keys;
    PM_CHECK(!pm::app::bind_key(keys, 0, 0, kc::kEscape) && !pm::app::bind_key(keys, 0, 0, kc::kF11) && !pm::app::bind_key(keys, 0, 0, kc::kDelete) && keys == before);
    PM_CHECK(pm::app::bind_key(keys, 4, 1, 0) && keys[4][1] == 0);
    // settings words: every key has a word, and the words read back
    const auto word_of = [](int code) { return code < 128 ? std::string(1, static_cast<char>(code)) : "code" + std::to_string(code); };
    const auto from_name = [](const std::string &w) { return w.compare(0, 4, "code") == 0 ? std::atoi(w.c_str() + 4) : w.size() == 1 ? static_cast<int>(w[0]) : 0; };
    std::array<std::array<std::string, 2>, pm::app::kKeyActions> text{};
    PM_CHECK(pm::app::keys_from_text(text, from_name) == pm::app::default_keys()); // nothing in the file
    for (std::size_t a = 0; a < pm::app::kKeyActions; ++a) {
        for (std::size_t s = 0; s < 2; ++s) {
            text[a][s] = keys[a][s] == 0 ? "none" : word_of(keys[a][s]);
        }
    }
    PM_CHECK(pm::app::keys_from_text(text, from_name) == keys); // the table comes back as it was
    text[0][0] = "nonsense";
    PM_CHECK(pm::app::keys_from_text(text, from_name) == pm::app::default_keys()); // unreadable: the usual keys
    text[0][0] = "w"; text[1][0] = "w";
    PM_CHECK(pm::app::keys_from_text(text, from_name) == pm::app::default_keys()); // doubled
    text[0][0] = word_of(kc::kF11);
    PM_CHECK(pm::app::keys_from_text(text, from_name) == pm::app::default_keys()); // a reserved key
    PM_CHECK(pm::app::key_setting_name(0, 0) == "key_up" && pm::app::key_setting_name(7, 1) == "key_players2");
}

PM_TEST(the_pads_rows_show_the_buttons_of_the_keypad_keys) {
    // pause, reset (held), one or two players, level: rows 2 to 5, on the buttons `main.cpp` reads
    const std::vector<Row> &xbox = rows_for(Device::kXbox);
    PM_CHECK(std::strcmp(xbox[2].parts[0].text, "X") == 0 && std::strcmp(xbox[3].parts[0].text, "Y") == 0);
    PM_CHECK(std::strcmp(xbox[3].parts[1].text, "HOLD 1 SECOND") == 0);
    PM_CHECK(std::strcmp(xbox[4].parts[0].text, "LB") == 0 && std::strcmp(xbox[5].parts[0].text, "RB") == 0);
    for (Device d : {Device::kDualShock4, Device::kDualSense}) {
        const std::vector<Row> &ps = rows_for(d);
        PM_CHECK(ps[2].parts[0].kind == Kind::kSquare && ps[3].parts[0].kind == Kind::kTriangle);
        PM_CHECK(std::strcmp(ps[4].parts[0].text, "L1") == 0 && std::strcmp(ps[5].parts[0].text, "R1") == 0);
    }
}

PM_TEST(key_caps_and_pills_are_as_wide_as_their_text_and_text_has_margins) {
    PM_CHECK(part_width(key("P")) == 1 * 6 - 1 + 8);
    PM_CHECK(part_width(key("BACKSPACE")) == 9 * 6 - 1 + 8);
    PM_CHECK(part_width(pill("MENU")) == 4 * 6 - 1 + 8);
    PM_CHECK(part_width(text("OR")) == 2 * 6 - 1 + 8);
    PM_CHECK(part_width(icon(Kind::kDpad)) == kIcon && part_width(face("A")) == kIcon);
    for (const Part &p : {key("ENTER"), pill("OPTIONS"), face("B"), icon(Kind::kStick), text("TO")}) {
        PM_CHECK(draw(p).width == part_width(p)); // the drawing reports the width it has
    }
}

PM_TEST(each_icon_draws_inside_its_box_and_not_nothing) {
    const Part icons[] = {
        key("F11"),        pill("SHARE"),      face("A"),           face("B"),           face("X"),
        face("Y"),         icon(Kind::kCross), icon(Kind::kCircle), icon(Kind::kSquare), icon(Kind::kTriangle),
        icon(Kind::kDpad), icon(Kind::kStick)};
    for (const Part &p : icons) {
        const Drawn d = draw(p);
        PM_CHECK(d.count > 20);
        PM_CHECK(d.min_x >= 10 && d.max_x < 10 + part_width(p)); // inside the width
        PM_CHECK(d.min_y >= 8 && d.max_y < 8 + kIcon);           // inside the height of an icon
    }
    // the four PlayStation symbols and the four Xbox letters differ from one another
    std::vector<std::vector<std::uint32_t>> shapes;
    for (Kind k : {Kind::kCross, Kind::kCircle, Kind::kSquare, Kind::kTriangle}) {
        shapes.emplace_back(kW * kH, kBack);
        draw_part({shapes.back().data(), kW, kH}, 10, 8, icon(k), 0xFFFFFF);
    }
    for (std::size_t a = 0; a < shapes.size(); ++a) {
        for (std::size_t b = a + 1; b < shapes.size(); ++b) {
            PM_CHECK(shapes[a] != shapes[b]);
        }
    }
    std::vector<std::vector<std::uint32_t>> letters;
    for (const char *l : {"A", "B", "X", "Y"}) {
        letters.emplace_back(kW * kH, kBack);
        draw_part({letters.back().data(), kW, kH}, 10, 8, face(l), 0xFFFFFF);
    }
    for (std::size_t a = 0; a < letters.size(); ++a) {
        for (std::size_t b = a + 1; b < letters.size(); ++b) {
            PM_CHECK(letters[a] != letters[b]);
        }
    }
}

PM_TEST(the_xbox_buttons_have_the_colours_of_the_pad) {
    const auto centre = [](const char *letter) {
        std::vector<std::uint32_t> pixels(kW * kH, kBack);
        draw_part({pixels.data(), kW, kH}, 10, 8, face(letter), 0xFFFFFF);
        return pixels[static_cast<std::size_t>((8 + 1) * kW + 10 + 5)]; // above the letter, inside the disc
    };
    PM_CHECK(centre("A") == 0x4CAF50 && centre("B") == 0xE53935 && centre("X") == 0x1E88E5 && centre("Y") == 0xFDD835);
}

int main() { return pmt::run_all(); }
