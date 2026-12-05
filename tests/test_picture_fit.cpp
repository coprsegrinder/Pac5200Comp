// Where the picture goes in a window (Step 72, `picture_fit.hpp`).
#include "../src/port/app/picture_fit.hpp"
#include "pm_test.hpp"

using pm::app::fit_picture;
using pm::app::PictureFit;

namespace {

bool is(const PictureFit &f, int x, int y, int w, int h, int by, bool whole) {
    return f.x == x && f.y == y && f.w == w && f.h == h && f.by == by && f.whole == whole;
}

} // namespace

PM_TEST(at_a_whole_multiple_it_fills_the_output_with_sharp_pixels) {
    PM_CHECK(is(fit_picture(336, 240, 336, 240), 0, 0, 336, 240, 1, true));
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

int main() { return pmt::run_all(); }
