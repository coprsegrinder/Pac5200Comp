#pragma once
// The gamepads (Step 65): up to two of them, what their buttons mean to the game, and what a held button may not do.
// Nothing here knows SDL (`main.cpp` turns SDL's events into these calls), so that `tests/test_pads.cpp` can check it.
//
//   * Both pads send the same keypad keys: START, `*` (LB/L1), `#` (RB/R1), PAUSE (X/Square), RESET (Y/Triangle, held
//     for a second so that it is not pressed by accident).
//   * The first pad's stick is player 1's and the second pad's is player 2's; with both connected, player 2 is not
//   moved
//     by player 1's pad or keys. A pad that is the only one connected is the first stick, whichever place it has (and
//     the first stick then serves both players).
//   * The two places can be exchanged (`swap_places`, the Controls page): each pad takes what it holds with it.
//   * Whoever pressed START is player 1 (`route`): a pad by taking the first place, the keyboard by keeping the pads
//     away from player 1 in a two-player game.
//   * A button or direction held while the menu closes does nothing in the game until it is let go (`hold_off`).
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "pm/hw/controls.hpp"

namespace pm::app {

enum class PadInput : std::uint8_t {
    kDpadUp,
    kDpadDown,
    kDpadLeft,
    kDpadRight,
    kStickUp,
    kStickDown,
    kStickLeft,
    kStickRight,
    kStart,   // Menu / Options
    kPause,   // X / Square
    kPlayers, // LB / L1: the keypad's `*`
    kLevel,   // RB / R1: the keypad's `#`
    kReset,   // Y / Triangle
    kCount
};

class Pads {
  public:
    static constexpr int kPlaces = 2;
    static constexpr int kResetHoldFrames = 60; // one second at the game's rate
    static constexpr std::uint8_t kNone = 0xFF; // no key
    static constexpr int kDeadZone = 12000;     // of a stick's 32,767

    // A pad of this identity was plugged in: its place (0 or 1), or -1 when both places are taken or it is there
    // already.
    int connect(int id) {
        if (place_of(id) >= 0) {
            return -1;
        }
        for (int i = 0; i < kPlaces; ++i) {
            if (!place_[i].used) {
                place_[i] = Place();
                place_[i].used = true;
                place_[i].id = id;
                return i;
            }
        }
        return -1;
    }

    // Unplugged: everything it held is let go; the other pad keeps its place. Returns the place it had, or -1.
    int disconnect(int id) {
        const int at = place_of(id);
        if (at >= 0) {
            place_[at] = Place();
        }
        return at;
    }

    // Player 1's pad becomes player 2's and the other way round; only with two pads. Returns whether it was done.
    bool swap_places() {
        if (connected() != kPlaces) {
            return false;
        }
        std::swap(place_[0], place_[1]);
        return true;
    }

    int place_of(int id) const {
        for (int i = 0; i < kPlaces; ++i) {
            if (place_[i].used && place_[i].id == id) {
                return i;
            }
        }
        return -1;
    }

    int connected() const { return (place_[0].used ? 1 : 0) + (place_[1].used ? 1 : 0); }

    // A button or direction of the pad in `place` is down or up. `in_game` is false while the menu is open: the state
    // is followed but no key is sent. Returns the keypad key a new press sends to the game, or `kNone`.
    std::uint8_t set(int place, PadInput input, bool down, bool in_game) {
        if (place < 0 || place >= kPlaces) {
            return kNone;
        }
        Place &p = place_[place];
        const std::size_t i = static_cast<std::size_t>(input);
        const bool pressed = down && !p.held[i];
        p.held[i] = down;
        if (!down) {
            p.blocked[i] = false;
            if (input == PadInput::kReset) {
                p.reset_frames = 0;
            }
        }
        if (!pressed || !in_game) {
            return kNone;
        }
        switch (input) {
        case PadInput::kStart:
            return 0x0C;
        case PadInput::kPause:
            return 0x0D;
        case PadInput::kPlayers:
            return 0x0A;
        case PadInput::kLevel:
            return 0x0B;
        default:
            return kNone; // directions are the stick; RESET waits for `tick`
        }
    }

