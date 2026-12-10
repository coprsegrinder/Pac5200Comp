#pragma once
// The settings kept between runs (Step 61, docs/saved-settings.md): a text file `save/settings.ini` in the program's
// own folder (nothing is written anywhere else), written at once when a setting changes. A line that is not understood
// leaves the default of that setting, a damaged or empty file leaves all defaults, and none of it ever stops the game
// from starting. Portable (no SDL): the program decides where the file is.
#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>

#include "keymap.hpp"

namespace pm::app {

struct Settings {
    bool borderless = true; // display mode: borderless fullscreen (the default) or a window
    bool unlocked = true;   // FPS: unlocked (the default) or native
    int volume = 10;        // master volume in tenths (0 to 10); the file has it in percent
    bool mute = false;
    int filter = 1;    // output filter: 0 off, 1 soft (the default), 2 warm
    int crt = 0;       // CRT shader (Step 75): 0 off (the default), 1 aperture, 2 zfast, 3 guest advanced
    int vibration = 2; // the pads' rumble: 0 off, 1 light, 2 heavy (the default)
    int light_bar = 2; // a PlayStation pad's light bar: 0 off, 2 on (the default; the full brightness)
    bool pause_on_focus_loss = true; // leaving the window during a game opens the menu
    bool frame_counter = false;      // P11: a readout of the pictures shown each second, top left
    bool sharp = false;              // scaling=sharp|fill (P3)
    // The keys the player chose (C3), as the file words them ("" = not given, "none" = an empty place); `keys_from_text` reads them.
    std::array<std::array<std::string, 2>, kKeyActions> key_text{};
    // Where the window was when it was last a window (position and size of its inside, screen pixels).
    bool window_known = false;
    int window_x = 0, window_y = 0, window_w = 0, window_h = 0;
};

// Whether a saved window can still be reached: the middle of its top edge lies on this screen, low enough for the
// title bar above it to show and high enough above the bottom to take hold of it.
inline bool window_reachable(const Settings &s, int screen_x, int screen_y, int screen_w, int screen_h) {
    const int x = s.window_x + s.window_w / 2, y = s.window_y;
    return s.window_known && x >= screen_x && x < screen_x + screen_w && y >= screen_y + 24 &&
           y < screen_y + screen_h - 40;
}

// Which settings a text really gave (a line that was not understood is not one of them).
struct SettingsGiven {
    bool borderless = false;
    bool unlocked = false;
    bool volume = false;
    bool mute = false;
    bool filter = false;
    bool crt = false;
    bool vibration = false;
    bool light_bar = false;
    bool pause_on_focus_loss = false;
    bool frame_counter = false;
    bool sharp = false;
};

namespace settings_detail {

inline std::string lower_trimmed(const std::string &s) {
    std::size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) {
        ++a;
    }
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) {
        --b;
    }
    std::string out = s.substr(a, b - a);
    for (char &c : out) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return out;
}

// A whole number from -100000 to 100000, and nothing else.
inline bool whole_number(const std::string &s, int &out) {
    std::size_t i = !s.empty() && s[0] == '-' ? 1 : 0;
    if (i >= s.size() || s.size() - i > 6) {
        return false;
    }
    int n = 0;
    for (; i < s.size(); ++i) {
        if (s[i] < '0' || s[i] > '9') {
            return false;
        }
        n = n * 10 + (s[i] - '0');
    }
    if (n > 100000) {
        return false;
    }
    out = s[0] == '-' ? -n : n;
    return true;
}

} // namespace settings_detail

// Reads `text` into `settings` (which holds the defaults, or what is there already). A line is `key=value`; spaces,
// capitals, CR LF, comment lines (`#`, `;`: their key is not one that is known) and unknown keys are fine; a value that
// is not one of the choices is ignored; the last good line of a key wins.
inline SettingsGiven parse_settings(const std::string &text, Settings &settings) {
    SettingsGiven given;
    unsigned window_parts = 0; // the window's place counts only when all four numbers are there
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = text.find('\n', start);
        if (end == std::string::npos) {
            end = text.size();
        }
        const std::string line = text.substr(start, end - start);
        start = end + 1;
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = settings_detail::lower_trimmed(line.substr(0, eq));
        const std::string value = settings_detail::lower_trimmed(line.substr(eq + 1));
        if (key == "window_x" || key == "window_y" || key == "window_w" || key == "window_h") {
            const unsigned part = key == "window_x" ? 0u : key == "window_y" ? 1u : key == "window_w" ? 2u : 3u;
            int *const into[4] = {&settings.window_x, &settings.window_y, &settings.window_w, &settings.window_h};
            if (settings_detail::whole_number(value, *into[part])) {
                window_parts |= 1u << part;
            }
        } else if (key == "display_mode") {
            if (value == "fullscreen" || value == "windowed") {
                settings.borderless = value == "fullscreen";
                given.borderless = true;
            }
        } else if (key == "volume") {
            // 0 to 100 (a number, at most three digits); anything else is not a volume; rounded to a tenth
            bool digits = !value.empty() && value.size() <= 3;
            int number = 0;
            for (const char c : value) {
                digits = digits && c >= '0' && c <= '9';
                number = number * 10 + (c - '0');
            }
            if (digits && number <= 100) {
                settings.volume = (number + 5) / 10;
                given.volume = true;
            }
        } else if (key == "output_filter") {
            if (value == "off" || value == "soft" || value == "warm") {
                settings.filter = value == "off" ? 0 : value == "soft" ? 1 : 2;
                given.filter = true;
            }
        } else if (key == "crt_shader") {
            if (value == "off" || value == "aperture" || value == "zfast" || value == "guest") {
                settings.crt = value == "off" ? 0 : value == "aperture" ? 1 : value == "zfast" ? 2 : 3;
                given.crt = true;
            }
        } else if (key == "vibration") {
            if (value == "off" || value == "light" || value == "heavy") {
                settings.vibration = value == "off" ? 0 : value == "light" ? 1 : 2;
                given.vibration = true;
            }
        } else if (key == "light_bar") {
            if (value == "off" || value == "on" || value == "light" || value == "heavy") { // light, heavy: files of earlier versions
                settings.light_bar = value == "off" ? 0 : 2;
                given.light_bar = true;
            }
        } else if (key.compare(0, 4, "key_") == 0) {
            for (std::size_t a = 0; a < kKeyActions; ++a) {
                for (int slot = 0; slot < 2; ++slot) {
                    if (key == key_setting_name(a, slot) && !value.empty()) {
                        settings.key_text[a][static_cast<std::size_t>(slot)] = value;
                    }
                }
            }
        } else if (key == "scaling") {
            if (value == "sharp" || value == "fill") {
                settings.sharp = value == "sharp";
                given.sharp = true;
            }
        } else if (key == "frame_counter") {
            if (value == "on" || value == "off") {
                settings.frame_counter = value == "on";
                given.frame_counter = true;
            }
        } else if (key == "pause_on_focus_loss") {
            if (value == "on" || value == "off") {
                settings.pause_on_focus_loss = value == "on";
                given.pause_on_focus_loss = true;
            }
        } else if (key == "mute") {
            if (value == "on" || value == "off") {
                settings.mute = value == "on";
                given.mute = true;
            }
        } else if (key == "fps") {
            if (value == "unlocked" || value == "native") {
                settings.unlocked = value == "unlocked";
                given.unlocked = true;
            }
        }
    }
    if (window_parts == 15u && settings.window_w >= 160 && settings.window_h >= 120) {
        settings.window_known = true;
    }
    return given;
}

