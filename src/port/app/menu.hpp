#pragma once
// The pause menu of the program (Step 58): Resume, Graphics Options, Sound, Controls, Achievements (Step 70), Help,
// Exit Game. It knows nothing
// of SDL: it is told what was pressed (`Command`) and draws itself into a picture of 0x00RRGGBB pixels, so that
// `tests/test_menu.cpp` can check it. The text is drawn with a 5x7 font of its own (upper case, digits and the usual
// marks), not with the console's.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <ctime>
#include "resolutions.hpp"
#include <string>
#include <utility>
#include <vector>

#include "achievements.hpp"
#include "canvas.hpp"
#include "controls.hpp"

namespace pm::app {

enum class Command : std::uint8_t { kNone, kUp, kDown, kLeft, kRight, kSelect, kBack };

// What the program must do after a command.
struct Outcome {
    bool resume = false;          // close the menu and go on with the game
    bool exit = false;            // end the program
    bool display_changed = false; // `Menu::borderless()` changed: apply it to the window
    bool swap_pads = false;       // exchange player 1's and player 2's pads
    bool keys_changed = false;    // `Menu::keys()` changed: remember them
    bool new_game = false;        // close the menu and start the game over, at the title screen
    bool resolution_changed = false; // `Menu::resolution()` changed: make the window that size (and leave fullscreen)
};

// The day (of this computer's clock) of a time in seconds since 1970, as YYYY-MM-DD.
inline std::string day_of(std::uint32_t seconds) {
    const std::time_t t = static_cast<std::time_t>(seconds);
    const std::tm *when = std::localtime(&t);
    char text[16] = {};
    if (when == nullptr || std::strftime(text, sizeof text, "%Y-%m-%d", when) == 0) {
        return "";
    }
    return text;
}

class Menu {
  public:
    // (the numbers are printed for the tests: a new page goes at the end)
    enum class Page : std::uint8_t { kMain, kGraphics, kSound, kControls, kTips, kAchievementList, kConfirm, kKeys, kStatistics };
    static constexpr std::size_t kAchievementsPerPage = 8;

    bool is_open() const { return open_; }
    Page page() const { return page_; }
    std::size_t selected() const { return selected_; }
    bool borderless() const { return borderless_; }
    // FPS: native (one picture for every update of the game) or unlocked (a picture for every refresh of the display,
    // sprites smoothed).
    bool unlocked() const { return unlocked_; }
    // The settings cannot be written (the game folder is not writable): the Graphics page says so.
    void set_save_failed(bool failed) { save_failed_ = failed; }
    bool save_failed() const { return save_failed_; }
    // Sound: the master volume (0 to 10 tenths, default 10) and the mute.
    int volume() const { return volume_; }
    bool mute() const { return mute_; }
    void set_volume(int steps) { volume_ = steps < 0 ? 0 : steps > 10 ? 10 : steps; }
    void set_mute(bool on) { mute_ = on; }
    // The CRT shader of the picture (Step 75): 0 off (the default), 1 aperture, 2 zfast, 3 guest advanced. Without
    // OpenGL 4.5 (`set_crt_available(false)`) the choice stays off and the page says why.
    int crt() const { return crt_; }
    void set_crt(int mode) { crt_ = mode < 0 ? 0 : mode > 3 ? 3 : mode; }
    void set_crt_available(bool available) { crt_available_ = available; }
    bool crt_available() const { return crt_available_; }
    // The output filter: 0 off, 1 soft (the default), 2 warm.
    int filter() const { return filter_; }
    void set_filter(int mode) { filter_ = mode < 0 ? 0 : mode > 2 ? 2 : mode; }
    // Controls: the device used last (the program tells), and the device the Controls page shows (it starts with the
    // one in use; Left and Right show the others).
    Device device() const { return device_; }
    Device view() const { return view_; }
    void set_device(Device d) { device_ = d; }
    void set_view(Device d) { view_ = d; }
    // The keys the player chose (C3, keymap.hpp). On the Change keys page Left and Right choose one of the two places of
    // an action, Enter waits for a key (`capturing()`: the program then hands the next key to `capture_key`), and a
    // pad or menu command while waiting cancels it.
    const KeyTable &keys() const { return keys_; }
    void set_keys(const KeyTable &keys) { keys_ = keys; }
    void set_key_namer(std::string (*namer)(int)) { namer_ = namer; }
    std::string key_name(int code) const { return namer_ != nullptr ? namer_(code) : default_key_name(code); }
    bool capturing() const { return capturing_; }
    std::size_t key_slot() const { return slot_; }
    const std::string &note() const { return note_; }
    // The key pressed while `capturing()`. Esc cancels, Delete empties the place, a key that keeps its job is refused
    // (the page says so and goes on waiting), any other key is bound.
    Outcome capture_key(int code) {
        Outcome out;
        if (!open_ || !capturing_) {
            return out;
        }
        if (code == kc::kEscape) {
            capturing_ = false;
            note_.clear();
            return out;
        }
        if (!bind_key(keys_, selected_, static_cast<int>(slot_), code == kc::kDelete ? 0 : code)) {
            note_ = "THAT KEY KEEPS ITS JOB. TRY ANOTHER";
            return out;
        }
        capturing_ = false;
        note_.clear();
        out.keys_changed = true;
        return out;
    }
    // The pads' rumble: 0 off, 1 light, 2 heavy (the default).
    int vibration() const { return vibration_; }
    void set_vibration(int level) { vibration_ = level < 0 ? 0 : level > 2 ? 2 : level; }
    // The light bar of a PlayStation pad: 0 off, 2 on (the default).
    int light_bar() const { return light_bar_; }
    void set_light_bar(int level) { light_bar_ = level <= 0 ? 0 : 2; }
    // The program tells how many pads are connected, the place (0 or 1) of the one pressed last (-1 for none) and
    // whether one of them can rumble or has a light bar: the Controls page offers those settings and to swap two pads,
    // and says which player's the pressed pad is.
    void set_pads(int connected, int last_place, bool can_rumble = false, bool has_light = false) {
        pads_ = connected;
        last_place_ = last_place;
        rumble_ = can_rumble;
        light_ = has_light;
        if (page_ == Page::kControls && !offered(selected_)) {
            selected_ = 0; // what was chosen is not there any more
        }
    }
    // What the Achievements page shows; the program tells when the menu opens.
    void set_achievements(const AchievementProgress &progress) { achievements_ = progress; }
    const AchievementProgress &achievements() const { return achievements_; }
    // The name and the description the page shows: a hidden achievement is not told until it is earned.
    std::string shown_name(std::size_t i) const { return told(i) ? kAchievements[i].name : "???"; }
    std::string shown_description(std::size_t i) const {
        return told(i) ? kAchievements[i].desc : "HIDDEN ACHIEVEMENT";
    }
    // The achievements cannot be kept: their page says so.
    void set_achievements_unsaved(bool unsaved) { achievements_unsaved_ = unsaved; }
    void set_unlocked(bool on) { unlocked_ = on; }
    // Leaving the window (another window gets the keyboard, or this one is minimised) opens this menu during a game.
    // The Resolution row (P2): the size of the window as a list entry (-1: a size of its own); the program tells the menu the size of the
    // window it has, and the desktop size for the fullscreen label.
    int resolution() const { return res_; }
    void set_window_size(int w, int h) { res_ = resolution_index(w, h); window_w_ = w; window_h_ = h; }
    void set_desktop_size(int w, int h) { desktop_w_ = w; desktop_h_ = h; }
    bool sharp() const { return sharp_; }   // Scaling: Sharp or Fill (P3)
    void set_sharp(bool on) { sharp_ = on; }
    bool frame_counter() const { return frame_counter_; }   // P11
    void set_frame_counter(bool on) { frame_counter_ = on; }
    bool focus_pause() const { return focus_pause_; }
    void set_focus_pause(bool on) { focus_pause_ = on; }
    void set_borderless(bool on) { borderless_ = on; }