    // One frame of the game has gone by: RESET once its button has been held for a second (once for each press).
    std::uint8_t tick() {
        std::uint8_t key = kNone;
        for (Place &p : place_) {
            if (active(p, PadInput::kReset) && p.reset_frames < kResetHoldFrames &&
                ++p.reset_frames == kResetHoldFrames) {
                key = 0x0E;
            }
        }
        return key;
    }

    // The menu has closed: what is held now does nothing until it is let go.
    void hold_off() {
        for (Place &p : place_) {
            p.blocked = p.held;
            p.reset_frames = 0;
        }
    }

    // The stick of the first (`player` 0) or second (`player` 1) controller port as the pads hold it.
    pm::hw::Stick stick(int player) const {
        int place = player;
        if (connected() == 1) {
            if (player != 0) {
                return pm::hw::Stick();
            }
            place = place_[0].used ? 0 : 1;
        }
        pm::hw::Stick s;
        if (place < 0 || place >= kPlaces) {
            return s;
        }
        const Place &p = place_[place];
        s.up = active(p, PadInput::kDpadUp) || active(p, PadInput::kStickUp);
        s.down = active(p, PadInput::kDpadDown) || active(p, PadInput::kStickDown);
        s.left = active(p, PadInput::kDpadLeft) || active(p, PadInput::kStickLeft);
        s.right = active(p, PadInput::kDpadRight) || active(p, PadInput::kStickRight);
        return s;
    }

  private:
    using Inputs = std::array<bool, static_cast<std::size_t>(PadInput::kCount)>;
    struct Place {
        bool used = false;
        int id = 0;
        Inputs held{};
        Inputs blocked{};
        int reset_frames = 0;
    };
    static bool active(const Place &p, PadInput input) {
        const std::size_t i = static_cast<std::size_t>(input);
        return p.held[i] && !p.blocked[i];
    }
    Place place_[kPlaces];
};

// Two sticks together: a direction either holds.
inline pm::hw::Stick either(const pm::hw::Stick &a, const pm::hw::Stick &b) {
    return {a.left || b.left, a.right || b.right, a.up || b.up, a.down || b.down};
}

// Who pressed the START of the game being played (unknown: nobody did, or that pad is gone).
enum class Starter : std::uint8_t { kUnknown, kKeyboard, kPad };

// What the two controller ports are given (`second` goes through `pm::hw::second_port` with `share`).
struct Sticks {
    pm::hw::Stick first;
    pm::hw::Stick second;
    bool share = true;
};

// `keys` and `keys2` are the keyboard's two sticks, `pad1` and `pad2` those of `Pads::stick`. In a two-player game the
// starter is player 1:
//   * the keyboard with pads connected: the pads do not move player 1; every pad moves player 2, and so do the keys;
//   * a single pad (it has the first place): the keys do not move player 1; player 2 is moved by the pad or the keys.
// Otherwise: the first stick is the keys and pad 1, the second `keys2` and pad 2, and with fewer than two pads the first
// serves both players.
inline Sticks route(Starter starter, bool two_players, int connected, const pm::hw::Stick &keys,
                    const pm::hw::Stick &keys2, const pm::hw::Stick &pad1, const pm::hw::Stick &pad2) {
    if (two_players && starter == Starter::kKeyboard && connected > 0) {
        return {keys, either(either(keys, keys2), either(pad1, pad2)), false};
    }
    if (two_players && starter == Starter::kPad && connected == 1) {
        return {pad1, either(either(keys, keys2), pad1), false};
    }
    return {either(keys, pad1), either(keys2, pad2), connected < Pads::kPlaces};
}

} // namespace pm::app
