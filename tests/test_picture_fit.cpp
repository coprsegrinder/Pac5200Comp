// Where the picture goes in a window (Step 72, `picture_fit.hpp`).
#include "../src/port/app/canvas_downsample.hpp"
#include "../src/port/app/picture_fit.hpp"
#include "pm_test.hpp"

#include <cstdint>
#include <vector>

using pm::app::fit_picture;
using pm::app::PictureFit;

namespace {

bool is(const PictureFit &f, int x, int y, int w, int h, int by, bool whole) {
    return f.x == x && f.y == y && f.w == w && f.h == h && f.by == by && f.whole == whole;
}

} // namespace

PM_TEST(at_a_whole_multiple_it_fills_the_output_with_sharp_pixels) {
    PM_CHECK(is(fit_picture(336, 240, 336, 240), 0, 0, 336, 240, 1, true));
    PM_CHECK(is(fit_picture(1920, 1080, 336, 240, true), 288, 60, 1344, 960, 4, true)); // sharp: 4 whole sizes, not 4.5
    PM_CHECK(is(fit_picture(1008, 720, 336, 240), 0, 0, 1008, 720, 3, true));
}

PM_TEST(it_is_centred_in_its_own_shape_with_bars) {
    PM_CHECK(is(fit_picture(2560, 1440, 336, 240), 272, 0, 2016, 1440, 6, true)); // bars left and right
    PM_CHECK(is(fit_picture(1008, 1000, 336, 240), 0, 140, 1008, 720, 3, true));  // bars above and below
}

PM_TEST(an_odd_margin_leaves_the_extra_pixel_right_and_below) {
    PM_CHECK(is(fit_picture(1009, 720, 336, 240), 0, 0, 1008, 720, 3, true));
    PM_CHECK(is(fit_picture(1013, 720, 336, 240), 2, 0, 1008, 720, 3, true));
    PM_CHECK(is(fit_picture(1008, 725, 336, 240), 0, 2, 1008, 720, 3, true));
}

PM_TEST(between_whole_multiples_it_is_enlarged_by_the_next_one_first) {
    PM_CHECK(is(fit_picture(1920, 1080, 336, 240), 204, 0, 1512, 1080, 5, false));
    PM_CHECK(is(fit_picture(337, 241, 336, 240), 0, 0, 337, 240, 2, false));
}

PM_TEST(smaller_than_the_picture_or_nothing_at_all_it_stays_drawable) {
    PM_CHECK(is(fit_picture(168, 120, 336, 240), 0, 0, 168, 120, 1, false));
    const PictureFit none = fit_picture(1, 1, 336, 240);
    PM_CHECK(none.w == 1 && none.h == 1 && none.by == 1);
}

PM_TEST(the_finer_picture_comes_back_to_the_machines_size_by_the_mean_of_each_block) {
    // a 4x4 enlargement of 2 x 1 pixels comes back exactly
    std::vector<std::uint32_t> big(8 * 4);
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 8; ++x) {
            big[static_cast<std::size_t>(y * 8 + x)] = x < 4 ? 0x00FF8001u : 0x00123456u;
        }
    }
    std::vector<std::uint32_t> out;
    pm::app::downsample_canvas(big.data(), 8, 4, 4, out);
    PM_CHECK(out.size() == 2);
    PM_CHECK(out[0] == 0x00FF8001u && out[1] == 0x00123456u);
    // a sprite half way over the second pixel: 8 of the 16 samples white, 8 black: half
    for (int y = 0; y < 4; ++y) {
        for (int x = 4; x < 8; ++x) {
            big[static_cast<std::size_t>(y * 8 + x)] = x < 6 ? 0x00FFFFFFu : 0u;
        }
    }
    pm::app::downsample_canvas(big.data(), 8, 4, 4, out);
    PM_CHECK(out[1] == 0x00808080u); // 2040 / 16 = 127.5, rounded up
    // the factor 1 changes nothing
    pm::app::downsample_canvas(big.data(), 8, 4, 1, out);
    PM_CHECK(out == big);
}

int main() { return pmt::run_all(); }

// C7: a point of the window in the picture's own pixels (the mouse in the menu).
PM_TEST(a_window_point_is_found_in_the_picture_also_on_a_scaled_screen_and_in_the_border) {
    int px = -1, py = -1;
    // a window as large as the output, the picture 336 x 240 filling it exactly at 3 times
    PM_CHECK(pm::app::window_to_picture(1008, 720, 1008, 720, 336, 240, 504, 360, px, py) && px == 168 && py == 120);
    PM_CHECK(pm::app::window_to_picture(1008, 720, 1008, 720, 336, 240, 0, 0, px, py) && px == 0 && py == 0);
    // a wide window: the picture is centred with black bars left and right
    PM_CHECK(!pm::app::window_to_picture(1920, 720, 1920, 720, 336, 240, 10, 360, px, py));
    PM_CHECK(pm::app::window_to_picture(1920, 720, 1920, 720, 336, 240, 960, 360, px, py) && px == 168 && py == 120);
    // a scaled screen: the output has twice the pixels of the window's own units; the same spot of the picture
    PM_CHECK(pm::app::window_to_picture(2016, 1440, 1008, 720, 336, 240, 504, 360, px, py) && px == 168 && py == 120);
}
