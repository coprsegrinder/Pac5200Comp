// The notice of an achievement earned (Step 71): its time, its fading, the queue, and what it draws.
#include <cstdint>
#include <vector>

#include "../src/port/app/toast.hpp"
#include "pm_test.hpp"

using pm::app::Achievement;
using pm::app::Toasts;

namespace {

constexpr int kWidth = 336, kHeight = 240;

std::vector<std::uint32_t> drawn(const Toasts &t, int scale = 1) {
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(kWidth * scale * kHeight * scale), 0x204060);
    t.draw({pixels.data(), kWidth * scale, kHeight * scale}, scale);
    return pixels;
}

} // namespace

PM_TEST(a_notice_stays_four_and_a_half_seconds_and_the_next_one_waits) {
    Toasts t;
    PM_CHECK(!t.tick() && !t.showing() && t.alpha() == 0);
    t.push(Achievement::kFirstBite);
    t.push(Achievement::kPowerUp);
    PM_CHECK(t.tick() && t.showing() && t.current() == Achievement::kFirstBite && t.age() == 0);
    for (int i = 1; i < Toasts::kFrames; ++i) {
        PM_CHECK(!t.tick() && t.current() == Achievement::kFirstBite && t.age() == i);
    }
    PM_CHECK(t.tick() && t.current() == Achievement::kPowerUp && t.age() == 0);
    for (int i = 1; i < Toasts::kFrames; ++i) {
        t.tick();
    }
    PM_CHECK(t.showing());
    PM_CHECK(!t.tick() && !t.showing());
}

PM_TEST(a_notice_fades_in_and_out) {
    Toasts t;
    t.push(Achievement::kFirstBite);
    t.tick();
    std::vector<int> alpha;
    while (t.showing()) {
        alpha.push_back(t.alpha());
        t.tick();
    }
    PM_CHECK(alpha.size() == 270);
    PM_CHECK(alpha.front() > 0 && alpha.front() < 40 && alpha[8] == 240 && alpha[100] == 240);
    PM_CHECK(alpha[270 - 36] == 240 && alpha[270 - 18] == 120 && alpha.back() > 0 && alpha.back() < 10);
    for (std::size_t i = 1; i < 9; ++i) {
        PM_CHECK(alpha[i] > alpha[i - 1]);
    }
}

PM_TEST(it_is_drawn_at_the_top_left_only_and_larger_on_a_larger_picture) {
    Toasts t;
    const std::vector<std::uint32_t> plain = drawn(t);
    t.push(Achievement::kFirstBite);
    for (int i = 0; i < 50; ++i) {
        t.tick();
    }
    for (int scale : {1, 3}) {
        const std::vector<std::uint32_t> out = drawn(t, scale);
        const int w = Toasts::box_width(Achievement::kFirstBite);
        long inside = 0, outside = 0;
        for (int y = 0; y < kHeight * scale; ++y) {
            for (int x = 0; x < kWidth * scale; ++x) {
                const bool changed = out[static_cast<std::size_t>(y * kWidth * scale + x)] != 0x204060;
                const bool in = x >= Toasts::kLeft * scale && x < (Toasts::kLeft + w) * scale &&
                                y >= Toasts::kTop * scale && y < (Toasts::kTop + Toasts::kBoxHeight) * scale;
                inside += changed && in ? 1 : 0;
                outside += changed && !in ? 1 : 0;
            }
        }
        PM_CHECK(outside == 0 && inside == static_cast<long>(w) * Toasts::kBoxHeight * scale * scale);
    }
    // what is behind shows through only a little, and more while it fades
    const std::size_t corner = static_cast<std::size_t>((Toasts::kTop + 2) * kWidth + Toasts::kLeft + 2);
    const std::uint32_t full = drawn(t)[corner];
    PM_CHECK((full >> 16 & 0xFF) < 20 && (full & 0xFF) < 35);
    Toasts early;
    early.push(Achievement::kFirstBite);
    early.tick();
    PM_CHECK((drawn(early)[corner] & 0xFF) > 70);
    PM_CHECK(plain != drawn(t));
}

PM_TEST(each_achievement_has_its_own_notice_and_all_fit_the_picture) {
    std::vector<std::vector<std::uint32_t>> seen;
    for (std::size_t i = 0; i < pm::app::kAchievementCount; ++i) {
        const Achievement a = static_cast<Achievement>(i);
        PM_CHECK(Toasts::kLeft + Toasts::box_width(a) <= kWidth - Toasts::kLeft);
        Toasts t;
        t.push(a);
        for (int k = 0; k < 20; ++k) {
            t.tick();
        }
        const std::vector<std::uint32_t> out = drawn(t);
        for (const std::vector<std::uint32_t> &other : seen) {
            PM_CHECK(out != other);
        }
        seen.push_back(out);
    }
}

PM_TEST(the_larger_picture_is_the_small_one_enlarged_and_all_three_lines_are_there) {
    Toasts t;
    t.push(Achievement::kFirstBite);
    for (int i = 0; i < 20; ++i) {
        t.tick();
    }
    const std::vector<std::uint32_t> one = drawn(t), three = drawn(t, 3);
    long different = 0;
    for (int y = 0; y < kHeight * 3; ++y) {
        for (int x = 0; x < kWidth * 3; ++x) {
            different += three[static_cast<std::size_t>(y * kWidth * 3 + x)] !=
                                 one[static_cast<std::size_t>(y / 3 * kWidth + x / 3)]
                             ? 1
                             : 0;
        }
    }
    PM_CHECK(different == 0);
    // bright pixels of each line's colour: the title gold, the name white, the description grey
    const auto count = [&one](int top, int low_red, int low_blue, int high_blue) {
        int n = 0;
        for (int y = Toasts::kTop + top; y < Toasts::kTop + top + 7; ++y) {
            for (int x = Toasts::kLeft + 20; x < Toasts::kLeft + 140; ++x) {
                const std::uint32_t p = one[static_cast<std::size_t>(y * kWidth + x)];
                const int red = static_cast<int>(p >> 16 & 0xFF), blue = static_cast<int>(p & 0xFF);
                n += red >= low_red && blue >= low_blue && blue <= high_blue ? 1 : 0;
            }
        }
        return n;
    };
    PM_CHECK(count(4, 220, 30, 100) > 100);  // gold
    PM_CHECK(count(14, 220, 220, 255) > 50); // white
    PM_CHECK(count(24, 140, 140, 190) > 30); // grey
}

PM_TEST(a_picture_smaller_than_the_box_is_not_written_outside) {
    Toasts t;
    t.push(Achievement::kFirstBite);
    t.tick();
    std::vector<std::uint32_t> pixels(40 * 20 + 40, 7);
    t.draw({pixels.data(), 40, 20}, 1);
    for (std::size_t i = 40 * 20; i < pixels.size(); ++i) {
        PM_CHECK(pixels[i] == 7);
    }
}

int main() { return pmt::run_all(); }