    void open() {
        open_ = true;
        page_ = Page::kMain;
        selected_ = 0;
    }
    void close() { open_ = false; }
    // For pictures of the pages (`--show-menu`).
    void show(Page page) {
        open_ = true;
        page_ = page;
        selected_ = 0;
        view_ = device_;
    }

    Outcome handle(Command command) {
        Outcome out;
        if (!open_ || command == Command::kNone) {
            return out;
        }
        if (capturing_) { // any command while waiting for a key cancels the wait
            capturing_ = false;
            note_.clear();
            return out;
        }
        switch (page_) {
        case Page::kMain:
            if (command == Command::kUp) {
                selected_ = (selected_ + kMainItems - 1) % kMainItems;
            } else if (command == Command::kDown) {
                selected_ = (selected_ + 1) % kMainItems;
            } else if (command == Command::kBack) {
                out.resume = true;
                open_ = false;
            } else if (command == Command::kSelect) {
                switch (selected_) {
                case 0:
                    out.resume = true;
                    open_ = false;
                    break;
                case 1: // asks first; the safe answer is marked
                    ask(Ask::kNewGame);
                    break;
                case 2:
                    page_ = Page::kGraphics;
                    selected_ = 0;
                    break;
                case 3:
                    page_ = Page::kSound;
                    selected_ = 0;
                    break;
                case 4:
                    page_ = Page::kControls;
                    selected_ = 0;
                    view_ = device_; // the page starts with the device in use
                    break;
                case 5:
                    page_ = Page::kAchievementList;
                    selected_ = 0;
                    break;
                case 6:
                    page_ = Page::kStatistics;
                    selected_ = 0;
                    break;
                case 7:
                    page_ = Page::kTips;
                    selected_ = 0;
                    break;
                case 8: // asks first; the safe answer is marked
                    ask(Ask::kRestore);
                    break;
                default:
                    ask(Ask::kQuit);
                    break;
                }
            }
            break;
        case Page::kGraphics:
            if (command == Command::kUp) {
                selected_ = (selected_ + kGraphicsItems - 1) % kGraphicsItems;
            } else if (command == Command::kDown) {
                selected_ = (selected_ + 1) % kGraphicsItems;
            } else if (command == Command::kBack) {
                page_ = Page::kMain;
                selected_ = 2;
            } else if (selected_ == 0 &&
                       (command == Command::kSelect || command == Command::kLeft || command == Command::kRight)) {
                unlocked_ = !unlocked_;
            } else if (selected_ == 1 &&
                       (command == Command::kSelect || command == Command::kLeft || command == Command::kRight)) {
                frame_counter_ = !frame_counter_;
            } else if (selected_ == 2 &&
                       (command == Command::kSelect || command == Command::kLeft || command == Command::kRight)) {
                borderless_ = !borderless_;
                out.display_changed = true;
            } else if (selected_ == 3 &&
                       (command == Command::kSelect || command == Command::kLeft || command == Command::kRight)) {
                // every size of the list in turn, round (a size of its own goes to the first or the last); it makes the window that size
                const int n = kResolutionCount;
                res_ = res_ < 0 ? (command == Command::kLeft ? n - 1 : 0) : (res_ + (command == Command::kLeft ? n - 1 : 1)) % n;
                window_w_ = kResolutions[res_].w;
                window_h_ = kResolutions[res_].h;
                out.resolution_changed = true;
            } else if (selected_ == 4 &&
                       (command == Command::kSelect || command == Command::kLeft || command == Command::kRight)) {
                sharp_ = !sharp_;
            } else if (selected_ == 5 && crt_available_ &&
                       (command == Command::kSelect || command == Command::kRight)) {
                crt_ = (crt_ + 1) % 4;
            } else if (selected_ == 5 && crt_available_ && command == Command::kLeft) {
                crt_ = (crt_ + 3) % 4;
            } else if (selected_ == 6 &&
                       (command == Command::kSelect || command == Command::kLeft || command == Command::kRight)) {
                focus_pause_ = !focus_pause_;
            } else if (selected_ == 7 && command == Command::kSelect) {
                page_ = Page::kMain;
                selected_ = 2;
            }
            break;
        case Page::kSound:
            if (command == Command::kUp) {
                selected_ = (selected_ + kSoundItems - 1) % kSoundItems;
            } else if (command == Command::kDown) {
                selected_ = (selected_ + 1) % kSoundItems;
            } else if (command == Command::kBack || (command == Command::kSelect && selected_ == 3)) {
                page_ = Page::kMain;
                selected_ = 3;
            } else if (selected_ == 0) { // the volume stops at both ends; Enter does nothing
                if (command == Command::kLeft && volume_ > 0) {
                    --volume_;
                } else if (command == Command::kRight && volume_ < 10) {
                    ++volume_;
                }
            } else if (selected_ == 1 &&
                       (command == Command::kSelect || command == Command::kLeft || command == Command::kRight)) {
                mute_ = !mute_;
            } else if (selected_ == 2) { // round and round
                if (command == Command::kLeft) {
                    filter_ = (filter_ + 2) % 3;
                } else if (command == Command::kRight || command == Command::kSelect) {
                    filter_ = (filter_ + 1) % 3;
                }
            }
            break;
        case Page::kControls:
            // the items: 0 (the page itself: Left/Right show other devices, Enter goes back), the vibration setting
            // when a pad can rumble, the swap when there are two pads
            if (command == Command::kUp || command == Command::kDown) {
                do {
                    selected_ = (selected_ + (command == Command::kDown ? 1 : kControlsItems - 1)) % kControlsItems;
                } while (!offered(selected_));
            } else if (selected_ == kVibrationItem && command != Command::kBack) { // off, light, heavy, round
                vibration_ = (vibration_ + (command == Command::kLeft ? 2 : 1)) % 3;
            } else if (selected_ == kLightItem && command != Command::kBack) {
                light_bar_ = light_bar_ == 0 ? 2 : 0; // off, on
            } else if (command == Command::kSelect && selected_ == kSwapItem) {
                out.swap_pads = true;
            } else if (command == Command::kSelect && selected_ == kKeysItem) {
                page_ = Page::kKeys;
                selected_ = 0;
                slot_ = 0;
                note_.clear();
            } else if (command == Command::kBack || (command == Command::kSelect && selected_ == kBackItem)) {
                page_ = Page::kMain;
                selected_ = 4;
            } else if (command == Command::kLeft || command == Command::kRight || command == Command::kSelect) { // the other devices, round and round
                std::size_t at = 0;
                for (std::size_t i = 0; i < kViewedDevices; ++i) {
                    at = layout_of(view_) == kViewed[i] ? i : at;
                }
                at = (at + (command == Command::kLeft ? kViewedDevices - 1 : 1)) % kViewedDevices;
                view_ = kViewed[at];
                if (!offered(selected_)) {
                    selected_ = 0;
                }
            }
            break;
        case Page::kKeys: // 0 to 8: an action; 9: reset the keys; 10: back
            if (command == Command::kUp || command == Command::kDown) {
                selected_ = (selected_ + (command == Command::kDown ? 1 : kKeysItems - 1)) % kKeysItems;
                note_.clear();
            } else if (selected_ < kKeyActions && (command == Command::kLeft || command == Command::kRight)) {
                slot_ = 1 - slot_;
            } else if (selected_ < kKeyActions && command == Command::kSelect) {
                capturing_ = true;
                note_.clear();
            } else if (selected_ == kKeysItems - 2 && command == Command::kSelect) {
                keys_ = default_keys();
                note_ = "THE KEYS ARE BACK TO THE USUAL ONES";
                out.keys_changed = true;
            } else if (command == Command::kBack || (selected_ == kKeysItems - 1 && command == Command::kSelect)) {
                page_ = Page::kControls;
                selected_ = kKeysItem;
                note_.clear();
            }
            break;
        case Page::kTips:
            if (command == Command::kBack || command == Command::kSelect) {
                page_ = Page::kMain;
                selected_ = 7;
            }
            break;
        case Page::kConfirm: // 0 is NO (where the page starts), 1 is YES; any direction changes the answer
            if (command == Command::kUp || command == Command::kDown || command == Command::kLeft ||
                command == Command::kRight) {
                selected_ = 1 - selected_;
            } else if (command == Command::kBack || (command == Command::kSelect && selected_ == 0)) {
                page_ = Page::kMain;
                selected_ = ask_ == Ask::kNewGame ? 1 : ask_ == Ask::kRestore ? 8 : 9;
            } else if (ask_ == Ask::kQuit) {
                out.exit = true;
            } else if (ask_ == Ask::kNewGame) {
                out.new_game = true;
                out.resume = true;
                open_ = false;
            } else {
                restore_defaults();
                out.display_changed = true; // the window may change between borderless and windowed
                page_ = Page::kMain;
                selected_ = 8;
            }
            break;
        case Page::kStatistics: // only Back
            page_ = Page::kMain;
            selected_ = 6;
            break;
        case Page::kAchievementList: // up and down: one entry, round; left and right: a page
            if (command == Command::kUp) {
                selected_ = (selected_ + kAchievementCount - 1) % kAchievementCount;
            } else if (command == Command::kDown) {
                selected_ = (selected_ + 1) % kAchievementCount;
            } else if (command == Command::kLeft || command == Command::kRight) { // the same row of the next page
                const std::size_t pages = achievement_pages();
                const std::size_t row = selected_ % kAchievementsPerPage;
                const std::size_t page =
                    (selected_ / kAchievementsPerPage + (command == Command::kRight ? 1 : pages - 1)) % pages;
                const std::size_t to = page * kAchievementsPerPage + row;
                selected_ = to < kAchievementCount ? to : kAchievementCount - 1;
            } else {
                page_ = Page::kMain;
                selected_ = 5;
            }
            break;
        }
        return out;
    }

