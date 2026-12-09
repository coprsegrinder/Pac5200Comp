#pragma once
// What the pads' two rumble motors and the light bar of a PlayStation pad do while the game is played (Steps 66 and
// 67, docs/vibration.md, docs/light-bar.md). After each frame of the
// game the program takes a small snapshot of the game's state; the events are found in the changes (a power pellet, a
// ghost eaten, Pac-Man caught, the extra life, a board cleared; the program adds an achievement earned, Step 71) and
// each gives the motors a short effect. The game is only read, never written. Effects are counted in frames of the
// game, so nothing runs on while the game stands still. The strengths and lengths are those of the PacAtari8Comp port.
// Nothing here knows SDL or the `Ram` layout
// (`main.cpp` fills the snapshot), so that `tests/test_haptics.cpp` can check it.
#include <array>
#include <cstddef>
#include <cstdint>

namespace pm::app {

struct HapticsSnapshot {
    int player = 0;              // whose turn it is
    std::uint8_t pellets = 0;    // the power pellets left for that player, a bit each
    std::array<bool, 4> eaten{}; // each ghost: just eaten (its eyes setting out)
    bool dying = false;          // Pac-Man has been caught
    bool extra_life = false;     // that player has had the extra life
    bool board_cleared = false;  // the last dot is gone
    bool frightened = false;     // a ghost is blue
};

// The motors' strengths, 0 to 255: `strong` is the big low motor, `weak` the small high one.
struct Rumble {
    std::uint8_t strong = 0;
    std::uint8_t weak = 0;
    bool operator==(const Rumble &o) const { return strong == o.strong && weak == o.weak; }
    bool operator!=(const Rumble &o) const { return !(*this == o); }
};

enum class HapticEvent : std::uint8_t { kPellet, kGhostEaten, kDeath, kExtraLife, kBoardCleared, kAchievement, kCount };

struct HapticEffect {
    std::uint8_t strong;
    std::uint8_t weak;
    int frames;
};

constexpr std::array<HapticEffect, static_cast<std::size_t>(HapticEvent::kCount)> kHapticEffects = {{
    {140, 230, 22}, // a power pellet
    {230, 255, 28}, // a ghost eaten
    {255, 255, 80}, // Pac-Man caught
    {180, 230, 36}, // the extra life
    {220, 220, 44}, // the board cleared
    {110, 170, 16}, // an achievement earned
}};

// A DualSense's motors are driven by the program's own report (SDL's "effects" layout, 47 bytes) in the pad's older
// rumble mode at full strength: SDL's own order uses the newer mode on current firmware, which is much lighter than a
// DualShock 4. All zero: the motors stop. Such an order does not run out by itself.
using Ds5Report = std::array<std::uint8_t, 47>;
inline Ds5Report ds5_rumble_report(Rumble r) {
    Ds5Report report{};
    if (r != Rumble()) {
        report[0] = 0x03;     // rumble emulation on, audio haptics off
        report[2] = r.weak;   // the right motor
        report[3] = r.strong; // the left one
    }
    return report;
}

constexpr int kVibrationLevels = 3; // the setting: 0 off, 1 light, 2 heavy
constexpr int kLightPercent = 40;   // light: this much of heavy

// The setting applied to what the effects ask for.
inline Rumble at_level(Rumble r, int level) {
    const int percent = level <= 0 ? 0 : level == 1 ? kLightPercent : 100;
    return {static_cast<std::uint8_t>(r.strong * percent / 100), static_cast<std::uint8_t>(r.weak * percent / 100)};
}

// Which pads rumble: with two, only the one of the player in turn (place 0 is player 1's); a single pad is shared by
// both players and always rumbles. `keyboard_first`: a two-player game the keyboard started, so it is player 1 and both
// pads are player 2's.
inline bool pad_rumbles(int place, int player, int connected, bool keyboard_first = false) {
    return connected < 2 || (keyboard_first ? player == 1 : place == player);
}

// The light bar's colour.
struct Colour {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    bool operator==(const Colour &o) const { return r == o.r && g == o.g && b == o.b; }
    bool operator!=(const Colour &o) const { return !(*this == o); }
};

constexpr Colour kLightYellow = {255, 190, 0};  // Pac-Man: in play and on the title screen
constexpr Colour kLightBlue = {20, 50, 255};    // while a ghost is blue
constexpr Colour kLightWhite = {255, 255, 255}; // the flash of a ghost eaten
constexpr Colour kLightPaused = {70, 55, 0};    // the menu or the game's pause
constexpr Colour kLightAtExit = {0, 0, 64};     // left behind when the program ends
constexpr int kLightFlashFrames = 12;           // of the white flash
constexpr int kLightRedFadeFrames = 30;         // the last of a death's red, turning back to yellow
constexpr Colour kLightGold = {255, 170, 0};    // an achievement earned: gold and a lighter gold in turn
constexpr Colour kLightPaleGold = {255, 230, 120};
constexpr int kLightGoldFrames = 90; // 1.5 s
constexpr int kLightGoldBlink = 8;   // frames of each of the two
constexpr int kLightBarPercent = 35; // "light": this much of the brightness

// The Light Bar setting (0 off, 2 on; 1 only from a caller that wants a dimmer bar) applied to a colour.
inline Colour at_level(Colour c, int level) {
    const int percent = level <= 0 ? 0 : level == 1 ? kLightBarPercent : 100;
    return {static_cast<std::uint8_t>(c.r * percent / 100), static_cast<std::uint8_t>(c.g * percent / 100),
            static_cast<std::uint8_t>(c.b * percent / 100)};
}

enum class Standing : std::uint8_t { kMenu, kTitle, kPlaying, kGamePaused };

// What the light bar of the pad in `place` shows, before the setting. `game` is `Haptics::colour()`. In a game with two
// pads that of the player who waits is dark; in the menu both are lit dimly.
inline Colour pad_colour(Standing standing, Colour game, int place, int player, int connected,
                         bool keyboard_first = false) {
    if (standing == Standing::kMenu) {
        return kLightPaused;
    }
    if (standing == Standing::kTitle) {
        return kLightYellow;
    }
    if (!pad_rumbles(place, player, connected, keyboard_first)) {
        return Colour();
    }
    return standing == Standing::kGamePaused ? kLightPaused : game;
}

class Haptics {
  public:
    // One frame of the game has gone by and this is its state: what the motors do now (before the setting).
    Rumble step(const HapticsSnapshot &now) {
        if (seen_ && previous_.player != now.player) {
            left_ = {}; // what the last player's turn started does not move on to the next one's pad
            flash_ = 0;
            dying_ = 0;
            gold_ = 0;
        }
        if (seen_ && previous_.player == now.player) { // a change of turn is not an event
            if ((previous_.pellets & ~now.pellets) != 0) {
                start(HapticEvent::kPellet);
            }
            for (std::size_t i = 0; i < now.eaten.size(); ++i) {
                if (now.eaten[i] && !previous_.eaten[i]) {
                    start(HapticEvent::kGhostEaten);
                }
            }
            if (now.dying && !previous_.dying) {
                start(HapticEvent::kDeath);
            }
            if (now.extra_life && !previous_.extra_life) {
                start(HapticEvent::kExtraLife);
            }
            if (now.board_cleared && !previous_.board_cleared) {
                start(HapticEvent::kBoardCleared);
            }
        }
        previous_ = now;
        seen_ = true;
        // the light bar: the red of a death (held, then fading back to yellow), else the gold of an achievement (it
        // waits behind a death), else the white of a ghost eaten, else blue while a ghost is, else yellow
        if (dying_ > 0) {
            const int k = dying_ >= kLightRedFadeFrames ? 255 : dying_ * 255 / kLightRedFadeFrames;
            colour_ = {255, static_cast<std::uint8_t>(kLightYellow.g * (255 - k) / 255), 0};
        } else if (gold_ > 0) {
            colour_ = (gold_ / kLightGoldBlink) % 2 != 0 ? kLightPaleGold : kLightGold;
            --gold_;
        } else if (flash_ > 0) {
            colour_ = kLightWhite;
        } else {
            colour_ = now.frightened ? kLightBlue : kLightYellow;
        }
        dying_ -= dying_ > 0 ? 1 : 0;
        flash_ -= flash_ > 0 ? 1 : 0;
        Rumble out;
        for (std::size_t i = 0; i < left_.size(); ++i) { // the strongest of what runs, motor by motor
            if (left_[i] == 0) {
                continue;
            }
            const HapticEffect &e = kHapticEffects[i];
            const int tail = e.frames / 4; // full, then falling over the last quarter
            const int share = left_[i] > tail ? 256 : left_[i] * 256 / tail;
            const int strong = e.strong * share / 256, weak = e.weak * share / 256;
            out.strong = strong > out.strong ? static_cast<std::uint8_t>(strong) : out.strong;
            out.weak = weak > out.weak ? static_cast<std::uint8_t>(weak) : out.weak;
            --left_[i];
        }
        return out;
    }

