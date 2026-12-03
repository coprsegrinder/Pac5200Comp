#pragma once
// The pause menu of the program (Step 58): Resume, Graphics Options, Sound, Controls, Help, Exit Game. It knows nothing
// of SDL: it is told what was pressed (`Command`) and draws itself into a picture of 0x00RRGGBB pixels, so that
// `tests/test_menu.cpp` can check it. The text is drawn with a 5x7 font of its own (upper case, digits and the usual
// marks), not with the console's.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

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
};

class Menu {
  public:
    enum class Page : std::uint8_t { kMain, kGraphics, kSound, kControls, kTips };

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
    // The output filter: 0 off, 1 soft (the default), 2 warm.
    int filter() const { return filter_; }
    void set_filter(int mode) { filter_ = mode < 0 ? 0 : mode > 2 ? 2 : mode; }
    // Controls: the device used last (the program tells), and the device the Controls page shows (it starts with the
    // one in use; Left and Right show the others).
    Device device() const { return device_; }
    Device view() const { return view_; }
    void set_device(Device d) { device_ = d; }
    void set_view(Device d) { view_ = d; }
    // The program tells how many pads are connected and the place (0 or 1) of the one pressed last, -1 for none: the
    // Controls page offers to swap two pads and says which player's the pressed one is.
    void set_pads(int connected, int last_place) {
        pads_ = connected;
        last_place_ = last_place;
        if (page_ == Page::kControls && pads_ < 2) {
            selected_ = 0; // nothing left to swap
        }
    }
    void set_unlocked(bool on) { unlocked_ = on; }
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
                case 1:
                    page_ = Page::kGraphics;
                    selected_ = 0;
                    break;
                case 2:
                    page_ = Page::kSound;
                    selected_ = 0;
                    break;
                case 3:
                    page_ = Page::kControls;
                    selected_ = 0;
                    view_ = device_; // the page starts with the device in use
                    break;
                case 4:
                    page_ = Page::kTips;
                    selected_ = 0;
                    break;
                default:
                    out.exit = true;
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
                selected_ = 1;
            } else if (selected_ == 0 &&
                       (command == Command::kSelect || command == Command::kLeft || command == Command::kRight)) {
                borderless_ = !borderless_;
                out.display_changed = true;
            } else if (selected_ == 1 &&
                       (command == Command::kSelect || command == Command::kLeft || command == Command::kRight)) {
                unlocked_ = !unlocked_;
            } else if (selected_ == 2 && command == Command::kSelect) {
                page_ = Page::kMain;
                selected_ = 1;
            }
            break;
        case Page::kSound:
            if (command == Command::kUp) {
                selected_ = (selected_ + kSoundItems - 1) % kSoundItems;
            } else if (command == Command::kDown) {
                selected_ = (selected_ + 1) % kSoundItems;
            } else if (command == Command::kBack || (command == Command::kSelect && selected_ == 3)) {
                page_ = Page::kMain;
                selected_ = 2;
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
            // two items: 0 (the page itself: Enter goes back) and, with two pads, 1 (the swap)
            if ((command == Command::kUp || command == Command::kDown) && pads_ >= 2) {
                selected_ = 1 - selected_;
            } else if (command == Command::kSelect && selected_ == 1) {
                out.swap_pads = true;
            } else if (command == Command::kBack || command == Command::kSelect) {
                page_ = Page::kMain;
                selected_ = 3;
            } else if (command == Command::kLeft || command == Command::kRight) { // the other devices, round and round
                std::size_t at = 0;
                for (std::size_t i = 0; i < kViewedDevices; ++i) {
                    at = layout_of(view_) == kViewed[i] ? i : at;
                }
                at = (at + (command == Command::kRight ? 1 : kViewedDevices - 1)) % kViewedDevices;
                view_ = kViewed[at];
            }
            break;
        case Page::kTips:
            if (command == Command::kBack || command == Command::kSelect) {
                page_ = Page::kMain;
                selected_ = 4;
            }
            break;
        }
        return out;
    }

    // Draws the menu over the picture (dimmed).
    void draw(const Canvas &canvas) const {
        if (!open_) {
            return;
        }
        canvas.dim();
        constexpr std::uint32_t kTitle = 0xFFE000, kText = 0xFFFFFF, kSelected = 0xFFE000, kDim = 0xA0A0A0,
                                kPanel = 0x000030, kEdge = 0x4060FF;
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
            centred(26, "PAC-MAN", 3, kTitle);
            centred(52, "PAUSED", 2, kText);
            static const char *items[kMainItems] = {"RESUME", "GRAPHICS OPTIONS", "SOUND", "CONTROLS",
                                                    "HELP",   "EXIT GAME"};
            for (std::size_t i = 0; i < kMainItems; ++i) {
                centred(88 + static_cast<int>(i) * 24, items[i], 2, i == selected_ ? kSelected : kText);
                if (i == selected_) {
                    canvas.text(40, 88 + static_cast<int>(i) * 24, ">", 2, kSelected);
                }
            }
            centred(h - 36, "UP/DOWN CHOOSE   ENTER SELECT   ESC RESUME", 1, kDim);
            break;
        }
        case Page::kGraphics: {
            centred(26, "GRAPHICS OPTIONS", 2, kTitle);
            if (save_failed_) {
                centred(52, "SETTINGS CANNOT BE SAVED (FOLDER NOT WRITABLE)", 1, 0xFF6060);
            }
            const std::string mode =
                std::string("DISPLAY: ") + (borderless_ ? "< BORDERLESS FULLSCREEN >" : "< WINDOWED >");
            centred(80, mode, 1, selected_ == 0 ? kSelected : kText);
            centred(96,
                    borderless_ ? "THE PICTURE FILLS THE SCREEN, KEEPING ITS SHAPE"
                                : "A WINDOW YOU CAN RESIZE BY DRAGGING ITS EDGES",
                    1, kDim);
            centred(108, "F11 SWITCHES AT ANY TIME", 1, kDim);
            const std::string fps = std::string("FPS: ") + (unlocked_ ? "< UNLOCKED >" : "< NATIVE >");
            centred(128, fps, 1, selected_ == 1 ? kSelected : kText);
            centred(144,
                    unlocked_ ? "THE WINDOW'S OWN RATE WITH SMOOTHED SPRITE MOTION"
                              : "59.92 PICTURES A SECOND, AS THE ORIGINAL",
                    1, kDim);
            centred(156, "THE GAME ITSELF ALWAYS RUNS AT ITS OWN RATE", 1, kDim);
            centred(180, "BACK", 2, selected_ == 2 ? kSelected : kText);
            centred(h - 36, "UP/DOWN CHOOSE  LEFT/RIGHT CHANGE  ESC BACK", 1, kDim);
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
            centred(22, std::string("CONTROLS: ") + device_name(view_), 2, kTitle);
            const bool in_use = view_ == device_;
            if (pads_ >= 2 && last_place_ >= 0 && is_pad(device_)) { // also tells two pads of one kind apart
                centred(40, "THE PAD PRESSED LAST IS PLAYER " + std::to_string(last_place_ + 1) + "'S", 1, 0x60FF60);
            } else {
                centred(40, in_use ? "THE DEVICE IN USE NOW" : "NOT IN USE: PRESS ITS KEYS OR BUTTONS TO SWITCH", 1,
                        in_use ? 0x60FF60 : kDim);
            }
            int y = 54;
            for (const controls::Row &r : controls::rows_for(shown)) {
                canvas.text(24, y + 2, r.action, 1, kSelected);
                controls::draw_row_parts(canvas, 152, y, r, 2, kText);
                y += controls::kIcon + 3;
            }
            if (pads_ >= 2) {
                centred(197, selected_ == 1 ? "> SWAP PLAYER 1 AND 2 PADS <" : "SWAP PLAYER 1 AND 2 PADS", 1,
                        selected_ == 1 ? kSelected : kText);
                centred(h - 25, "UP/DOWN: SWAP  LEFT/RIGHT: DEVICES  ESC: BACK", 1, kDim);
            } else {
                centred(197, "SWAP PLAYER 1 AND 2 PADS: NEEDS TWO PADS", 1, 0x606070);
                centred(h - 25, "LEFT/RIGHT: OTHER DEVICES   ESC/ENTER: BACK", 1, kDim);
            }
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
        }
    }

  private:
    static constexpr std::size_t kMainItems = 6;
    static constexpr std::size_t kGraphicsItems = 3;
    static constexpr std::size_t kSoundItems = 4;
    static constexpr Device kViewed[kViewedDevices] = {Device::kKeyboard, Device::kXbox, Device::kDualShock4,
                                                       Device::kDualSense};
    bool open_ = false;
    Page page_ = Page::kMain;
    std::size_t selected_ = 0;
    bool borderless_ = true; // the default: borderless fullscreen
    bool unlocked_ = true;   // the default: unlocked
    bool save_failed_ = false;
    int volume_ = 10; // master volume in tenths: the default 100 %
    bool mute_ = false;
    int filter_ = 1;                    // the output filter: soft
    Device device_ = Device::kKeyboard; // the device used last
    Device view_ = Device::kKeyboard;   // the device the Controls page shows
    int pads_ = 0;                      // pads connected
    int last_place_ = -1;               // the place of the pad pressed last
};

} // namespace pm::app