    // ---- The mouse (C7). Points are in the picture the menu draws into (`width` wide). ----
    // The item under a point of the current page, or -1: the item numbers are those of `selected()`. `right_half` says which half of the row it is in.
    int item_at(int width, int x, int y, bool *right_half = nullptr) const {
        if (!open_) {
            return -1;
        }
        const auto band = [&](int top, int scale) { return y >= top - 2 && y < top + 7 * scale + 2; };
        const int edge = 24;
        if (x < edge || x >= width - edge) {
            return -1;
        }
        if (right_half != nullptr) {
            *right_half = x >= width / 2;
        }
        switch (page_) {
        case Page::kMain:
            for (std::size_t i = 0; i < kMainItems; ++i) {
                const int top = kMainTop + static_cast<int>(i) * kMainStep;
                if (y >= top - 1 && y < top + kMainStep - 1) {
                    return static_cast<int>(i);
                }
            }
            return -1;
        case Page::kGraphics: {
            static constexpr int tops[8] = {46, 60, 74, 88, 102, 116, 130, 150};
            for (int i = 0; i < 8; ++i) {
                if (band(tops[i], i == 7 ? 2 : 1)) {
                    return i;
                }
            }
            return -1;
        }
        case Page::kSound: {
            static constexpr int tops[4] = {60, 108, 132, 180};
            for (int i = 0; i < 4; ++i) {
                if (band(tops[i], i == 3 ? 2 : 1)) {
                    return i;
                }
            }
            return -1;
        }
        case Page::kControls: {
            static constexpr int tops[kControlsItems] = {32, 172, 182, 192, 202, 214};
            for (std::size_t i = 0; i < kControlsItems; ++i) {
                if (band(tops[i], 1) && offered(i)) {
                    return static_cast<int>(i);
                }
            }
            return -1;
        }
        case Page::kConfirm:
            return band(120, 2) ? 0 : band(146, 2) ? 1 : -1;
        case Page::kKeys:
            for (std::size_t a = 0; a < kKeyActions; ++a) {
                if (band(52 + static_cast<int>(a) * 12, 1)) {
                    return static_cast<int>(a);
                }
            }
            return band(166, 1) ? static_cast<int>(kKeysItems) - 2 : band(180, 1) ? static_cast<int>(kKeysItems) - 1 : -1;
        case Page::kAchievementList: {
            const std::size_t first = selected_ / kAchievementsPerPage * kAchievementsPerPage;
            for (std::size_t i = first; i < first + kAchievementsPerPage && i < kAchievementCount; ++i) {
                if (band(54 + static_cast<int>(i - first) * 12, 1)) {
                    return static_cast<int>(i);
                }
            }
            return -1;
        }
        case Page::kTips:
        case Page::kStatistics:
            return -1;
        }
        return -1;
    }

