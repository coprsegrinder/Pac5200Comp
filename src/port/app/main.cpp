// The Pac-Man port as a program (Stage 80, Step 54): a window, sound and keyboard/gamepad around `pm::hw::Machine`,
// with SDL2 (ADR-0010). The program reads the user's own cartridge image; nothing of the original is in the program but
// what its build took from the user's 5200.rom (the status-line font).
//
//   pacman5200 <Pac-Man.a52> [--scale N] [--mute] [--firmware 5200.rom]
//                            [--frames N] [--start-at N] [--screenshot file.bmp] [--headless]
//
// Keys: Enter = START, P = PAUSE, Backspace = RESET, digits 0-9 = the keypad, KP * or F2 = `*`, KP / or F3 = `#`; arrow
// keys or WASD = the stick (IJKL for player 2 as well: the first stick serves both); a game controller's d-pad or left
// stick moves, its Start button is START; Escape quits.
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
constexpr std::size_t kSamplesPerFrame = 735; // 44,100 Hz at 59.92 frames a second
// the sound clocks the frames: a frame is run while less than 2 frames (33 ms) of sound are queued
constexpr Uint32 kQueueTargetBytes = 2 * kSamplesPerFrame * sizeof(std::int16_t);

struct Options {
    std::string rom_path;
    std::string firmware_path;
    std::string screenshot_path;
    int scale = 3;
    bool mute = false;
    bool headless = false;
    long frames = -1;   // end after this many frames (-1: until closed)
    long start_at = -1; // press START at this frame
    bool stats = false; // print the frame pacing and the sound queue at the end
    long fuzz = -1;     // random stick and keys from this seed (for sanitizer runs)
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
        } else if (a == "--fuzz") {
            const char *v = value("--fuzz");
            if (v == nullptr) {
                return false;
            }
            o.fuzz = std::atol(v);
        } else if (a == "--stats") {
            o.stats = true;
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
                     "[--start-at N] [--screenshot file.bmp] [--headless] [--stats] [--fuzz SEED]\n");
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
        want.samples = 512; // the device buffer: 12 ms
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
    machine.power_on(); // the console's firmware runs first (in the machine's timing shadow) when 5200.rom was found at
                        // build time

    pm::hw::Stick stick;
    pm::hw::Stick stick2; // the second player's keys (IJKL); the first stick serves both players
    std::uint8_t pending_key = pm::hw::kNoKey;
    std::vector<std::int16_t> samples(kSamplesPerFrameMax);
    long frame = 0;
    std::uint64_t rng = static_cast<std::uint64_t>(options.fuzz >= 0 ? options.fuzz : 0) * 2862933555777941757ULL + 1;
    struct Stats {
        double frame_ms_max = 0;
        double frame_ms_total = 0;
        Uint32 queued_min = 0xFFFFFFFFu;
        Uint32 queued_max = 0;
        unsigned underruns = 0;
        unsigned catch_ups = 0;
    } stats;
    const std::uint64_t started = SDL_GetPerformanceCounter();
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
                } else if (k == SDLK_j) {
                    stick2.left = down;
                } else if (k == SDLK_l) {
                    stick2.right = down;
                } else if (k == SDLK_i) {
                    stick2.up = down;
                } else if (k == SDLK_k) {
                    stick2.down = down;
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
        // With a sound device the sound clocks the frames (a frame is run when less than 2 frames of sound are queued:
        // no drift between picture and sound, a latency of about 45 ms with the device buffer); without one a timer
        // does.
        const auto due = [&]() {
            return audio != 0 ? SDL_GetQueuedAudioSize(audio) < kQueueTargetBytes : next_frame <= now;
        };
        while (running && due() && burst < 4) { // catch up, but not for ever
            std::uint8_t key = pending_key;
            pending_key = pm::hw::kNoKey;
            if (frame == options.start_at) {
                key = 0x0C;
            }
            if (options.fuzz >=
                0) { // a random player: the stick changes every few frames, a key is pressed now and then
                rng = rng * 6364136223846793005ULL + 1442695040888963407ULL;
                const std::uint32_t r = static_cast<std::uint32_t>(rng >> 33);
                if (r % 24 == 0) {
                    stick = pm::hw::Stick();
                    stick.left = (r >> 8) % 4 == 0;
                    stick.right = (r >> 8) % 4 == 1;
                    stick.up = (r >> 8) % 4 == 2;
                    stick.down = (r >> 8) % 4 == 3;
                }
                if ((r >> 12) % 400 == 0) {
                    static const std::uint8_t keys[] = {0x00, 0x01, 0x02, 0x05, 0x0A, 0x0B,
                                                        0x0C, 0x0C, 0x0C, 0x0D, 0x0E};
                    key = keys[(r >> 20) % sizeof keys];
                }
            }
            const std::uint64_t before = SDL_GetPerformanceCounter();
            const std::size_t n =
                machine.run_frame(pm::hw::make_input(stick, key, &stick2), key, samples.data(), samples.size());
            const double run_ms = static_cast<double>(SDL_GetPerformanceCounter() - before) * 1000.0 / ticks_per_second;
            stats.frame_ms_max = run_ms > stats.frame_ms_max ? run_ms : stats.frame_ms_max;
            stats.frame_ms_total += run_ms;
            if (audio != 0) {
                const Uint32 queued = SDL_GetQueuedAudioSize(audio);
                stats.queued_min = queued < stats.queued_min ? queued : stats.queued_min;
                stats.queued_max = queued > stats.queued_max ? queued : stats.queued_max;
                stats.underruns += queued == 0 && frame > 2 ? 1u : 0u;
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
            ++stats.catch_ups;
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
    if (options.stats) {
        const double seconds = static_cast<double>(SDL_GetPerformanceCounter() - started) / ticks_per_second;
        std::printf("frames %ld in %.2f s = %.2f frames a second (the original: 59.92); the machine takes %.3f ms a "
                    "frame on average, %.3f ms at most\n",
                    frame, seconds, static_cast<double>(frame) / seconds,
                    stats.frame_ms_total / static_cast<double>(frame > 0 ? frame : 1), stats.frame_ms_max);
        if (audio != 0) {
            std::printf("sound queue %.1f to %.1f ms ahead, %u underruns, %u catch-ups\n",
                        static_cast<double>(stats.queued_min) / 2.0 / 44.1,
                        static_cast<double>(stats.queued_max) / 2.0 / 44.1, stats.underruns, stats.catch_ups);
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
