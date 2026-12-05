#pragma once
// The notice of an achievement earned (Step 71, docs/achievements.md section 6): a box drawn into the game's own
// picture, at its top left, for 4.5 seconds (faded in and out); several at once wait their turn. It is part of the
// picture, not a window of its own: the reference port found that a window over a fullscreen picture was never seen.
// Its time is counted in frames of the game, so it stands still while the menu is open. Nothing here knows SDL.
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "achievements.hpp"
#include "canvas.hpp"

namespace pm::app {

class Toasts {
  public:
    static constexpr int kFrames = 270; // 4.5 seconds
    static constexpr int kFadeIn = 9, kFadeOut = 36;
    static constexpr int kLeft = 8, kTop = 8, kBoxHeight = 35; // in pixels of the machine's picture
    static constexpr int kOpacity = 240;                       // of 255, when not fading

    void push(Achievement a) { waiting_.push_back(a); }

    // One frame of the game has gone by. True when a notice appears with it.
    bool tick() {
        if (showing_ && ++age_ >= kFrames) {
            showing_ = false;
        }
        if (showing_ || waiting_.empty()) {
            return false;
        }
        current_ = waiting_.front();
        waiting_.pop_front();
        showing_ = true;
        age_ = 0;
        return true;
    }

    bool showing() const { return showing_; }
    Achievement current() const { return current_; }
    int age() const { return age_; }

    // How much of the box is seen, 0 to 255.
    int alpha() const {
        if (!showing_) {
            return 0;
        }
        if (age_ < kFadeIn) {
            return kOpacity * (age_ + 1) / kFadeIn;
        }
        const int left = kFrames - age_;
        return left < kFadeOut ? kOpacity * left / kFadeOut : kOpacity;
    }

    static int box_width(Achievement a) {
        const AchievementDef &def = kAchievements[static_cast<std::size_t>(a)];
        std::size_t longest = std::string(kTitle).size();
        longest = std::string(def.name).size() > longest ? std::string(def.name).size() : longest;
        longest = std::string(def.desc).size() > longest ? std::string(def.desc).size() : longest;
        return kTextLeft + static_cast<int>(longest) * font::kAdvance + 6;
    }

    // Draws the notice over a picture that is `scale` times the machine's. False when there is none.
    bool draw(const Canvas &canvas, int scale) const {
        if (!showing_) {
            return false;
        }
        const AchievementDef &def = kAchievements[static_cast<std::size_t>(current_)];
        const int w = box_width(current_);
        std::vector<std::uint32_t> pixels(static_cast<std::size_t>(w) * kBoxHeight, kDark);
        const Canvas box = {pixels.data(), w, kBoxHeight};
        box.fill(0, 0, w, 1, kGold);
        box.fill(0, kBoxHeight - 1, w, 1, kGold);
        box.fill(0, 0, 1, kBoxHeight, kGold);
        box.fill(w - 1, 0, 1, kBoxHeight, kGold);
        static const char *cup[12] = {
            "############", ".##########.", ".##########.", ".##########.", "..########..", "...######...",
            "....####....", ".....##.....", ".....##.....", "....####....", "...######...", "...######...",
        };
        for (int y = 0; y < 12; ++y) {
            for (int x = 0; x < 12; ++x) {
                if (cup[y][x] == '#') {
                    box.put(6 + x, 11 + y, y < 4 ? 0xFFE15A : 0xFFBE14);
                }
            }
        }
        box.text(kTextLeft, 4, kTitle, 1, kGold);
        box.text(kTextLeft, 14, def.name, 1, 0xFFFFFF);
        box.text(kTextLeft, 24, def.desc, 1, 0xAAAAAA);

        const std::uint32_t a = static_cast<std::uint32_t>(alpha());
        for (int y = 0; y < kBoxHeight * scale; ++y) {
            for (int x = 0; x < w * scale; ++x) {
                const int px = kLeft * scale + x, py = kTop * scale + y;
                if (px >= canvas.width || py >= canvas.height) {
                    continue;
                }
                const std::uint32_t from = pixels[static_cast<std::size_t>(y / scale * w + x / scale)];
                std::uint32_t &to =
                    canvas.pixels[static_cast<std::size_t>(py) * static_cast<std::size_t>(canvas.width) +
                                  static_cast<std::size_t>(px)];
                std::uint32_t mixed = 0;
                for (unsigned shift = 0; shift <= 16; shift += 8) {
                    mixed |= ((from >> shift & 0xFF) * a + (to >> shift & 0xFF) * (255 - a)) / 255 << shift;
                }
                to = mixed;
            }
        }
        return true;
    }

  private:
    static constexpr const char *kTitle = "ACHIEVEMENT UNLOCKED";
    static constexpr int kTextLeft = 24;
    static constexpr std::uint32_t kGold = 0xFFC83C, kDark = 0x0C0C14;
    std::deque<Achievement> waiting_;
    Achievement current_ = Achievement::kFirstBite;
    bool showing_ = false;
    int age_ = 0;
};

} // namespace pm::app