    // The pointer moved: the item under it is marked (a list of achievements, the keys, the pages' own rows). Nothing is done.
    void pointer_move(int width, int x, int y) {
        if (!open_ || capturing_) {
            return;
        }
        const int item = item_at(width, x, y);
        if (item >= 0) {
            selected_ = static_cast<std::size_t>(item);
        }
    }

    // A click with the left button: what Enter does on the item under the pointer, except on a row that holds a value (the left half steps back, the right half
    // on, as Left and Right do) and on the Keys page, where the column of the click chooses which of the two keys is meant. A click while the program waits for a key
    // cancels the wait; on the help page it goes back.
    Outcome pointer_click(int width, int x, int y) {
        if (!open_) {
            return Outcome();
        }
        if (capturing_) {
            return handle(Command::kSelect);   // any command cancels the wait
        }
        if (page_ == Page::kTips || page_ == Page::kStatistics) {
            return handle(Command::kBack);
        }
        bool right_half = false;
        const int item = item_at(width, x, y, &right_half);
        if (item < 0) {
            return Outcome();
        }
        selected_ = static_cast<std::size_t>(item);
        if (page_ == Page::kAchievementList) {
            return Outcome();   // only marks
        }
        if (page_ == Page::kKeys && selected_ < kKeyActions) {
            slot_ = x >= 138 + 84 - 6 ? 1 : 0;
        }
        const bool holds_value = (page_ == Page::kGraphics && item <= 4) || (page_ == Page::kSound && item <= 2) ||
                                 (page_ == Page::kControls && (item == 0 || item == static_cast<int>(kVibrationItem) || item == static_cast<int>(kLightItem)));
        return handle(holds_value ? (right_half ? Command::kRight : Command::kLeft) : Command::kSelect);
    }

