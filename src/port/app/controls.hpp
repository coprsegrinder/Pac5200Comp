#pragma once
// The Controls page (Step 64): which device is in use (keyboard, Xbox pad, DualShock 4, DualSense), what each of its
// keys or buttons does in this program, and the icons the page shows them with. The icons are drawn by the program
// (key caps, the pad's buttons, the D-pad, the stick) with the 5x7 font; nothing here knows SDL, the program tells the
// menu which device was used last (`main.cpp`).
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

#include "canvas.hpp"
#include "keymap.hpp"

namespace pm::app {

// A kind of input device. `kOtherPad` is a pad that is none of the three (it is shown with the Xbox layout).
enum class Device : std::uint8_t { kKeyboard, kXbox, kDualShock4, kDualSense, kOtherPad };

constexpr std::size_t kViewedDevices = 4; // the devices the page can show: keyboard, Xbox, DualShock 4, DualSense

inline const char *device_name(Device d) {
    switch (d) {
    case Device::kKeyboard:
        return "KEYBOARD";
    case Device::kXbox:
        return "XBOX PAD";
    case Device::kDualShock4:
        return "DUALSHOCK 4";
    case Device::kDualSense:
        return "DUALSENSE";
    case Device::kOtherPad:
        break;
    }
    return "GAMEPAD";
}

inline bool is_pad(Device d) { return d != Device::kKeyboard; }

// The layout a device is shown with: another pad is shown as an Xbox pad.
inline Device layout_of(Device d) { return d == Device::kOtherPad ? Device::kXbox : d; }

namespace controls {

enum class Kind : std::uint8_t {
    kText,     // plain words ("OR")
    kKey,      // a key cap with the text on it
    kPill,     // a small pad button named by its text (MENU, VIEW, OPTIONS, SHARE, CREATE)
    kXboxFace, // a round pad button with the letter A, B, X or Y on it
    kCross,    // the PlayStation buttons
    kCircle,
    kSquare,
    kTriangle,
    kDpad,
    kStick,
};

struct Part {
    Kind kind;
    const char *text; // for kText, kKey, kPill and kXboxFace
};

struct Row {
    const char *action;
    std::vector<Part> parts;
};

constexpr int kIcon = 11; // the height of an icon and the width of a round one

inline Part text(const char *t) { return {Kind::kText, t}; }
inline Part key(const char *t) { return {Kind::kKey, t}; }
inline Part pill(const char *t) { return {Kind::kPill, t}; }
inline Part face(const char *t) { return {Kind::kXboxFace, t}; }
inline Part icon(Kind k) { return {k, ""}; }

// What the keys or buttons of `device` do, in this program (`main.cpp` reads the keys, `pads.hpp` says what the pads'
// buttons send).
inline const std::vector<Row> &rows_for(Device device) {
    static const std::vector<Row> keyboard = {
        {"MOVE", {key("UP"), key("DOWN"), key("LEFT"), key("RIGHT")}},
        {"START", {key("ENTER")}},
        {"PAUSE THE GAME", {key("P")}},
        {"RESET", {key("BACKSPACE")}},
        {"1 OR 2 PLAYERS", {key("F2"), key("KEYPAD *")}},
        {"GAME LEVEL", {key("F3"), key("KEYPAD /")}},
        {"KEYPAD 0-9", {key("0"), text("TO"), key("9")}},
        {"THIS MENU", {key("ESC")}},
        {"FULLSCREEN", {key("F11")}},
    }; // (the usual keys, for the tests; the page shows the player's own: `keyboard_rows`)
    static const std::vector<Row> xbox = {
        {"MOVE", {icon(Kind::kDpad), text("OR"), icon(Kind::kStick)}},
        {"START", {pill("MENU")}},
        {"PAUSE THE GAME", {face("X")}},
        {"RESET", {face("Y"), text("HOLD 1 SECOND")}},
        {"1 OR 2 PLAYERS", {pill("LB")}},
        {"GAME LEVEL", {pill("RB")}},
        {"PLAYER 2 MOVES", {text("A SECOND PAD")}},
        {"THIS MENU", {pill("VIEW")}},
        {"IN THE MENU: SELECT", {face("A"), text("OR"), pill("MENU")}},
        {"IN THE MENU: BACK", {face("B"), text("OR"), pill("VIEW")}},
    };
    static const std::vector<Row> dualshock = {
        {"MOVE", {icon(Kind::kDpad), text("OR"), icon(Kind::kStick)}},
        {"START", {pill("OPTIONS")}},
        {"PAUSE THE GAME", {icon(Kind::kSquare)}},
        {"RESET", {icon(Kind::kTriangle), text("HOLD 1 SECOND")}},
        {"1 OR 2 PLAYERS", {pill("L1")}},
        {"GAME LEVEL", {pill("R1")}},
        {"PLAYER 2 MOVES", {text("A SECOND PAD")}},
        {"THIS MENU", {pill("SHARE")}},
        {"IN THE MENU: SELECT", {icon(Kind::kCross), text("OR"), pill("OPTIONS")}},
        {"IN THE MENU: BACK", {icon(Kind::kCircle), text("OR"), pill("SHARE")}},
    };
    static const std::vector<Row> dualsense = {
        {"MOVE", {icon(Kind::kDpad), text("OR"), icon(Kind::kStick)}},
        {"START", {pill("OPTIONS")}},
        {"PAUSE THE GAME", {icon(Kind::kSquare)}},
        {"RESET", {icon(Kind::kTriangle), text("HOLD 1 SECOND")}},
        {"1 OR 2 PLAYERS", {pill("L1")}},
        {"GAME LEVEL", {pill("R1")}},
        {"PLAYER 2 MOVES", {text("A SECOND PAD")}},
        {"THIS MENU", {pill("CREATE")}},
        {"IN THE MENU: SELECT", {icon(Kind::kCross), text("OR"), pill("OPTIONS")}},
        {"IN THE MENU: BACK", {icon(Kind::kCircle), text("OR"), pill("CREATE")}},
    };
    switch (layout_of(device)) {
    case Device::kXbox:
        return xbox;
    case Device::kDualShock4:
        return dualshock;
    case Device::kDualSense:
        return dualsense;
    default:
        break;
    }
    return keyboard;
}

// The keyboard's rows for the keys the player chose: `name` turns a keycode into the words on a key cap. The strings
// live in `storage`, which must outlive the rows. One row for each action (the places in order), the fixed keys last.
template <typename Namer>
inline std::vector<Row> keyboard_rows(const KeyTable &keys, Namer name, std::deque<std::string> &storage) {
    auto cap = [&](int code) {
        storage.push_back(name(code));
        return key(storage.back().c_str());
    };
    auto row_of = [&](const char *action, std::initializer_list<std::size_t> actions) {
        Row row{action, {}};
        for (const std::size_t a : actions) {
            for (const int code : keys[a]) {
                if (code != 0) {
                    row.parts.push_back(cap(code));
                }
            }
        }
        if (row.parts.empty()) {
            row.parts.push_back(text("NONE"));
        }
        return row;
    };
    std::vector<Row> rows;
    Row move = {"MOVE", {}};
    for (std::size_t a = 0; a < 4; ++a) {
        if (keys[a][0] != 0) {
            move.parts.push_back(cap(keys[a][0]));
        }
    }
    Row move2 = {"MOVE (OTHER KEYS)", {}};
    for (std::size_t a = 0; a < 4; ++a) {
        if (keys[a][1] != 0) {
            move2.parts.push_back(cap(keys[a][1]));
        }
    }
    if (move.parts.empty()) {
        move.parts.push_back(text("NONE"));
    }
    rows.push_back(move);
    if (!move2.parts.empty()) {
        rows.push_back(move2);
    }
    rows.push_back(row_of("START", {4}));
    rows.push_back(row_of("PAUSE THE GAME", {5}));
    rows.push_back(row_of("RESET", {6}));
    rows.push_back(row_of("1 OR 2 PLAYERS", {7}));
    rows.push_back(row_of("GAME LEVEL", {8}));
    rows.push_back({"KEYPAD 0-9", {key("0"), text("TO"), key("9")}});
    rows.push_back({"THIS MENU", {key("ESC")}});
    rows.push_back({"FULLSCREEN", {key("F11")}});
    return rows;
}

// The width in pixels of a part drawn by `draw_part`.
inline int part_width(const Part &p) {
    const int chars = static_cast<int>(std::strlen(p.text));
    switch (p.kind) {
    case Kind::kText:
        return chars * font::kAdvance - 1 + 8; // with a margin of 4 on both sides
    case Kind::kKey:
    case Kind::kPill:
        return chars * font::kAdvance - 1 + 8;
    default:
        break;
    }
    return kIcon;
}

namespace detail {

constexpr std::uint32_t kCapFill = 0x2A2A40, kCapEdge = 0xA0A0C0, kDark = 0x20202C, kLight = 0xE0E0F0;

inline void disc(const Canvas &c, int x, int y, int d, std::uint32_t colour) {
    for (int j = 0; j < d; ++j) {
        for (int i = 0; i < d; ++i) {
            const double dx = i + 0.5 - d / 2.0, dy = j + 0.5 - d / 2.0;
            if (dx * dx + dy * dy <= d * d / 4.0) {
                c.put(x + i, y + j, colour);
            }
        }
    }
}

inline void box(const Canvas &c, int x, int y, int w, int h, std::uint32_t edge, std::uint32_t fill) {
    c.fill(x + 1, y, w - 2, h, edge); // the corners cut
    c.fill(x, y + 1, w, h - 2, edge);
    c.fill(x + 1, y + 1, w - 2, h - 2, fill);
}

} // namespace detail

// Draws the part with its top left corner at (x, y) (the text on the same line as the icons at y + 2); returns its
// width.
inline int draw_part(const Canvas &c, int x, int y, const Part &p, std::uint32_t text_colour) {
    using namespace detail;
    const int width = part_width(p);
    switch (p.kind) {
    case Kind::kText:
        c.text(x + 4, y + 2, p.text, 1, text_colour);
        break;
    case Kind::kKey:
        box(c, x, y, width, kIcon, kCapEdge, kCapFill);
        c.text(x + 4, y + 2, p.text, 1, kLight);
        break;
    case Kind::kPill:
        disc(c, x, y, kIcon, kCapEdge); // rounded ends
        disc(c, x + width - kIcon, y, kIcon, kCapEdge);
        c.fill(x + kIcon / 2, y, width - kIcon, kIcon, kCapEdge);
        disc(c, x + 1, y + 1, kIcon - 2, kCapFill);
        disc(c, x + width - kIcon + 1, y + 1, kIcon - 2, kCapFill);
        c.fill(x + kIcon / 2, y + 1, width - kIcon, kIcon - 2, kCapFill);
        c.text(x + 4, y + 2, p.text, 1, kLight);
        break;
    case Kind::kXboxFace: {
        std::uint32_t colour = 0x4CAF50; // A green, B red, X blue, Y yellow
        const char letter = p.text[0];
        colour = letter == 'B' ? 0xE53935 : letter == 'X' ? 0x1E88E5 : letter == 'Y' ? 0xFDD835 : colour;
        disc(c, x, y, kIcon, colour);
        c.glyph(x + 3, y + 2, letter, 1, letter == 'Y' ? kDark : 0xFFFFFF);
        break;
    }
    case Kind::kCross:
    case Kind::kCircle:
    case Kind::kSquare:
    case Kind::kTriangle: {
        disc(c, x, y, kIcon, 0x3A3A4C);
        const int cx = x + kIcon / 2, cy = y + kIcon / 2;
        if (p.kind == Kind::kCross) {
            for (int i = -2; i <= 2; ++i) {
                c.put(cx + i, cy + i, 0x6B9BFF);
                c.put(cx + i, cy - i, 0x6B9BFF);
                c.put(cx + i + 1, cy + i, 0x6B9BFF);
                c.put(cx + i + 1, cy - i, 0x6B9BFF);
            }
        } else if (p.kind == Kind::kCircle) {
            for (int j = -3; j <= 3; ++j) {
                for (int i = -3; i <= 3; ++i) {
                    const int d2 = i * i + j * j;
                    if (d2 <= 10 && d2 >= 5) {
                        c.put(cx + i, cy + j, 0xFF6B6B);
                    }
                }
            }
        } else if (p.kind == Kind::kSquare) {
            for (int i = -3; i <= 3; ++i) {
                c.put(cx + i, cy - 3, 0xFF8AD8);
                c.put(cx + i, cy + 3, 0xFF8AD8);
                c.put(cx - 3, cy + i, 0xFF8AD8);
                c.put(cx + 3, cy + i, 0xFF8AD8);
            }
        } else {
            for (int i = -3; i <= 3; ++i) {
                c.put(cx + i, cy + 3, 0x5CE0A0); // the base
            }
            for (int row = 0; row < 6; ++row) { // the two sides, from the top
                c.put(cx - row / 2, cy - 3 + row, 0x5CE0A0);
                c.put(cx + row / 2, cy - 3 + row, 0x5CE0A0);
            }
        }
        break;
    }
    case Kind::kDpad:
        c.fill(x + 4, y, 3, kIcon, 0xC0C0D0); // the cross of the D-pad
        c.fill(x, y + 4, kIcon, 3, 0xC0C0D0);
        c.fill(x + 5, y + 1, 1, 3, kDark);
        break;
    case Kind::kStick:
        disc(c, x, y, kIcon, 0x808098);
        disc(c, x + 2, y + 2, kIcon - 4, 0x303040);
        break;
    }
    return width;
}

// The width of a row's parts with `gap` pixels between them.
inline int row_width(const Row &r, int gap) {
    int w = 0;
    for (std::size_t i = 0; i < r.parts.size(); ++i) {
        w += part_width(r.parts[i]) + (i > 0 ? gap : 0);
    }
    return w;
}

// Draws the row's parts from (x, y) on; returns the x after the last one.
inline int draw_row_parts(const Canvas &c, int x, int y, const Row &r, int gap, std::uint32_t text_colour) {
    for (std::size_t i = 0; i < r.parts.size(); ++i) {
        x += (i > 0 ? gap : 0) + draw_part(c, x, y, r.parts[i], text_colour);
    }
    return x;
}

} // namespace controls

} // namespace pm::app
