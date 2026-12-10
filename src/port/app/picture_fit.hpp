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

// `sharp` (the menu's Scaling: Sharp) keeps to whole-number sizes where the output holds the picture at least once.
inline PictureFit fit_picture(int out_w, int out_h, int picture_w, int picture_h, bool sharp = false) {
    double fit = std::min(static_cast<double>(out_w) / picture_w, static_cast<double>(out_h) / picture_h);
    if (sharp && fit >= 1.0) {
        fit = std::floor(fit);
    }
    PictureFit f;
    f.w = std::max(1, static_cast<int>(picture_w * fit));
    f.h = std::max(1, static_cast<int>(picture_h * fit));
    f.x = (out_w - f.w) / 2;
    f.y = (out_h - f.h) / 2;
    f.by = std::max(1, static_cast<int>(std::ceil(fit)));
    f.whole = f.w == picture_w * f.by;
    return f;
}

// A point of the window, as the mouse reports it (window units, which differ from the output's pixels on a scaled screen), as a point of the picture: its own
// pixels, through the rectangle `fit_picture` gives. False when the point is outside the picture (the black border).
inline bool window_to_picture(int out_w, int out_h, int win_w, int win_h, int picture_w, int picture_h, int wx, int wy, int &px, int &py,
                              bool sharp = false) {
    const PictureFit f = fit_picture(out_w, out_h, picture_w, picture_h, sharp);
    const double ox = static_cast<double>(wx) * out_w / std::max(1, win_w), oy = static_cast<double>(wy) * out_h / std::max(1, win_h);
    px = static_cast<int>((ox - f.x) * picture_w / f.w);
    py = static_cast<int>((oy - f.y) * picture_h / f.h);
    return ox >= f.x && oy >= f.y && ox < f.x + f.w && oy < f.y + f.h;
}

} // namespace pm::app