    // Draws the menu over the picture (dimmed).
    void draw(const Canvas &canvas) const {
        if (!open_) {
            return;
        }
        canvas.dim();
        constexpr std::uint32_t kTitle = 0xFFE000, kText = 0xFFFFFF, kSelected = 0xFFE000, kDim = 0xA0A0A0,
                                kGrey = 0x606070, kPanel = 0x000030, kEdge = 0x4060FF;
        const int w = canvas.width, h = canvas.height;
        canvas.fill(12, 12, w - 24, h - 24, kPanel);
        canvas.fill(12, 12, w - 24, 1, kEdge);
        canvas.fill(12, h - 13, w - 24, 1, kEdge);
        canvas.fill(12, 12, 1, h - 24, kEdge);
        canvas.fill(w - 13, 12, 1, h - 24, kEdge);
        const auto centred = [&](int y, const std::string &s, int scale, std::uint32_t colour) {
            const int width = static_cast<int>(s.size()) * font::kAdvance * scale - scale;
            canvas.text((w - width) / 2, y, s, scale, colour);
        };
        switch (page_) {
        case Page::kMain: {
            centred(16, "PAC-MAN", 2, kTitle);
            centred(32, "PAUSED", 1, kText);
            static const char *items[kMainItems] = {"RESUME", "NEW GAME", "GRAPHICS OPTIONS", "SOUND",
                                                    "CONTROLS", "ACHIEVEMENTS", "STATISTICS", "HELP", "RESTORE DEFAULTS",
                                                    "QUIT GAME"};
            for (std::size_t i = 0; i < kMainItems; ++i) {
                centred(kMainTop + static_cast<int>(i) * kMainStep, items[i], 2, i == selected_ ? kSelected : kText);
                if (i == selected_) {
                    canvas.text(32, kMainTop + static_cast<int>(i) * kMainStep, ">", 2, kSelected);
                }
            }
            centred(h - 36, "UP/DOWN CHOOSE   ENTER SELECT   ESC RESUME", 1, kDim);
            break;
        }
        case Page::kGraphics: {
            centred(26, "GRAPHICS OPTIONS", 2, kTitle);
            const std::string fps = std::string("FRAME RATE: ") + (unlocked_ ? "< UNLOCKED >" : "< NATIVE >");
            centred(46, fps, 1, selected_ == 0 ? kSelected : kText);
            centred(60, std::string("FRAME COUNTER: ") + (frame_counter_ ? "< ON >" : "< OFF >"), 1,
                    selected_ == 1 ? kSelected : kText);
            const std::string mode =
                std::string("DISPLAY MODE: ") + (borderless_ ? "< BORDERLESS FULLSCREEN >" : "< WINDOWED >");
            centred(74, mode, 1, selected_ == 2 ? kSelected : kText);
            std::string size;
            if (borderless_) {
                size = desktop_w_ > 0 ? std::to_string(desktop_w_) + " X " + std::to_string(desktop_h_) : "DESKTOP";
            } else if (res_ >= 0) {
                size = std::to_string(kResolutions[res_].w) + " X " + std::to_string(kResolutions[res_].h) + " (" +
                       kResolutions[res_].ratio + ")";
            } else {
                size = window_w_ > 0 ? std::to_string(window_w_) + " X " + std::to_string(window_h_) + " (WINDOW)"
                                     : "WINDOW";
            }
            centred(88, "RESOLUTION: < " + size + " >", 1, selected_ == 3 ? kSelected : kText);
            centred(102, std::string("SCALING: ") + (sharp_ ? "< SHARP >" : "< FILL >"), 1, selected_ == 4 ? kSelected : kText);
            static const char *crt_names[4] = {"OFF", "APERTURE", "ZFAST", "GUEST ADVANCED"};
            static const char *crt_notes[4] = {
                "THE PICTURE AS THE MACHINE MAKES IT", "SCANLINES AND A SHARP PHOSPHOR MASK",
                "LIGHT: CURVED GLASS AND SCANLINES", "FULL: NTSC COLOUR, GLOW, AFTERGLOW"};
            centred(116,
                    std::string("CRT FILTER: ") + (crt_available_ ? "< " : "") + crt_names[crt_] +
                        (crt_available_ ? " >" : ""),
                    1, selected_ == 5 ? kSelected : kText);
            centred(130, std::string("PAUSE WHEN LEFT: ") + (focus_pause_ ? "< ON >" : "< OFF >"), 1,
                    selected_ == 6 ? kSelected : kText);
            centred(150, "BACK", 2, selected_ == 7 ? kSelected : kText);
            // what the row under the cursor does
            const char *note = "";
            switch (selected_) {
            case 0:
                note = unlocked_ ? "THE WINDOW'S OWN RATE WITH SMOOTHED SPRITE MOTION"
                                 : "59.92 PICTURES A SECOND, AS THE ORIGINAL";
                break;
            case 1:
                note = "THE PICTURES SHOWN EACH SECOND, TOP LEFT";
                break;
            case 2:
                note = borderless_ ? "THE PICTURE FILLS THE SCREEN. F11 SWITCHES" : "A WINDOW YOU CAN RESIZE. F11 SWITCHES";
                break;
            case 3:
                note = "THE SIZE OF THE WINDOW (A CHOICE LEAVES FULLSCREEN)";
                break;
            case 4:
                note = sharp_ ? "WHOLE-NUMBER SIZES: EVERY PIXEL THE SAME SIZE" : "AS LARGE AS THE WINDOW ALLOWS";
                break;
            case 5:
                note = crt_available_ ? crt_notes[crt_] : "NEEDS OPENGL 4.5, WHICH THIS MACHINE LACKS";
                break;
            case 6:
                note = "THE MENU OPENS WHEN ANOTHER PROGRAM COMES FRONT";
                break;
            default:
                break;
            }
            centred(170, note, 1, kDim);
            if (save_failed_) { // the warning takes the place of the hint line
                centred(h - 36, "SETTINGS CANNOT BE SAVED (FOLDER NOT WRITABLE)", 1, 0xFF6060);
            } else {
                centred(h - 36, "UP/DOWN CHOOSE  LEFT/RIGHT CHANGE  ESC BACK", 1, kDim);
            }
            break;
        }
        case Page::kSound: {
            centred(26, "SOUND", 2, kTitle);
            const std::string volume = "MASTER VOLUME: < " + std::to_string(volume_ * 10) + " % >";
            centred(60, volume, 1, selected_ == 0 ? kSelected : kText);
            std::string bar = "(";
            for (int i = 0; i < 10; ++i) {
                bar += i < volume_ ? '#' : '-';
            }
            bar += ")";
            centred(74, bar, 1, kDim);
            centred(86, "EVERY STEP IS ABOUT AS LOUD A STEP AS THE NEXT", 1, kDim);
            centred(108, std::string("MUTE: ") + (mute_ ? "< ON >" : "< OFF >"), 1, selected_ == 1 ? kSelected : kText);
            static const char *filter_names[3] = {"OFF", "SOFT", "WARM"};
            static const char *filter_notes[3] = {"THE CHIP'S PLAIN OUTPUT (HIGH TONES FOLD DOWN)",
                                                  "CLEAN: NOTHING FOLDS DOWN INTO THE HEARING RANGE",
                                                  "SOFT PLUS A SMALL TELEVISION SPEAKER'S TONE"};
            centred(132, std::string("OUTPUT FILTER: < ") + filter_names[filter_] + " >", 1,
                    selected_ == 2 ? kSelected : kText);
            centred(144, filter_notes[filter_], 1, kDim);
            centred(160, "THE GAME'S OWN SOUND IS NOT CHANGED", 1, kDim);
            centred(180, "BACK", 2, selected_ == 3 ? kSelected : kText);
            centred(h - 36, "UP/DOWN CHOOSE  LEFT/RIGHT CHANGE  ESC BACK", 1, kDim);
            break;
        }
        case Page::kControls: {
            const Device shown = layout_of(view_);
            centred(12, "CONTROLS", 2, kTitle);
            const bool in_use = view_ == device_;
            centred(32, std::string(selected_ == 0 ? "> " : "") + "DEVICE: < " + device_name(view_) + " >" + (selected_ == 0 ? " <" : ""), 1,
                    selected_ == 0 ? kSelected : kText);
            if (pads_ >= 2 && last_place_ >= 0 && is_pad(device_) && in_use) { // also tells two pads of one kind apart
                centred(42, "THE PAD PRESSED LAST IS PLAYER " + std::to_string(last_place_ + 1) + "'S", 1, 0x60FF60);
            } else {
                centred(42, in_use ? "THE DEVICE IN USE NOW" : "NOT IN USE: PRESS ITS KEYS OR BUTTONS TO SWITCH", 1,
                        in_use ? 0x60FF60 : kDim);
            }
            int y = 51;
            std::deque<std::string> caps;
            std::vector<controls::Row> keyboard_rows;
            if (shown == Device::kKeyboard) {
                keyboard_rows = controls::keyboard_rows(keys_, [&](int code) { return key_name(code); }, caps);
            }
            for (const controls::Row &r : shown == Device::kKeyboard ? keyboard_rows : controls::rows_for(shown)) {
                canvas.text(24, y + 2, r.action, 1, kSelected);
                controls::draw_row_parts(canvas, 152, y, r, 2, kText);
                y += controls::kIcon + 1;
            }
            static const char *levels[3] = {"OFF", "LIGHT", "HEAVY"};
            if (rumble_) {
                centred(182, std::string("VIBRATION: < ") + levels[vibration_] + " >", 1,
                        selected_ == kVibrationItem ? kSelected : kText);
            } else {
                centred(182, "VIBRATION: NEEDS A PAD THAT CAN RUMBLE", 1, kGrey);
            }
            if (light_) {
                centred(192, std::string("LIGHT BAR: < ") + (light_bar_ == 0 ? "OFF" : "ON") + " >", 1,
                        selected_ == kLightItem ? kSelected : kText);
            } else {
                centred(192, "LIGHT BAR: NEEDS A DUALSHOCK 4 OR DUALSENSE", 1, kGrey);
            }
            if (pads_ >= 2) {
                centred(202, selected_ == kSwapItem ? "> SWAP PLAYER 1 AND 2 PADS <" : "SWAP PLAYER 1 AND 2 PADS", 1,
                        selected_ == kSwapItem ? kSelected : kText);
            } else {
                centred(202, "SWAP PLAYER 1 AND 2 PADS: NEEDS TWO PADS", 1, kGrey);
            }
            if (shown == Device::kKeyboard) {
                centred(172, selected_ == kKeysItem ? "> CHANGE BINDINGS <" : "CHANGE BINDINGS", 1,
                        selected_ == kKeysItem ? kSelected : kText);
            } else {
                centred(172, "CHANGE BINDINGS: KEYBOARD ONLY", 1, kGrey);
            }
            centred(214, selected_ == kBackItem ? "> BACK <" : "BACK", 1, selected_ == kBackItem ? kSelected : kText);
            centred(h - 14,
                    selected_ == kKeysItem ? "ENTER: CHANGE BINDINGS  UP/DOWN: CHOOSE  ESC: BACK"
                    : selected_ == kVibrationItem || selected_ == kLightItem
                        ? "LEFT/RIGHT: CHANGE  UP/DOWN: CHOOSE  ESC: BACK"
                                                      : "UP/DOWN: SETTINGS  LEFT/RIGHT: DEVICES  ESC: BACK",
                    1, kDim);
            break;
        }
        case Page::kConfirm: {
            const bool quit = ask_ == Ask::kQuit;
            centred(26, quit ? "QUIT GAME?" : ask_ == Ask::kNewGame ? "NEW GAME?" : "RESTORE DEFAULTS?", 2, kTitle);
            if (ask_ == Ask::kNewGame) {
                centred(62, "THE GAME IN PROGRESS IS LOST.", 1, kText);
                centred(74, "YOUR ACHIEVEMENTS ARE KEPT.", 1, kDim);
                centred(86, "THE TITLE SCREEN COMES FIRST.", 1, kDim);
            } else if (quit) {
                centred(62, "THE GAME IN PROGRESS IS LOST.", 1, kText);
                centred(74, "YOUR SETTINGS AND ACHIEVEMENTS ARE ALREADY SAVED.", 1, kDim);
            } else {
                centred(62, "EVERY SETTING GOES BACK TO ITS STANDARD VALUE:", 1, kText);
                centred(74, "DISPLAY, FPS, CRT, FILTER, SOUND, VIBRATION, LIGHT BAR.", 1, kDim);
                centred(86, "THE GAME AND YOUR ACHIEVEMENTS ARE NOT TOUCHED.", 1, kDim);
            }
            centred(120, selected_ == 0 ? "> NO <" : "NO", 2, selected_ == 0 ? kSelected : kText);
            centred(146, selected_ == 1 ? "> YES <" : "YES",
                    2, selected_ == 1 ? kSelected : kText);
            centred(h - 36, "UP/DOWN CHOOSE   ENTER SELECT   ESC BACK", 1, kDim);
            break;
        }
        case Page::kKeys: {
            centred(20, "CHANGE BINDINGS", 2, kTitle);
            centred(38, "TWO KEYS FOR EACH ACTION", 1, kDim);
            for (std::size_t a = 0; a < kKeyActions; ++a) {
                const int y = 52 + static_cast<int>(a) * 12;
                const bool here = a == selected_;
                canvas.text(24, y, here ? "> " : "  ", 1, kSelected);
                canvas.text(36, y, action_title(a), 1, here ? kSelected : kText);
                for (std::size_t slot = 0; slot < 2; ++slot) {
                    const bool marked = here && slot == slot_;
                    std::string word = capturing_ && marked ? "PRESS A KEY" : keys_[a][slot] == 0 ? "NONE" : key_name(keys_[a][slot]);
                    if (marked) {
                        word = "< " + word + " >";
                    }
                    canvas.text(138 + static_cast<int>(slot) * 84, y, word, 1,
                                marked ? kSelected : keys_[a][slot] == 0 ? kGrey : kText);
                }
            }
            centred(166, selected_ == kKeysItems - 2 ? "> RESET THE KEYS <" : "RESET THE KEYS", 1,
                    selected_ == kKeysItems - 2 ? kSelected : kText);
            centred(180, selected_ == kKeysItems - 1 ? "> BACK <" : "BACK", 1,
                    selected_ == kKeysItems - 1 ? kSelected : kText);
            if (!note_.empty()) {
                centred(196, note_, 1, 0xFFA060);
            }
            centred(h - 36, "LEFT/RIGHT PLACE  ENTER NEW KEY  ESC BACK", 1, kDim);
            centred(h - 25, "DELETE EMPTIES A PLACE. ESC, F11, DELETE ARE KEPT", 1, kDim);
            break;
        }
        case Page::kTips: {
            centred(22, "HELP", 2, kTitle);
            static const char *tips[] = {
                "ON THE TITLE SCREEN PRESS * FOR TWO PLAYERS AND # TO PICK THE START LEVEL, THEN ENTER TO START.",
                "TWO PLAYERS TAKE TURNS ON ONE STICK. WITH TWO PADS, PLAYER 2 USES THE SECOND ONE (OR I J K L).",
                "P PAUSES THE GAME; AFTER A LONG PAUSE THE COLOURS CYCLE, AS ON THE CONSOLE (SCREEN SAVER).",
                "RESET RESTARTS THE GAME; ESCAPE (THIS MENU) STOPS EVERYTHING UNTIL YOU RESUME.",
                "THE PICTURE IS THE ORIGINAL'S, SCALED UP SHARP WITHOUT CHANGING ITS SHAPE.",
            };
            int y = 50;
            for (const char *t : tips) {
                for (const std::string &line : wrap(t, 49)) {
                    canvas.text(24, y, line, 1, kText);
                    y += font::kLineHeight;
                }
                y += 5;
            }
            centred(h - 36, "ESC/ENTER: BACK", 1, kDim);
            break;
        }
        case Page::kStatistics: {
            centred(20, "STATISTICS", 2, kTitle);
            const AchievementProgress &a = achievements_;
            const auto time = [](std::uint32_t frames) {
                const std::uint32_t s = static_cast<std::uint32_t>(frames / 59.92 + 0.5);
                return s >= 3600 ? std::to_string(s / 3600) + "H " + std::to_string(s / 60 % 60) + "M"
                                 : std::to_string(s / 60) + "M " + std::to_string(s % 60) + "S";
            };
            const std::pair<const char *, std::string> rows[9] = {
                {"GAMES", std::to_string(a.started)},          {"PLAY TIME", time(a.play_frames)},
                {"HIGH SCORE", std::to_string(a.best)},        {"WAFERS EATEN", std::to_string(a.stat_dots)},
                {"POWER PILLS EATEN", std::to_string(a.pills)}, {"GHOSTS EATEN", std::to_string(a.stat_ghosts)},
                {"DEATHS", std::to_string(a.deaths)},          {"MOST LIVES HELD", std::to_string(a.most_lives)},
                {"LONGEST GAME", time(a.longest)}};
            for (int i = 0; i < 9; ++i) {
                const int y = 44 + i * 13;
                canvas.text(36, y, rows[i].first, 1, kText);
                canvas.text(w - 36 - static_cast<int>(rows[i].second.size()) * font::kAdvance, y, rows[i].second, 1,
                            kSelected);
            }
            if (achievements_unsaved_) {
                centred(166, "STATISTICS ARE NOT BEING SAVED", 1, 0xFF6060);
            }
            centred(h - 30, "BACK", 2, kSelected);
            break;
        }
        case Page::kAchievementList: {
            constexpr std::uint32_t kEarned = 0x60FF60;
            centred(20, "ACHIEVEMENTS", 2, kTitle);
            std::size_t earned = 0;
            for (std::size_t i = 0; i < kAchievementCount; ++i) {
                earned += has(i) ? 1u : 0u;
            }
            centred(39, std::to_string(earned) + " OF " + std::to_string(kAchievementCount) + " EARNED", 1, kText);
            const std::size_t first = selected_ / kAchievementsPerPage * kAchievementsPerPage;
            for (std::size_t i = first; i < first + kAchievementsPerPage && i < kAchievementCount; ++i) {
                const int y = 54 + static_cast<int>(i - first) * 12;
                const std::uint32_t colour = i == selected_ ? kSelected : has(i) ? kText : kDim;
                if (i == selected_) {
                    canvas.text(24, y, ">", 1, kSelected);
                }
                canvas.text(36, y, shown_name(i), 1, colour);
                const std::string state = has(i) ? "EARNED" : progress_of(i);
                canvas.text(w - 24 - static_cast<int>(state.size()) * font::kAdvance, y, state, 1,
                            has(i) ? kEarned : kDim);
            }
            canvas.fill(24, 152, w - 48, 1, kEdge);
            const AchievementDef &def = kAchievements[selected_];
            centred(159, shown_description(selected_), 1, kText);
            const std::uint32_t when = achievements_.when[selected_];
            const std::string counted = progress_of(selected_);
            centred(171,
                    has(selected_)    ? (when != 0 ? "EARNED " + day_of(when) : std::string("EARNED"))
                    : counted.empty() ? std::string("NOT YET EARNED")
                                      : "SO FAR " + counted,
                    1, has(selected_) ? kEarned : kDim);
            if (def.level_one) {
                centred(183, "ONLY IN A GAME STARTED AT LEVEL 1", 1, kDim);
            }
            if (achievements_unsaved_) {
                centred(194, "ACHIEVEMENTS ARE NOT BEING SAVED", 1, 0xFF6060);
            }
            centred(h - 36,
                    "PAGE " + std::to_string(first / kAchievementsPerPage + 1) + " OF " +
                        std::to_string(achievement_pages()),
                    1, kText);
            centred(h - 25, "UP/DOWN CHOOSE  LEFT/RIGHT PAGE  ESC BACK", 1, kDim);
            break;
        }
        }
    }

