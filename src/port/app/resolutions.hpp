// The window sizes of the Resolution row (P2): the same 20 sizes, in the same order, in every port (the Atari 8-bit port's list is the standard).
#pragma once

namespace pm::app {

struct Resolution {
    int w, h;
    const char *ratio;
};

inline constexpr Resolution kResolutions[] = {
    {640, 480, "4:3"},    {800, 600, "4:3"},    {1024, 768, "4:3"},   {1280, 960, "4:3"},    {1600, 1200, "4:3"},
    {1280, 720, "16:9"},  {1366, 768, "16:9"},  {1600, 900, "16:9"},  {1920, 1080, "16:9"},  {2560, 1440, "16:9"}, {3840, 2160, "16:9"},
    {1280, 800, "16:10"}, {1440, 900, "16:10"}, {1680, 1050, "16:10"}, {1920, 1200, "16:10"}, {2560, 1600, "16:10"},
    {2560, 1080, "21:9"}, {3440, 1440, "21:9"}, {3840, 1600, "21:9"}, {5120, 2160, "21:9"},
};
inline constexpr int kResolutionCount = static_cast<int>(sizeof(kResolutions) / sizeof(kResolutions[0]));

// The list entry of a window size, or -1 when the size is not in the list (a window dragged to its own size).
inline int resolution_index(int w, int h) {
    for (int i = 0; i < kResolutionCount; ++i) {
        if (kResolutions[i].w == w && kResolutions[i].h == h) {
            return i;
        }
    }
    return -1;
}

} // namespace pm::app