inline std::string format_settings(const Settings &settings) {
    const std::string window =
        !settings.window_known ? std::string()
                               : "window_x=" + std::to_string(settings.window_x) +
                                     "\nwindow_y=" + std::to_string(settings.window_y) +
                                     "\nwindow_w=" + std::to_string(settings.window_w) +
                                     "\nwindow_h=" + std::to_string(settings.window_h) + "\n";
    std::string keys;
    for (std::size_t a = 0; a < kKeyActions; ++a) {
        for (int slot = 0; slot < 2; ++slot) {
            const std::string &word = settings.key_text[a][static_cast<std::size_t>(slot)];
            if (!word.empty()) {
                keys += key_setting_name(a, slot) + "=" + word + "\n";
            }
        }
    }
    return std::string("version=1\n") + "display_mode=" + (settings.borderless ? "fullscreen" : "windowed") + "\n" +
           "fps=" + (settings.unlocked ? "unlocked" : "native") + "\n" +
           "volume=" + std::to_string(settings.volume * 10) + "\n" + "mute=" + (settings.mute ? "on" : "off") + "\n" +
           "output_filter=" +
           (settings.filter == 0   ? "off"
            : settings.filter == 1 ? "soft"
                                   : "warm") +
           "\n" + "crt_shader=" +
           (settings.crt == 0   ? "off"
            : settings.crt == 1 ? "aperture"
            : settings.crt == 2 ? "zfast"
                                : "guest") +
           "\n" + "vibration=" +
           (settings.vibration == 0   ? "off"
            : settings.vibration == 1 ? "light"
                                      : "heavy") +
           "\n" + "light_bar=" +
           (settings.light_bar == 0 ? "off" : "on") +
           "\n" + "pause_on_focus_loss=" + (settings.pause_on_focus_loss ? "on" : "off") + "\n" + "frame_counter=" + (settings.frame_counter ? "on" : "off") + "\n" + "scaling=" + (settings.sharp ? "sharp" : "fill") + "\n" + keys + window;
}

// The file's text, or false when it cannot be read.
inline bool read_settings_text(const std::string &path, std::string &text) {
    std::FILE *f = std::fopen(path.c_str(), "rb");
    if (f == nullptr) {
        return false;
    }
    char buffer[1024];
    std::size_t n = 0;
    text.clear();
    while ((n = std::fread(buffer, 1, sizeof buffer, f)) > 0 && text.size() < 65536) {
        text.append(buffer, n);
    }
    std::fclose(f);
    return true;
}

// Writes `settings` to `path` (the folder is made when it is missing): through a temporary file and a rename, so that
// a power cut never leaves half a file. False when it could not be done.
inline bool write_settings_file(const std::string &path, const Settings &settings) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path target(path);
    if (target.has_parent_path()) {
        fs::create_directories(target.parent_path(), ec);
        if (ec) {
            return false;
        }
    }
    const std::string temporary = path + ".tmp";
    std::FILE *f = std::fopen(temporary.c_str(), "wb");
    if (f == nullptr) {
        return false;
    }
    const std::string text = format_settings(settings);
    const bool written = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    const bool closed = std::fclose(f) == 0;
    if (!written || !closed) {
        fs::remove(temporary, ec);
        return false;
    }
    fs::rename(temporary, target, ec); // replaces an existing file
    if (ec) {
        fs::remove(temporary, ec);
        return false;
    }
    return true;
}

// Whether a file could be written in the folder of `path` (made when missing): tried with a file that is removed again.
inline bool can_write_settings(const std::string &path) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path target(path);
    if (target.has_parent_path()) {
        fs::create_directories(target.parent_path(), ec);
        if (ec) {
            return false;
        }
    }
    const std::string probe = path + ".probe";
    std::FILE *f = std::fopen(probe.c_str(), "wb");
    if (f == nullptr) {
        return false;
    }
    std::fclose(f);
    fs::remove(probe, ec);
    return true;
}

} // namespace pm::app