    // An achievement was earned: one short pulse, and gold on the light bar from the next `step` on.
    void achievement() {
        start(HapticEvent::kAchievement);
        gold_ = kLightGoldFrames;
    }

    // The light bar's colour after the last `step` (before the setting).
    Colour colour() const { return colour_; }

    // The game stands still (the menu, its pause, the title): the effects are forgotten, and so is the last state.
    void rest() {
        left_ = {};
        seen_ = false;
        flash_ = 0;
        dying_ = 0;
        gold_ = 0;
        colour_ = kLightYellow;
    }

  private:
    void start(HapticEvent event) {
        const std::size_t i = static_cast<std::size_t>(event);
        left_[i] = kHapticEffects[i].frames;
        flash_ = event == HapticEvent::kGhostEaten ? kLightFlashFrames : flash_;
        dying_ = event == HapticEvent::kDeath ? kHapticEffects[i].frames : dying_;
    }
    HapticsSnapshot previous_;
    bool seen_ = false;
    int flash_ = 0; // frames of the white flash left
    int dying_ = 0; // frames of the red left
    int gold_ = 0;  // frames of the gold left
    Colour colour_ = kLightYellow;
    std::array<int, static_cast<std::size_t>(HapticEvent::kCount)> left_{};
};

} // namespace pm::app
