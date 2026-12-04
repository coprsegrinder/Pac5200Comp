#pragma once
// What the pads' two rumble motors do while the game is played (Step 66, docs/vibration.md). After each frame of the
// game the program takes a small snapshot of the game's state; the events are found in the changes (a power pellet, a
// ghost eaten, Pac-Man caught, the extra life, a board cleared) and each gives the motors a short effect. The game is
// only read, never written. Effects are counted in frames of the game, so nothing runs on while the game stands still.
// The strengths and lengths are those of the PacAtari8Comp port. Nothing here knows SDL or the `Ram` layout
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
};

// The motors' strengths, 0 to 255: `strong` is the big low motor, `weak` the small high one.
struct Rumble {
    std::uint8_t strong = 0;
    std::uint8_t weak = 0;
    bool operator==(const Rumble &o) const { return strong == o.strong && weak == o.weak; }
    bool operator!=(const Rumble &o) const { return !(*this == o); }
};

enum class HapticEvent : std::uint8_t { kPellet, kGhostEaten, kDeath, kExtraLife, kBoardCleared, kCount };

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
}};

constexpr int kVibrationLevels = 3; // the setting: 0 off, 1 light, 2 heavy
constexpr int kLightPercent = 40;   // light: this much of heavy

// The setting applied to what the effects ask for.
inline Rumble at_level(Rumble r, int level) {
    const int percent = level <= 0 ? 0 : level == 1 ? kLightPercent : 100;
    return {static_cast<std::uint8_t>(r.strong * percent / 100), static_cast<std::uint8_t>(r.weak * percent / 100)};
}

// Which pads rumble: with two, only the one of the player in turn (place 0 is player 1's); a single pad is shared by
// both players and always rumbles.
inline bool pad_rumbles(int place, int player, int connected) { return connected < 2 || place == player; }

class Haptics {
  public:
    // One frame of the game has gone by and this is its state: what the motors do now (before the setting).
    Rumble step(const HapticsSnapshot &now) {
        if (seen_ && previous_.player != now.player) {
            left_ = {}; // what the last player's turn started does not move on to the next one's pad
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

    // The game stands still (the menu, its pause, the title): the effects are forgotten, and so is the last state.
    void rest() {
        left_ = {};
        seen_ = false;
    }

  private:
    void start(HapticEvent event) {
        const std::size_t i = static_cast<std::size_t>(event);
        left_[i] = kHapticEffects[i].frames;
    }
    HapticsSnapshot previous_;
    bool seen_ = false;
    std::array<int, static_cast<std::size_t>(HapticEvent::kCount)> left_{};
};

} // namespace pm::app
