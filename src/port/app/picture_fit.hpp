#pragma once
// Where the picture goes in a window (or a screen): as large as fits, in its own shape, centred. Both picture paths of
// `presenter.hpp` use this, so that they place it the same.
#include <algorithm>
#include <cmath>

namespace pm::app {

struct PictureFit {
    int x = 0, y = 0, w = 1, h = 1; // the picture's rectangle, from the top left of the output
    int by = 1;                     // the next whole number of the scale: the sharp enlargement made first
    bool whole = false;             // the rectangle is exactly `by` times the picture: no smoothing is needed
};

inline PictureFit fit_picture(int out_w, int out_h, int picture_w, int picture_h) {
    const double fit = std::min(static_cast<double>(out_w) / picture_w, static_cast<double>(out_h) / picture_h);
    PictureFit f;
    f.w = std::max(1, static_cast<int>(picture_w * fit));
    f.h = std::max(1, static_cast<int>(picture_h * fit));
    f.x = (out_w - f.w) / 2;
    f.y = (out_h - f.h) / 2;
    f.by = std::max(1, static_cast<int>(std::ceil(fit)));
    f.whole = f.w == picture_w * f.by;
    return f;
}

} // namespace pm::app
