// One picture through one CRT shader chain into an off-screen picture, saved (Step 74): the tool of the checks of
// `tools/check_crt.py`, and for looking at what a shader does.
//
//   crt_shot <preset.slangp> <picture.bmp> <out_w> <out_h> <result.bmp> [NAME=value ...]
//
// The picture is the machine's (336 x 240), or a multiple of it (the smoothed picture of the unlocked frame rate,
// brought back to 336 x 240 as the program does). Ends with 77 where there is no OpenGL 4.5.
#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "presenter.hpp"

int main(int argc, char **argv) {
    if (argc < 6) {
        std::fprintf(stderr, "crt_shot <preset.slangp> <picture.bmp> <out_w> <out_h> <result.bmp> [NAME=value ...]\n");
        return 2;
    }
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::printf("skipped: no video: %s\n", SDL_GetError());
        return 77;
    }
    pm::app::Presenter presenter(336, 240);
    if (!presenter.open("crt shot", 336, 240, SDL_WINDOW_HIDDEN, pm::app::Presenter::Choice::kAuto) ||
        !presenter.uses_gl()) {
        std::printf("skipped: no OpenGL 4.5: %s\n", presenter.gl_failure().c_str());
        return 77;
    }
    std::string error;
    if (!presenter.set_crt(argv[1], error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    for (int i = 6; i < argc; ++i) {
        const std::string setting = argv[i];
        const std::size_t eq = setting.find('=');
        if (eq == std::string::npos ||
            !presenter.set_crt_parameter(setting.substr(0, eq), std::strtof(setting.c_str() + eq + 1, nullptr))) {
            std::fprintf(stderr, "no parameter %s\n", setting.c_str());
            return 1;
        }
    }
    SDL_Surface *file = SDL_LoadBMP(argv[2]);
    SDL_Surface *picture = file != nullptr ? SDL_ConvertSurfaceFormat(file, SDL_PIXELFORMAT_ARGB8888, 0) : nullptr;
    if (picture == nullptr) {
        std::fprintf(stderr, "%s: %s\n", argv[2], SDL_GetError());
        return 1;
    }
    const int out_w = std::atoi(argv[3]), out_h = std::atoi(argv[4]);
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(picture->w) * static_cast<std::size_t>(picture->h));
    for (int y = 0; y < picture->h; ++y) {
        std::memcpy(&pixels[static_cast<std::size_t>(y * picture->w)],
                    static_cast<const std::uint8_t *>(picture->pixels) + y * picture->pitch,
                    static_cast<std::size_t>(picture->w) * sizeof(std::uint32_t));
    }
    std::vector<std::uint32_t> result;
    const bool smooth = picture->w != 336;
    if (!presenter.capture(pixels.data(), picture->w, picture->h, smooth, out_w, out_h, result) ||
        !presenter.crt_on()) {
        std::fprintf(stderr, "the picture could not be drawn through the shader\n");
        return 1;
    }
    SDL_Surface *out =
        SDL_CreateRGBSurfaceFrom(result.data(), out_w, out_h, 32, out_w * 4, 0x00FF0000, 0x0000FF00, 0x000000FF, 0);
    if (out == nullptr || SDL_SaveBMP(out, argv[5]) != 0) {
        std::fprintf(stderr, "%s\n", SDL_GetError());
        return 1;
    }
    SDL_FreeSurface(out);
    SDL_FreeSurface(picture);
    SDL_FreeSurface(file);
    presenter.close();
    SDL_Quit();
    return 0;
}
