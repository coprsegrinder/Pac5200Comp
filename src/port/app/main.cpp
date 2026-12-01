// The Pac-Man port as a program (Stage 80, Step 54): a window, sound and keyboard/gamepad around `pm::hw::Machine`,
// with SDL2 (ADR-0010). The program reads the user's own cartridge image; nothing of the original is in the program but
// what its build took from the user's 5200.rom (the status-line font).
//
//   pacman5200 <Pac-Man.a52> [--scale N] [--mute] [--firmware 5200.rom]
//                            [--frames N] [--start-at N] [--screenshot file.bmp] [--headless]
//
// Keys: Enter = START, P = PAUSE, Backspace = RESET, digits 0-9 = the keypad, KP * or F2 = `*`, KP / or F3 = `#`; arrow
// keys or WASD = the stick; a game controller's d-pad or left stick moves, its Start button is START; Escape quits.
// `--frames N` ends after N frames, `--start-at N` presses START at frame N, `--screenshot` saves the last frame,
// `--headless` uses no window and no sound device (for tests).
#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "pm/hw/controls.hpp"
#include "pm/hw/machine.hpp"
#include "pm/hw/palette.hpp"
#include "pm/rom.hpp"

namespace {

constexpr double kFrameSeconds = 114.0 * 262.0 / 1789773.0; // NTSC: 59.92 frames a second
constexpr int kSamplesPerFrameMax = 1024;
constexpr unsigned kMaxQueuedFrames =
    8; // sound queued beyond this is dropped (the window was not serviced for a while)

struct Options {
    std::string rom_path;
    std::string firmware_path;
    std::string screenshot_path;
    int scale = 3;
    bool mute = false;
    bool headless = false;
    long frames = -1;   // end after this many frames (-1: until closed)
    long start_at = -1; // press START at this frame
};

bool read_file(const std::string &path, std::vector<std::uint8_t> &data) {
    std::FILE *f = std::fopen(path.c_str(), "rb");
    if (f == nullptr) {
        return false;
    }
    std::uint8_t buffer[4096];
    std::size_t n = 0;
    while ((n = std::fread(buffer, 1, sizeof buffer, f)) > 0) {
        data.insert(data.end(), buffer, buffer + n);
    }
    std::fclose(f);
    return true;
}

bool parse(int argc, char **argv, Options &o) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const auto value = [&](const char *name) -> const char * {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "%s needs a value\n", name);
                return nullptr;
            }
            return argv[++i];
        };
        if (a == "--scale") {
            const char *v = value("--scale");
            if (v == nullptr) {
                return false;
            }
            o.scale = std::atoi(v);
        } else if (a == "--firmware") {
            const char *v = value("--firmware");
            if (v == nullptr) {
                return false;
            }
            o.firmware_path = v;
        } else if (a == "--screenshot") {
            const char *v = value("--screenshot");
            if (v == nullptr) {
                return false;
            }
            o.screenshot_path = v;
        } else if (a == "--frames") {
            const char *v = value("--frames");
            if (v == nullptr) {
                return false;
            }
            o.frames = std::atol(v);
        } else if (a == "--start-at") {
            const char *v = value("--start-at");
            if (v == nullptr) {
                return false;
            }
            o.start_at = std::atol(v);
        } else if (a == "--mute") {
            o.mute = true;
        } else if (a == "--headless") {
            o.headless = true;
        } else if (!a.empty() && a[0] != '-' && o.rom_path.empty()) {
            o.rom_path = a;
        } else {
            std::fprintf(stderr, "unknown argument: %s\n", a.c_str());
            return false;
        }
    }
    if (o.rom_path.empty() || o.scale < 1 || o.scale > 10) {
        std::fprintf(stderr,
                     "usage: pacman5200 <Pac-Man.a52> [--scale 1-10] [--mute] [--firmware 5200.rom] [--frames N] "
                     "[--start-at N] [--screenshot file.bmp] [--headless]\n");
        return false;
    }
    return true;
}