  private:
    static constexpr std::size_t kMainItems = 10;
    static constexpr int kMainTop = 44, kMainStep = 15; // the rows of the main page: where the first is, and the distance between them
    enum class Ask : std::uint8_t { kQuit, kRestore, kNewGame };
    // The question page: it starts on NO, so that Enter twice never does it by accident.
    void ask(Ask what) {
        ask_ = what;
        page_ = Page::kConfirm;
        selected_ = 0;
    }
    // Every setting the menu keeps goes back to its standard value (the ones set below at their declarations). What
    // the program tells the menu (pads, the OpenGL answer, the achievements) stays.
    void restore_defaults() {
        const Menu standard;
        borderless_ = standard.borderless_;
        unlocked_ = standard.unlocked_;
        volume_ = standard.volume_;
        mute_ = standard.mute_;
        filter_ = standard.filter_;
        crt_ = standard.crt_;
        vibration_ = standard.vibration_;
        light_bar_ = standard.light_bar_;
        focus_pause_ = standard.focus_pause_;
        frame_counter_ = standard.frame_counter_;
        sharp_ = standard.sharp_;
    }
    static constexpr std::size_t achievement_pages() {
        return (kAchievementCount + kAchievementsPerPage - 1) / kAchievementsPerPage;
    }
    bool has(std::size_t i) const { return (achievements_.unlocked >> i & 1u) != 0; }
    bool told(std::size_t i) const { return has(i) || !kAchievements[i].hidden; }
    // "N OF M" for an achievement of a lifetime count, else nothing.
    std::string progress_of(std::size_t i) const {
        const AchievementDef &def = kAchievements[i];
        if (def.counter == Counter::kNone) {
            return "";
        }
        const std::uint32_t count = def.counter == Counter::kDots     ? achievements_.dots
                                    : def.counter == Counter::kGhosts ? achievements_.ghosts
                                                                      : achievements_.games;
        return std::to_string(count < def.target ? count : def.target) + " OF " + std::to_string(def.target);
    }
    static constexpr std::size_t kGraphicsItems = 8;
    static constexpr std::size_t kSoundItems = 4;
    static constexpr std::size_t kControlsItems = 6, kKeysItem = 1, kVibrationItem = 2, kLightItem = 3, kSwapItem = 4, kBackItem = 5;
    static constexpr std::size_t kKeysItems = kKeyActions + 2;
    bool offered(std::size_t item) const {
        return item == 0 || (item == kVibrationItem && rumble_) || (item == kLightItem && light_) ||
               (item == kSwapItem && pads_ >= 2) || item == kBackItem ||
               (item == kKeysItem && layout_of(view_) == Device::kKeyboard); // (a pad's buttons are fixed)
    }
    static constexpr Device kViewed[kViewedDevices] = {Device::kKeyboard, Device::kXbox, Device::kDualShock4,
                                                       Device::kDualSense};
    bool open_ = false;
    Ask ask_ = Ask::kQuit;
    Page page_ = Page::kMain;
    std::size_t selected_ = 0;
    bool borderless_ = true; // the default: borderless fullscreen
    bool unlocked_ = true;   // the default: unlocked
    bool save_failed_ = false;
    int volume_ = 10; // master volume in tenths: the default 100 %
    bool mute_ = false;
    int filter_ = 1;                    // the output filter: soft
    int crt_ = 0;                       // the CRT shader: off
    bool crt_available_ = true;         // OpenGL 4.5 is in use
    Device device_ = Device::kKeyboard; // the device used last
    Device view_ = Device::kKeyboard;   // the device the Controls page shows
    int pads_ = 0;                      // pads connected
    int last_place_ = -1;               // the place of the pad pressed last
    bool rumble_ = false;               // a connected pad can rumble
    int vibration_ = 2;                 // heavy
    bool light_ = false;                // a connected pad has a light bar
    int light_bar_ = 2;                 // on
    bool frame_counter_ = false;
    bool sharp_ = false; // Scaling: the default is Fill
    int res_ = -1, window_w_ = 0, window_h_ = 0, desktop_w_ = 0, desktop_h_ = 0;
    bool focus_pause_ = true;
    KeyTable keys_ = default_keys();
    std::string (*namer_)(int) = nullptr;
    bool capturing_ = false;
    std::size_t slot_ = 0;
    std::string note_;
    AchievementProgress achievements_;
    bool achievements_unsaved_ = false;
};

} // namespace pm::app
