#pragma once
// The pause menu of the program (Step 58): Resume, Graphics Options, Help, Exit Game. It knows nothing of SDL: it is
// told what was pressed (`Command`) and draws itself into a picture of 0x00RRGGBB pixels, so that `tests/test_menu.cpp`
// can check it. The text is drawn with a 5x7 font of its own (upper case, digits and the usual marks), not with the
// console's.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace pm::app {

enum class Command : std::uint8_t { kNone, kUp, kDown, kLeft, kRight, kSelect, kBack };

// What the program must do after a command.
struct Outcome {
    bool resume = false;          // close the menu and go on with the game
    bool exit = false;            // end the program
    bool display_changed = false; // `Menu::borderless()` changed: apply it to the window
};

namespace font {

// 5x7 glyphs, one byte a row, bit 4 the leftmost column.
struct Glyph {
    char c;
    std::uint8_t rows[7];
};

inline const Glyph *glyphs(std::size_t &count) {
    static const Glyph table[] = {
        {'A', {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}}, {'B', {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}},
        {'C', {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}}, {'D', {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E}},
        {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}}, {'F', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}},
        {'G', {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}}, {'H', {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
        {'I', {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}}, {'J', {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}},
        {'K', {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}}, {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}},
        {'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}}, {'N', {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}},
        {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}}, {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
        {'Q', {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}}, {'R', {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}},
        {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}}, {'T', {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
        {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}}, {'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}},
        {'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A}}, {'X', {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}},
        {'Y', {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}}, {'Z', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}},
        {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}}, {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
        {'2', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}}, {'3', {0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E}},
        {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}}, {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
        {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}}, {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
        {'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}}, {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
        {'.', {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04}}, {',', {0x00, 0x00, 0x00, 0x00, 0x04, 0x04, 0x08}},
        {';', {0x00, 0x04, 0x00, 0x00, 0x04, 0x04, 0x08}}, {':', {0x00, 0x04, 0x00, 0x00, 0x00, 0x04, 0x00}},
        {'-', {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}}, {'/', {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10}},
        {'(', {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02}}, {')', {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08}},
        {'!', {0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04}}, {'?', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04}},
        {'*', {0x00, 0x04, 0x15, 0x0E, 0x15, 0x04, 0x00}}, {'+', {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00}},
        {'=', {0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00}}, {'<', {0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02}},
        {'>', {0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08}}, {'#', {0x0A, 0x0A, 0x1F, 0x0A, 0x1F, 0x0A, 0x0A}},
        {'%', {0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03}}, {'\'', {0x04, 0x04, 0x08, 0x00, 0x00, 0x00, 0x00}},
        {'_', {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F}}, {' ', {0, 0, 0, 0, 0, 0, 0}},
    };
    count = sizeof table / sizeof table[0];
    return table;
}

inline const Glyph *find(char c) {
    if (c >= 'a' && c <= 'z') {
        c = static_cast<char>(c - 'a' + 'A');
    }
    std::size_t n = 0;
    const Glyph *g = glyphs(n);
    for (std::size_t i = 0; i < n; ++i) {
        if (g[i].c == c) {
            return &g[i];
        }
    }
    return nullptr; // drawn as a box
}

constexpr int kAdvance = 6;
constexpr int kLineHeight = 9;

} // namespace font

// A picture of 0x00RRGGBB pixels the menu draws into.
struct Canvas {
    std::uint32_t *pixels = nullptr;
    int width = 0;
    int height = 0;

    void put(int x, int y, std::uint32_t colour) const {
        if (x >= 0 && y >= 0 && x < width && y < height) {
            pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)] =
                colour;
        }
    }
    void fill(int x, int y, int w, int h, std::uint32_t colour) const {
        for (int j = 0; j < h; ++j) {
            for (int i = 0; i < w; ++i) {
                put(x + i, y + j, colour);
            }
        }
    }
    // One character at `scale` times the size of the font; its top left corner at (x, y).
    void glyph(int x, int y, char c, int scale, std::uint32_t colour) const {
        const font::Glyph *g = font::find(c);
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                const bool on = g != nullptr ? ((g->rows[row] >> (4 - col)) & 1) != 0
                                             : (row == 0 || row == 6 || col == 0 || col == 4);
                if (on) {
                    fill(x + col * scale, y + row * scale, scale, scale, colour);
                }
            }
        }
    }
    void text(int x, int y, const std::string &s, int scale, std::uint32_t colour) const {
        for (std::size_t i = 0; i < s.size(); ++i) {
            glyph(x + static_cast<int>(i) * font::kAdvance * scale, y, s[i], scale, colour);
        }
    }
    // The picture darkened to a third (what is behind the menu).
    void dim() const {
        for (std::size_t i = 0; i < static_cast<std::size_t>(width) * static_cast<std::size_t>(height); ++i) {
            const std::uint32_t p = pixels[i];
            pixels[i] = ((p >> 16 & 0xFF) / 3) << 16 | ((p >> 8 & 0xFF) / 3) << 8 | (p & 0xFF) / 3;
        }
    }
};