// The keypad code a key stands for, or 0xFF.
std::uint8_t key_code(SDL_Keycode key) {
    if (key >= SDLK_0 && key <= SDLK_9) {
        return static_cast<std::uint8_t>(key - SDLK_0);
    }
    if (key >= SDLK_KP_1 && key <= SDLK_KP_9) {
        return static_cast<std::uint8_t>(key - SDLK_KP_1 + 1);
    }
    switch (key) {
    case SDLK_KP_0:
        return 0x00;
    case SDLK_KP_MULTIPLY:
    case SDLK_F2:
        return 0x0A;
    case SDLK_KP_DIVIDE:
    case SDLK_F3:
        return 0x0B;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        return 0x0C;
    case SDLK_p:
        return 0x0D;
    case SDLK_BACKSPACE:
        return 0x0E;
    default:
        return 0xFF;
    }
}

} // namespace

int main(int argc, char **argv) {
    Options options;
    if (!parse(argc, argv, options)) {
        return 2;
    }
    std::vector<std::uint8_t> rom;
    if (!read_file(options.rom_path, rom) || !pm::rom_is_valid({rom.data(), rom.size()})) {
        std::fprintf(stderr, "%s is not the supported Pac-Man cartridge image (16,384 bytes, the SHA-256 of F-002)\n",
                     options.rom_path.c_str());
        return 1;
    }
    std::vector<std::uint8_t> firmware;
    if (!options.firmware_path.empty() && (!read_file(options.firmware_path, firmware) || firmware.size() != 2048)) {
        std::fprintf(stderr, "%s is not a 2,048-byte console firmware image\n", options.firmware_path.c_str());
        return 1;
    }
    if (options.headless) {
        SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
        SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    }
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER) != 0) {
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    constexpr int kWidth = static_cast<int>(pm::hw::kFrameWidth);
    constexpr int kHeight = static_cast<int>(pm::hw::kFrameHeight);
    SDL_Window *window = SDL_CreateWindow("Pac-Man 5200 (port)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                          kWidth * options.scale, kHeight * options.scale, SDL_WINDOW_RESIZABLE);
    SDL_Renderer *renderer = window != nullptr ? SDL_CreateRenderer(window, -1, SDL_RENDERER_PRESENTVSYNC) : nullptr;
    if (renderer == nullptr) {
        renderer = window != nullptr ? SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE) : nullptr;
    }
    if (renderer == nullptr) {
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    SDL_RenderSetLogicalSize(renderer, kWidth, kHeight);
    SDL_RenderSetIntegerScale(renderer, SDL_TRUE);
    SDL_Texture *texture =
        SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, kWidth, kHeight);
    SDL_Surface *surface = SDL_CreateRGBSurface(0, kWidth, kHeight, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0);
    if (texture == nullptr || surface == nullptr) {
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    SDL_AudioDeviceID audio = 0;
    if (!options.mute) {
        SDL_AudioSpec want = {};
        want.freq = static_cast<int>(pm::hw::Audio::kSampleRate);
        want.format = AUDIO_S16SYS;
        want.channels = 1;
        want.samples = 1024;
        audio = SDL_OpenAudioDevice(nullptr, 0, &want, nullptr, 0);
        if (audio == 0) {
            std::fprintf(stderr, "no sound: %s\n", SDL_GetError());
        } else {
            SDL_PauseAudioDevice(audio, 0);
        }
    }
    SDL_GameController *pad = nullptr;
    for (int i = 0; i < SDL_NumJoysticks() && pad == nullptr; ++i) {
        if (SDL_IsGameController(i) != 0) {
            pad = SDL_GameControllerOpen(i);
        }
    }

    const pm::Tables tables = {rom.data()};
    static pm::hw::Machine machine(tables, firmware.empty() ? nullptr : firmware.data());
    static pm::Ram hand_over; // the game needs nothing from the firmware's RAM (test_machine): zeros
    machine.power_on(hand_over);

    pm::hw::Stick stick;
    std::uint8_t pending_key = pm::hw::kNoKey;
    std::vector<std::int16_t> samples(kSamplesPerFrameMax);
    long frame = 0;
    bool running = true;
    const double ticks_per_second = static_cast<double>(SDL_GetPerformanceFrequency());
    double next_frame = static_cast<double>(SDL_GetPerformanceCounter()) / ticks_per_second;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e) != 0) {
            if (e.type == SDL_QUIT) {
                running = false;
            } else if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) {
                const bool down = e.type == SDL_KEYDOWN;
                const SDL_Keycode k = e.key.keysym.sym;
                if (down && k == SDLK_ESCAPE) {
                    running = false;
                } else if (k == SDLK_LEFT || k == SDLK_a) {
                    stick.left = down;
                } else if (k == SDLK_RIGHT || k == SDLK_d) {
                    stick.right = down;
                } else if (k == SDLK_UP || k == SDLK_w) {
                    stick.up = down;
                } else if (k == SDLK_DOWN || k == SDLK_s) {
                    stick.down = down;
                } else if (down && e.key.repeat == 0 && key_code(k) != 0xFF) {
                    pending_key = key_code(k);
                }
            } else if (e.type == SDL_CONTROLLERBUTTONDOWN || e.type == SDL_CONTROLLERBUTTONUP) {
                const bool down = e.type == SDL_CONTROLLERBUTTONDOWN;
                switch (e.cbutton.button) {
                case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
                    stick.left = down;
                    break;
                case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
                    stick.right = down;
                    break;
                case SDL_CONTROLLER_BUTTON_DPAD_UP:
                    stick.up = down;
                    break;
                case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
                    stick.down = down;
                    break;
                case SDL_CONTROLLER_BUTTON_START:
                    pending_key = down ? 0x0C : pending_key;
                    break;
                default:
                    break;
                }
            } else if (e.type == SDL_CONTROLLERAXISMOTION) {
                constexpr int kDeadZone = 12000;
                if (e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) {
                    stick.left = e.caxis.value < -kDeadZone;
                    stick.right = e.caxis.value > kDeadZone;
                } else if (e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) {
                    stick.up = e.caxis.value < -kDeadZone;
                    stick.down = e.caxis.value > kDeadZone;
                }
            }
        }
        const double now = static_cast<double>(SDL_GetPerformanceCounter()) / ticks_per_second;
        if (options.headless) {
            next_frame = now; // no window to keep up with: as fast as it goes
        }
        unsigned burst = 0;
        while (running && next_frame <= now && burst < 4) { // catch up, but not for ever
            std::uint8_t key = pending_key;
            pending_key = pm::hw::kNoKey;
            if (frame == options.start_at) {
                key = 0x0C;
            }
            const std::size_t n =
                machine.run_frame(pm::hw::make_input(stick, key), key, samples.data(), samples.size());
            if (audio != 0 &&
                SDL_GetQueuedAudioSize(audio) < kMaxQueuedFrames * kSamplesPerFrameMax * sizeof(std::int16_t) / 2) {
                SDL_QueueAudio(audio, samples.data(), static_cast<Uint32>(n * sizeof(std::int16_t)));
            }
            next_frame += kFrameSeconds;
            ++burst;
            ++frame;
            if (options.frames >= 0 && frame >= options.frames) {
                running = false;
            }
        }
        if (burst == 4) {
            next_frame = now; // far behind: do not try to catch up
        }
        if (burst > 0) {
            std::uint32_t *pixels = static_cast<std::uint32_t *>(surface->pixels);
            const pm::hw::Frame &picture = machine.picture();
            for (unsigned y = 0; y < pm::hw::kFrameHeight; ++y) {
                for (unsigned x = 0; x < pm::hw::kFrameWidth; ++x) {
                    const pm::hw::Rgb c = pm::hw::palette_rgb(picture.colour[y][x]);
                    pixels[y * pm::hw::kFrameWidth + x] =
                        static_cast<std::uint32_t>(c.r) << 16 | static_cast<std::uint32_t>(c.g) << 8 | c.b;
                }
            }
            SDL_UpdateTexture(texture, nullptr, surface->pixels, surface->pitch);
            SDL_RenderClear(renderer);
            SDL_RenderCopy(renderer, texture, nullptr, nullptr);
            SDL_RenderPresent(renderer);
        }
        if (burst == 0) {
            SDL_Delay(1);
        }
    }
    if (!options.screenshot_path.empty() && SDL_SaveBMP(surface, options.screenshot_path.c_str()) != 0) {
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    if (pad != nullptr) {
        SDL_GameControllerClose(pad);
    }
    if (audio != 0) {
        SDL_CloseAudioDevice(audio);
    }
    SDL_FreeSurface(surface);
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
