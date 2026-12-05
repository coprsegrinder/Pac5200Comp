// The two picture paths of `presenter.hpp` against each other (Step 72): the same pictures drawn by the SDL renderer
// (as the program did before) and by OpenGL 4.5 into off-screen pictures of many sizes, read back and compared. It
// needs a desktop and OpenGL 4.5; without them it ends with 77 (skipped). Windows are made hidden.
//
//   test_picture [picture.bmp ...]     further pictures to compare, besides the made-up ones
//
// Limits of the comparison: at a whole multiple every pixel must be equal; where the picture is smoothed the two may
// round differently, by at most kSmoothTolerance of 255 in a colour.
#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "presenter.hpp"

namespace {

constexpr int kWidth = 336, kHeight = 240;
constexpr int kSmoothTolerance = 3;
constexpr int kSkipped = 77;

struct Picture {
    std::string name;
    int w = 0, h = 0;
    std::vector<std::uint32_t> pixels;
};

// The hardest picture for a comparison: every pixel its own colour.
Picture noise(int w, int h, std::uint32_t seed) {
    Picture p{"noise " + std::to_string(w) + "x" + std::to_string(h), w, h, {}};
    p.pixels.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    std::uint32_t r = seed;
    for (std::uint32_t &pixel : p.pixels) {
        r = r * 1664525u + 1013904223u;
        pixel = r >> 8;
    }
    return p;
}

// A marked picture: shows a mirrored or shifted result at a glance.
Picture corners(int w, int h) {
    Picture p{"corners " + std::to_string(w) + "x" + std::to_string(h), w, h, {}};
    p.pixels.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0x202020);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            std::uint32_t &pixel = p.pixels[static_cast<std::size_t>(y * w + x)];
            if (x < w / 4 && y < h / 4) {
                pixel = 0xFF0000;
            } else if (x >= 3 * w / 4 && y < h / 4) {
                pixel = 0x00FF00;
            } else if (x < w / 4 && y >= 3 * h / 4) {
                pixel = 0x0000FF;
            } else if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
                pixel = 0xFFFFFF;
            }
        }
    }
    return p;
}

bool load_bmp(const char *path, Picture &p) {
    SDL_Surface *file = SDL_LoadBMP(path);
    if (file == nullptr) {
        return false;
    }
    SDL_Surface *s = SDL_ConvertSurfaceFormat(file, SDL_PIXELFORMAT_ARGB8888, 0);
    SDL_FreeSurface(file);
    if (s == nullptr) {
        return false;
    }
    p = Picture{path, s->w, s->h, {}};
    p.pixels.resize(static_cast<std::size_t>(s->w) * static_cast<std::size_t>(s->h));
    for (int y = 0; y < s->h; ++y) {
        std::memcpy(&p.pixels[static_cast<std::size_t>(y * s->w)],
                    static_cast<const std::uint8_t *>(s->pixels) + y * s->pitch,
                    static_cast<std::size_t>(s->w) * sizeof(std::uint32_t));
    }
    SDL_FreeSurface(s);
    return true;
}

struct Difference {
    long pixels = 0; // pixels with any colour different
    int most = 0;    // the largest difference of a colour
};

Difference compare(const std::vector<std::uint32_t> &a, const std::vector<std::uint32_t> &b) {
    Difference d;
    for (std::size_t i = 0; i < a.size(); ++i) {
        int most = 0;
        for (unsigned shift = 0; shift <= 16; shift += 8) {
            const int one =
                std::abs(static_cast<int>((a[i] >> shift) & 0xFF) - static_cast<int>((b[i] >> shift) & 0xFF));
            most = one > most ? one : most;
        }
        d.pixels += most != 0 ? 1 : 0;
        d.most = most > d.most ? most : d.most;
    }
    return d;
}

} // namespace

int main(int argc, char **argv) {
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::printf("skipped: no video: %s\n", SDL_GetError());
        return kSkipped;
    }
    // One window at a time cannot be had here: each presenter makes its own, hidden.
    pm::app::Presenter sdl(kWidth, kHeight), gl(kWidth, kHeight);
    if (!sdl.open("test sdl", kWidth, kHeight, SDL_WINDOW_HIDDEN, pm::app::Presenter::Choice::kSdl)) {
        std::printf("skipped: no renderer: %s\n", SDL_GetError());
        return kSkipped;
    }
    if (!gl.open("test gl", kWidth, kHeight, SDL_WINDOW_HIDDEN, pm::app::Presenter::Choice::kAuto) || !gl.uses_gl()) {
        std::printf("skipped: no OpenGL 4.5: %s\n", gl.gl_failure().c_str());
        return kSkipped;
    }

    std::vector<Picture> sharp = {corners(kWidth, kHeight), noise(kWidth, kHeight, 1)};
    std::vector<Picture> smooth = {corners(4 * kWidth, 4 * kHeight), noise(4 * kWidth, 4 * kHeight, 2)};
    for (int i = 1; i < argc; ++i) {
        Picture p;
        if (!load_bmp(argv[i], p)) {
            std::printf("FAIL: %s cannot be read\n", argv[i]);
            return 1;
        }
        (p.w == kWidth && p.h == kHeight ? sharp : smooth).push_back(p);
    }
    // whole multiples, common windows and screens, odd sizes, wider and taller than the picture, smaller than it
    static const int sizes[][2] = {{336, 240},  {672, 480},  {1008, 720},  {1344, 960},  {337, 241},
                                   {1000, 700}, {1280, 720}, {1920, 1080}, {2560, 1440}, {3840, 2160},
                                   {500, 900},  {1500, 400}, {1007, 719},  {200, 150},   {1366, 768}};
    int failures = 0;
    long compared = 0;
    for (int kind = 0; kind < 2; ++kind) {
        const bool is_smooth = kind == 1;
        for (const Picture &p : is_smooth ? smooth : sharp) {
            Difference worst;
            for (const auto &size : sizes) {
                std::vector<std::uint32_t> from_sdl, from_gl;
                if (!sdl.capture(p.pixels.data(), p.w, p.h, is_smooth, size[0], size[1], from_sdl) ||
                    !gl.capture(p.pixels.data(), p.w, p.h, is_smooth, size[0], size[1], from_gl)) {
                    std::printf("FAIL: %s at %dx%d cannot be drawn or read: %s\n", p.name.c_str(), size[0], size[1],
                                SDL_GetError());
                    ++failures;
                    continue;
                }
                const Difference d = compare(from_sdl, from_gl);
                const pm::app::PictureFit f = pm::app::fit_picture(size[0], size[1], kWidth, kHeight);
                const int allowed = !is_smooth && f.whole ? 0 : kSmoothTolerance;
                compared += static_cast<long>(from_sdl.size());
                worst.most = d.most > worst.most ? d.most : worst.most;
                worst.pixels += d.pixels;
                if (d.most > allowed) {
                    std::printf("FAIL: %s %s at %dx%d: %ld pixels differ, by up to %d (allowed %d)\n",
                                is_smooth ? "smooth" : "sharp", p.name.c_str(), size[0], size[1], d.pixels, d.most,
                                allowed);
                    ++failures;
                }
            }
            std::printf("%s %s: %ld pixels differ over all sizes, by at most %d\n", is_smooth ? "smooth" : "sharp",
                        p.name.c_str(), worst.pixels, worst.most);
        }
    }
    std::printf("%ld pixels compared, %d failures\n", compared, failures);
    sdl.close();
    gl.close();
    SDL_Quit();
    return failures == 0 ? 0 : 1;
}