// Words of `text` in lines of at most `columns` characters.
inline std::vector<std::string> wrap(const std::string &text, std::size_t columns) {
    std::vector<std::string> lines;
    std::string line, word;
    const auto flush_word = [&]() {
        if (word.empty()) {
            return;
        }
        if (!line.empty() && line.size() + 1 + word.size() > columns) {
            lines.push_back(line);
            line.clear();
        }
        line += (line.empty() ? "" : " ") + word;
        word.clear();
    };
    for (char c : text) {
        if (c == ' ') {
            flush_word();
        } else {
            word += c;
        }
    }
    flush_word();
    if (!line.empty()) {
        lines.push_back(line);
    }
    return lines;
}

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
        case Page::kTips:
            if (command == Command::kBack || command == Command::kSelect) {
                page_ = Page::kMain;
                selected_ = 3;
            } else if (command == Command::kLeft || command == Command::kRight || command == Command::kUp ||
                       command == Command::kDown) {
                page_ = page_ == Page::kControls ? Page::kTips : Page::kControls;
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
            static const char *items[kMainItems] = {"RESUME", "GRAPHICS OPTIONS", "SOUND", "HELP", "EXIT GAME"};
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
            centred(22, "HELP: CONTROLS", 2, kTitle);
            static const char *rows[][2] = {
                {"MOVE", "ARROW KEYS OR W A S D"},
                {"START", "ENTER"},
                {"PAUSE THE GAME", "P"},
                {"RESET", "BACKSPACE"},
                {"1 OR 2 PLAYERS", "* (F2 OR KEYPAD *)"},
                {"GAME LEVEL", "# (F3 OR KEYPAD /)"},
                {"PLAYER 2 MOVES", "I J K L OR THE SAME STICK"},
                {"KEYPAD 0-9", "THE DIGIT KEYS"},
                {"GAMEPAD", "D-PAD/LEFT STICK, START"},
                {"THIS MENU", "ESCAPE"},
                {"FULLSCREEN", "F11 (SWITCHES FULLSCREEN/WINDOW)"},
            };
            int y = 50;
            for (const auto &r : rows) {
                canvas.text(24, y, r[0], 1, kSelected);
                canvas.text(130, y, r[1], 1, kText);
                y += font::kLineHeight + 3;
            }
            centred(h - 36, "LEFT/RIGHT: TIPS   ESC/ENTER: BACK", 1, kDim);
            break;
        }
        case Page::kTips: {
            centred(22, "HELP: TIPS", 2, kTitle);
            static const char *tips[] = {
                "ON THE TITLE SCREEN PRESS * FOR TWO PLAYERS AND # TO PICK THE START LEVEL, THEN ENTER TO START.",
                "TWO PLAYERS TAKE TURNS ON ONE STICK; PLAYER 2 CAN USE I J K L.",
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
            centred(h - 36, "LEFT/RIGHT: CONTROLS   ESC/ENTER: BACK", 1, kDim);
            break;
        }
        }
    }

  private:
    static constexpr std::size_t kMainItems = 5;
    static constexpr std::size_t kGraphicsItems = 3;
    static constexpr std::size_t kSoundItems = 4;
    bool open_ = false;
    Page page_ = Page::kMain;
    std::size_t selected_ = 0;
    bool borderless_ = true; // the default: borderless fullscreen
    bool unlocked_ = true;   // the default: unlocked
    bool save_failed_ = false;
    int volume_ = 10; // master volume in tenths: the default 100 %
    bool mute_ = false;
    int filter_ = 1; // the output filter: soft
};

} // namespace pm::app
