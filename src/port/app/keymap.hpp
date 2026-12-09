#pragma once
// Which keys do what (C3): every game action has two places for a key. Portable (no SDL): a key is its SDL keycode as a
// number, 0 for none; the program turns names into numbers and back (`main.cpp`). The menu keeps the table, the
// Controls page and the Change keys page show and change it, and `main.cpp` reads the keyboard through it.
// The keypad digits 0 to 9, Esc (the menu), F11 (full screen) and the menu's own keys are not part of it.
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace pm::app {

enum class KeyAction : std::uint8_t { kUp, kDown, kLeft, kRight, kStart, kPause, kReset, kPlayers, kLevel };
constexpr std::size_t kKeyActions = 9;
using KeyTable = std::array<std::array<int, 2>, kKeyActions>;

// The keycodes below are SDL's (SDLK_*): main.cpp checks that with static_asserts.
namespace kc {
constexpr int kUp = 0x40000052, kDown = 0x40000051, kLeft = 0x40000050, kRight = 0x4000004F, kReturn = 13,
              kKpEnter = 0x40000058, kBackspace = 8, kF2 = 0x4000003B, kF3 = 0x4000003C, kF11 = 0x40000044,
              kKpMultiply = 0x40000055, kKpDivide = 0x40000054, kEscape = 27, kDelete = 127;
} // namespace kc

// The usual keys: arrows and WASD, Enter, P, Backspace, F2 or keypad * (1 or 2 players), F3 or keypad / (game level).
inline KeyTable default_keys() {
    return {{{kc::kUp, 'w'},
             {kc::kDown, 's'},
             {kc::kLeft, 'a'},
             {kc::kRight, 'd'},
             {kc::kReturn, kc::kKpEnter},
             {'p', 0},
             {kc::kBackspace, 0},
             {kc::kF2, kc::kKpMultiply},
             {kc::kF3, kc::kKpDivide}}};
}

// The words on a key cap for a keycode when the program has no better namer (the tests, the pictures): the usual keys.
inline std::string default_key_name(int code) {
    if (code >= 'a' && code <= 'z') {
        return std::string(1, static_cast<char>(code - 'a' + 'A'));
    }
    if (code >= '0' && code <= '9') {
        return std::string(1, static_cast<char>(code));
    }
    switch (code) {
    case kc::kUp: return "UP";
    case kc::kDown: return "DOWN";
    case kc::kLeft: return "LEFT";
    case kc::kRight: return "RIGHT";
    case kc::kReturn: return "ENTER";
    case kc::kKpEnter: return "KP ENTER";
    case kc::kBackspace: return "BACKSPACE";
    case kc::kF2: return "F2";
    case kc::kF3: return "F3";
    case kc::kKpMultiply: return "KEYPAD *";
    case kc::kKpDivide: return "KEYPAD /";
    case kc::kEscape: return "ESC";
    case kc::kF11: return "F11";
    case kc::kDelete: return "DELETE";
    default: return "KEY " + std::to_string(code);
    }
}

inline const char *action_title(std::size_t action) {
    static const char *const names[kKeyActions] = {"UP",    "DOWN",           "LEFT",           "RIGHT",
                                                   "START", "PAUSE THE GAME", "RESET",          "1 OR 2 PLAYERS",
                                                   "GAME LEVEL"};
    return action < kKeyActions ? names[action] : "";
}

// The keycode a game action sends to the console: the keypad code of the 5200 (START is #12, and so on); 0xFF for
// the four directions, which are not keypad keys.
inline std::uint8_t keypad_code_of(std::size_t action) {
    static const std::uint8_t codes[kKeyActions] = {0xFF, 0xFF, 0xFF, 0xFF, 0x0C, 0x0D, 0x0E, 0x0A, 0x0B};
    return action < kKeyActions ? codes[action] : 0xFF;
}

// Esc opens the menu, F11 is the full screen and Delete empties a place on the Change keys page: they keep their jobs.
inline bool reserved_key(int code) { return code == kc::kEscape || code == kc::kF11 || code == kc::kDelete; }

// Gives `code` to a place. A key that is already used changes places with the old key of this place (so nothing is
// bound twice or left unbound by accident); 0 empties the place; a reserved key is refused (false).
inline bool bind_key(KeyTable &keys, std::size_t action, int slot, int code) {
    if (action >= kKeyActions || slot < 0 || slot > 1 || (code != 0 && reserved_key(code))) {
        return false;
    }
    int &place = keys[action][static_cast<std::size_t>(slot)];
    if (code != 0) {
        for (auto &row : keys) {
            for (int &other : row) {
                if (&other != &place && other == code) {
                    other = place;
                }
            }
        }
    }
    place = code;
    return true;
}

// The name of a place in settings.ini: key_up, key_up2, key_start ...
inline std::string key_setting_name(std::size_t action, int slot) {
    static const char *const names[kKeyActions] = {"up",    "down",  "left",    "right", "start",
                                                   "pause", "reset", "players", "level"};
    return std::string("key_") + names[action] + (slot == 1 ? "2" : "");
}

// The table out of the file's words (`text[action][slot]`, "" for a place the file does not give, "none" for an empty
// one) and a function that turns a name into a keycode (0 for a name it does not know). Any unreadable, reserved or
// doubled key gives the usual keys; a table the file does not give at all is the usual one.
template <typename FromName> KeyTable keys_from_text(const std::array<std::array<std::string, 2>, kKeyActions> &text, FromName from_name) {
    const KeyTable usual = default_keys();
    KeyTable keys{};
    bool any = false;
    std::array<int, kKeyActions * 2> used{};
    std::size_t count = 0;
    for (std::size_t a = 0; a < kKeyActions; ++a) {
        for (std::size_t s = 0; s < 2; ++s) {
            const std::string &word = text[a][s];
            int code = usual[a][s];
            if (!word.empty()) {
                any = true;
                code = word == "none" ? 0 : from_name(word);
                if (word != "none" && (code == 0 || reserved_key(code))) {
                    return usual;
                }
            }
            for (std::size_t i = 0; code != 0 && i < count; ++i) {
                if (used[i] == code) {
                    return usual;
                }
            }
            if (code != 0) {
                used[count++] = code;
            }
            keys[a][s] = code;
        }
    }
    return any ? keys : usual;
}

} // namespace pm::app
