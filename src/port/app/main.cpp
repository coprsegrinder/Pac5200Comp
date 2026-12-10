// The Pac-Man port as a program (Stage 80, Step 54): a window, sound and keyboard/gamepad around `pm::hw::Machine`,
// with SDL2 (ADR-0010). The program reads the user's own cartridge image and console firmware when it starts; nothing
// of either is in the program (ADR-0013). `5200.rom` is taken from the folder of the cartridge image unless
// `--firmware` names it.
//
//   pacman5200 <Pac-Man.a52> [--scale N] [--mute] [--firmware 5200.rom]
//                            [--frames N] [--start-at N] [--restart-at N] [--screenshot file.bmp] [--headless]
//                            [--picture auto|sdl] [--crt off|aperture|zfast|guest]
//
// Keys: Enter = START, P = PAUSE, Backspace = RESET, digits 0-9 = the keypad, KP * or F2 = `*`, KP / or F3 = `#`; //
// arrow keys or WASD = the stick (it serves player 2 too, unless two pads are connected; IJKL is player 2's); whoever
// presses START is player 1 (`pads.hpp` `route`); Escape
// opens the menu.
// Gamepads
// (`pads.hpp`): the d-pad or left stick moves; with a second pad, player 2 is on that pad (and IJKL) only. Menu/Options
// START, X/Square PAUSE, LB/L1 `*`, RB/R1 `#`, Y/Triangle held a second RESET, View/Share/Create the menu.
// `--frames N` ends after N frames, `--start-at N` presses START at frame N, `--screenshot` saves the last frame,
// `--headless` uses no window and no sound device (for tests).
// The picture is drawn with OpenGL 4.5 where the machine has it, else with SDL's renderer (`presenter.hpp`);
// `--picture sdl` takes the second.
#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "achievement_file.hpp"
#include "achievements.hpp"
#include "file_chooser.hpp"
#include "haptics.hpp"
#include "menu.hpp"
#include "pads.hpp"
#include "pm/hw/controls.hpp"
#include "pm/hw/interpolator.hpp"
#include "pm/hw/machine.hpp"
#include "pm/hw/palette.hpp"
#include "pm/rom.hpp"
#include "pm/types.hpp"
#include "presenter.hpp"
#include "settings.hpp"
#include "sound.hpp"
#include "toast.hpp"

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
    bool unlocked = true;      // the default FPS option: Unlocked (`--native` starts with Native)
    unsigned intermission = 0; // play this intermission (1-3) as soon as a game is in play (as the menu's item does)
    std::string smooth_shot;   // for pictures: save the picture half way between the last two frames (unlocked mode)
    bool scale_given = false;  // `--scale`: the command line's size wins over the saved one
    bool windowed = false;     // start in a window (the default is borderless fullscreen)
    bool fps_given = false;    // `--native` or `--unlocked` was on the command line (it wins over the settings file)
    std::string
        settings_path; // the settings file (`--settings FILE`; by default save/settings.ini of the program's folder)
    bool no_settings = false;      // `--no-settings`: neither read nor write the file (the achievements' neither)
    std::string achievements_path; // `--achievements FILE`; by default save/achievements.pma of the program's folder
    std::string show_menu; // for pictures: draw this page of the menu into the screenshot (main, graphics, sound,
                           // controls, achievements, tips)
    // `--picture`: auto, sdl, or no-gl (for the test of the fall back: asks for an OpenGL that does not exist)
    pm::app::Presenter::Choice picture = pm::app::Presenter::Choice::kAuto;
    std::string
        crt; // `--crt`: the CRT shader to draw the picture through (off, aperture, zfast, guest); wins over the file
    std::string device; // for pictures and tests: the device the Controls page starts with (keyboard, xbox, ds4,
                        // dualsense, pad)
    // for tests: key presses (ESC, DOWN, UP, LEFT, RIGHT, ENTER, F11, P), FOCUS_LOST (the window is left) and pad actions, one a loop pass; WAIT does
    // nothing, SHOW prints the sticks; VPAD_PLUG:xbox|ds4|dualsense, VPAD_UNPLUG:n, VPAD_DOWN:n:BUTTON,
    // VPAD_UP:n:BUTTON and VPAD_AXIS:n:x|y:value (WAIT_PLAY: until a game is in play; WAIT_RUMBLE: until both motors
    // have run at full strength, as for Pac-Man caught; WAIT_FRAMES:n: n frames of the game; WAIT_TITLE, WAIT_TURN2:
    // until the title menu, player 2's turn) work SDL's virtual pads (n counts from 1)
    std::string push_keys;
    long frames = -1;     // end after this many frames (-1: until closed)
    long start_at = -1;   // press START at this frame
    long restart_at = -1; // press START again at this frame (a restart during play)
    bool stats = false;   // print the frame pacing and the sound queue at the end
    long fuzz = -1;       // random stick and keys from this seed (for sanitizer runs)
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

// `name` in the folder of the file `path`.
std::string beside(const std::string &path, const char *name) {
    const std::size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? std::string(name) : path.substr(0, slash + 1) + name;
}

// A file the program cannot do without: said on the console and, except in a headless run, in a message box (the
// program has no console when it is started from a folder).
int refuse(const Options &o, const std::string &path, const char *why) {
    const std::string text = path + " " + why;
    std::fprintf(stderr, "%s\n", text.c_str());
    if (!o.headless) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Pac-Man (Atari 5200)", text.c_str(), nullptr);
    }
    return 1;
}

// Reads the file at `path` and checks it with `valid`. When it is missing or wrong (and a window is allowed), the player is
// asked for the right file in the system's Open window, again if the choice is wrong, until one fits or the window is
// cancelled. A file chosen that way is also copied beside the program under `keep_as` (unless a file of that name is
// there), so that the next start finds it. False: nothing usable, the caller says so.
template <typename Valid>
bool obtain(const Options &o, std::string &path, std::vector<std::uint8_t> &data, Valid valid, const wchar_t *title,
            const wchar_t *filter, const char *keep_as) {
    data.clear();
    if (read_file(path, data) && valid(data)) {
        return true;
    }
    while (!o.headless) {
        std::string chosen;
        if (!pm::app::choose_file(title, filter, chosen)) {
            return false;
        }
        data.clear();
        if (!read_file(chosen, data) || !valid(data)) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Pac-Man (Atari 5200)",
                                     (chosen + " is not the file asked for. Choose another, or cancel to quit.").c_str(),
                                     nullptr);
            continue;
        }
        path = chosen;
        char *base = SDL_GetBasePath();
        if (base != nullptr) {
            const std::string copy = std::string(base) + keep_as;
            SDL_free(base);
            std::FILE *exists = std::fopen(copy.c_str(), "rb");
            if (exists != nullptr) {
                std::fclose(exists);
            } else if (std::FILE *out = std::fopen(copy.c_str(), "wb")) {
                std::fwrite(data.data(), 1, data.size(), out);
                std::fclose(out);
            }
        }
        return true;
    }
    return false;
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
            o.scale_given = true;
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
        } else if (a == "--restart-at") {
            const char *v = value("--restart-at");
            if (v == nullptr) {
                return false;
            }
            o.restart_at = std::atol(v);
        } else if (a == "--fuzz") {
            const char *v = value("--fuzz");
            if (v == nullptr) {
                return false;
            }
            o.fuzz = std::atol(v);
        } else if (a == "--show-menu") {
            const char *v = value("--show-menu");
            if (v == nullptr) {
                return false;
            }
            o.show_menu = v;
        } else if (a == "--push") {
            const char *v = value("--push");
            if (v == nullptr) {
                return false;
            }
            o.push_keys = v;
        } else if (a == "--smooth-shot") {
            const char *v = value("--smooth-shot");
            if (v == nullptr) {
                return false;
            }
            o.smooth_shot = v;
            o.unlocked = true;
        } else if (a == "--intermission") {
            const char *v = value("--intermission");
            if (v == nullptr) {
                return false;
            }
            o.intermission = static_cast<unsigned>(std::atoi(v));
        } else if (a == "--native") {
            o.unlocked = false;
            o.fps_given = true;
        } else if (a == "--device") {
            const char *v = value("--device");
            if (v == nullptr) {
                return false;
            }
            o.device = v;
        } else if (a == "--picture") {
            const char *v = value("--picture");
            if (v == nullptr) {
                return false;
            }
            const std::string which = v;
            if (which != "auto" && which != "sdl" && which != "no-gl") {
                std::fprintf(stderr, "--picture is auto or sdl\n");
                return false;
            }
            o.picture = which == "sdl"     ? pm::app::Presenter::Choice::kSdl
                        : which == "no-gl" ? pm::app::Presenter::Choice::kUnavailableGl
                                           : pm::app::Presenter::Choice::kAuto;
        } else if (a == "--crt") {
            const char *v = value("--crt");
            if (v == nullptr) {
                return false;
            }
            o.crt = v;
        } else if (a == "--no-settings") {
            o.no_settings = true;
        } else if (a == "--achievements") {
            const char *v = value("--achievements");
            if (v == nullptr) {
                return false;
            }
            o.achievements_path = v;
        } else if (a == "--settings") {
            const char *v = value("--settings");
            if (v == nullptr) {
                return false;
            }
            o.settings_path = v;
        } else if (a == "--unlocked") {
            o.unlocked = true;
            o.fps_given = true;
        } else if (a == "--windowed") {
            o.windowed = true;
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
    if (o.rom_path.empty()) {
        o.rom_path = "Pac-Man.a52"; // next to the program
    }
    if (o.scale < 1 || o.scale > 10) {
        std::fprintf(
            stderr,
            "usage: pacman5200 [Pac-Man.a52] [--windowed] [--scale 1-10] [--mute] [--firmware 5200.rom] [--frames N] "
            "[--start-at N] [--screenshot file.bmp] [--headless] [--stats] [--fuzz SEED] [--unlocked] [--smooth-shot "
            "file.bmp] [--show-menu "
            "main|graphics|controls|tips] [--picture auto|sdl]\n");
        return false;
    }
    return true;
}

static_assert(pm::app::kc::kUp == SDLK_UP && pm::app::kc::kDown == SDLK_DOWN && pm::app::kc::kLeft == SDLK_LEFT &&
              pm::app::kc::kRight == SDLK_RIGHT && pm::app::kc::kReturn == SDLK_RETURN &&
              pm::app::kc::kKpEnter == SDLK_KP_ENTER && pm::app::kc::kBackspace == SDLK_BACKSPACE &&
              pm::app::kc::kF2 == SDLK_F2 && pm::app::kc::kF3 == SDLK_F3 && pm::app::kc::kF11 == SDLK_F11 &&
              pm::app::kc::kKpMultiply == SDLK_KP_MULTIPLY && pm::app::kc::kKpDivide == SDLK_KP_DIVIDE &&
              pm::app::kc::kEscape == SDLK_ESCAPE && pm::app::kc::kDelete == SDLK_DELETE,
              "keymap.hpp uses SDL's keycodes");

// The action a key is bound to (an index of `pm::app::KeyAction`), or -1.
int action_of(const pm::app::KeyTable &keys, SDL_Keycode key) {
    for (std::size_t a = 0; a < pm::app::kKeyActions; ++a) {
        if (key != 0 && (keys[a][0] == key || keys[a][1] == key)) {
            return static_cast<int>(a);
        }
    }
    return -1;
}

// The keypad code a key stands for, or 0xFF: the keys of the actions (`keys`), else the digit keys.
std::uint8_t key_code(const pm::app::KeyTable &keys, SDL_Keycode key) {
    const int action = action_of(keys, key);
    if (action >= 0 && pm::app::keypad_code_of(static_cast<std::size_t>(action)) != 0xFF) {
        return pm::app::keypad_code_of(static_cast<std::size_t>(action));
    }
    if (key >= SDLK_0 && key <= SDLK_9) {
        return static_cast<std::uint8_t>(key - SDLK_0);
    }
    if (key >= SDLK_KP_1 && key <= SDLK_KP_9) {
        return static_cast<std::uint8_t>(key - SDLK_KP_1 + 1);
    }
    return key == SDLK_KP_0 ? 0x00 : 0xFF;
}

// The words on a key cap: SDL's name of the key, in capitals, a few shortened.
std::string key_cap_name(int code) {
    std::string name = SDL_GetKeyName(static_cast<SDL_Keycode>(code));
    for (char &c : name) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    if (name == "RETURN") {
        return "ENTER";
    }
    if (name == "KEYPAD ENTER") {
        return "KP ENTER";
    }
    return name.empty() ? "KEY" : name;
}

// The kind of pad an open controller is (for the Controls page).
pm::app::Device device_of(SDL_GameController *c) {
    switch (SDL_GameControllerGetType(c)) {
    case SDL_CONTROLLER_TYPE_XBOX360:
    case SDL_CONTROLLER_TYPE_XBOXONE:
        return pm::app::Device::kXbox;
    case SDL_CONTROLLER_TYPE_PS4:
        return pm::app::Device::kDualShock4;
    case SDL_CONTROLLER_TYPE_PS5:
        return pm::app::Device::kDualSense;
    default:
        return pm::app::Device::kOtherPad;
    }
}

// What a button of a pad is to the game, or kCount for none.
pm::app::PadInput pad_input(Uint8 button) {
    using pm::app::PadInput;
    switch (button) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP:
        return PadInput::kDpadUp;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
        return PadInput::kDpadDown;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
        return PadInput::kDpadLeft;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
        return PadInput::kDpadRight;
    case SDL_CONTROLLER_BUTTON_START:
        return PadInput::kStart;
    case SDL_CONTROLLER_BUTTON_X: // PlayStation: square
        return PadInput::kPause;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
        return PadInput::kPlayers;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
        return PadInput::kLevel;
    case SDL_CONTROLLER_BUTTON_Y: // PlayStation: triangle
        return PadInput::kReset;
    default:
        return PadInput::kCount;
    }
}

// SDL's virtual pads, for the tests of plugging in and out (`--push VPAD_...`): real events without a real pad.
class VirtualPads {
  public:
    void run(const std::string &token) {
        if (token.compare(0, 5, "VPAD_") != 0) {
            return;
        }
        std::vector<std::string> part;
        for (std::size_t at = 0; at <= token.size();) {
            const std::size_t end = std::min(token.find(':', at), token.size());
            part.push_back(token.substr(at, end - at));
            at = end + 1;
        }
        if (part.size() < 2) {
            return;
        }
        if (part[0] == "VPAD_PLUG") {
            plug(part[1]);
            return;
        }
        const std::size_t n = static_cast<std::size_t>(std::atoi(part[1].c_str()));
        if (n < 1 || n > ids_.size()) {
            return;
        }
        const SDL_JoystickID id = ids_[n - 1];
        if (part[0] == "VPAD_UNPLUG") {
            for (int i = 0; i < SDL_NumJoysticks(); ++i) {
                if (SDL_JoystickGetDeviceInstanceID(i) == id) {
                    SDL_JoystickDetachVirtual(i);
                    return;
                }
            }
            return;
        }
        SDL_Joystick *joystick = SDL_JoystickFromInstanceID(id);
        if (joystick == nullptr || part.size() < 3) {
            return;
        }
        if (part[0] == "VPAD_AXIS" && part.size() == 4) {
            SDL_JoystickSetVirtualAxis(joystick, part[2] == "y" ? SDL_CONTROLLER_AXIS_LEFTY : SDL_CONTROLLER_AXIS_LEFTX,
                                       static_cast<Sint16>(std::atoi(part[3].c_str())));
            return;
        }
        const SDL_GameControllerButton button = SDL_GameControllerGetButtonFromString(part[2].c_str());
        if (button != SDL_CONTROLLER_BUTTON_INVALID) {
            SDL_JoystickSetVirtualButton(joystick, button, part[0] == "VPAD_DOWN" ? 1 : 0);
        }
    }

  private:
    void plug(const std::string &kind) {
        SDL_VirtualJoystickDesc desc = {};
        desc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
        desc.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
        desc.naxes = SDL_CONTROLLER_AXIS_MAX;
        desc.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
        desc.vendor_id = kind == "xbox" ? 0x045E : 0x054C;
        desc.product_id = kind == "xbox" ? 0x02EA : kind == "ds4" ? 0x09CC : 0x0CE6;
        desc.userdata = reinterpret_cast<void *>(static_cast<std::uintptr_t>(ids_.size() + 1)); // the n of `VPAD_...`
        if (kind != "xbox") { // an Xbox pad has no light bar
            desc.SetLED = [](void *pad, Uint8 r, Uint8 g, Uint8 b) -> int {
                std::printf("light pad %d: %u %u %u%c", static_cast<int>(reinterpret_cast<std::uintptr_t>(pad)),
                            static_cast<unsigned>(r), static_cast<unsigned>(g), static_cast<unsigned>(b), 10);
                return 0;
            };
        }
        desc.Rumble = [](void *pad, Uint16 low, Uint16 high) -> int { // what the motors were told
            std::printf("rumble pad %d: %u %u%c", static_cast<int>(reinterpret_cast<std::uintptr_t>(pad)),
                        static_cast<unsigned>(low), static_cast<unsigned>(high), 10);
            return 0;
        };
        const int index = SDL_JoystickAttachVirtualEx(&desc);
        if (index < 0) {
            std::fprintf(stderr, "virtual pad: %s\n", SDL_GetError());
            return;
        }
        ids_.push_back(SDL_JoystickGetDeviceInstanceID(index));
    }
    std::vector<SDL_JoystickID> ids_;
};

} // namespace

int main(int argc, char **argv) {
    Options options;
    if (!parse(argc, argv, options)) {
        return 2;
    }
    std::vector<std::uint8_t> rom;
    if (!obtain(
            options, options.rom_path, rom, [](const std::vector<std::uint8_t> &d) { return pm::rom_is_valid({d.data(), d.size()}); },
            L"Choose your Pac-Man cartridge image (Atari 5200, 16,384 bytes)",
            L"Cartridge images (*.a52;*.bin;*.rom)\0*.a52;*.bin;*.rom\0All files\0*.*\0", "Pac-Man.a52")) {
        return refuse(options, options.rom_path,
                      "is missing or is not the supported Pac-Man cartridge image (16,384 bytes)");
    }
    const std::string firmware_path =
        !options.firmware_path.empty() ? options.firmware_path : beside(options.rom_path, "5200.rom");
    std::vector<std::uint8_t> firmware;
    std::string firmware_file = firmware_path;
    if (!obtain(
            options, firmware_file, firmware,
            [](const std::vector<std::uint8_t> &d) { return pm::firmware_is_valid({d.data(), d.size()}); },
            L"Choose the Atari 5200 console firmware, 5200.rom (2,048 bytes)",
            L"Firmware (*.rom;*.bin)\0*.rom;*.bin\0All files\0*.*\0", "5200.rom")) {
        return refuse(options, firmware_path,
                      "is missing or is not the supported console firmware, 5200.rom (2,048 bytes)");
    }
    if (options.headless) {
        SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
        SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    }
    SDL_SetMainReady();
    if (options.headless) { // no window has the keyboard's focus in a test run: the pads' presses count all the same
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    }
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2"); // real pixels on a scaled screen, not a blurred enlargement
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER) != 0) {
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    constexpr int kWidth = static_cast<int>(pm::hw::kFrameWidth);
    constexpr int kHeight = static_cast<int>(pm::hw::kFrameHeight);
    pm::app::Menu menu;
    // The settings file (docs/saved-settings.md): read before the window is made; the command line wins over it. The
    // program's own folder holds it; a headless run (the tests) uses a file only when `--settings` names one.
    std::string settings_path = options.settings_path;
    if (settings_path.empty() && !options.headless && !options.no_settings) {
        char *base = SDL_GetBasePath();
        if (base != nullptr) {
            settings_path = std::string(base) + "save/settings.ini";
            SDL_free(base);
        }
    }
    pm::app::Settings file_settings; // what the file holds (the defaults where it holds nothing)
    pm::app::SettingsGiven file_given;
    bool settings_unsaveable = false; // settings are on but nothing can be written: the player is told
    if (!settings_path.empty() && !options.no_settings) {
        std::string text;
        if (pm::app::read_settings_text(settings_path, text)) {
            file_given = pm::app::parse_settings(text, file_settings);
        }
        settings_unsaveable = !pm::app::can_write_settings(settings_path);
        if (settings_unsaveable) {
            std::fprintf(stderr, "settings cannot be saved: %s is not writable%c", settings_path.c_str(), 10);
            std::printf("settings cannot be saved%c", 10);
        }
    }
    const bool settings_on = !settings_path.empty() && !options.no_settings;
    bool borderless_now = !options.headless; // the default: borderless fullscreen (a headless run has no window)
    if (settings_on && file_given.borderless) {
        borderless_now = file_settings.borderless;
    }
    if (options.windowed) {
        borderless_now = false;
    }
    bool unlocked_now = options.unlocked; // the default: unlocked
    if (settings_on && file_given.unlocked && !options.fps_given) {
        unlocked_now = file_settings.unlocked;
    }
    const bool start_fullscreen = borderless_now && !options.headless;
    menu.set_borderless(borderless_now);
    menu.set_unlocked(unlocked_now);
    menu.set_save_failed(settings_unsaveable);
    if (settings_on && file_given.volume) {
        menu.set_volume(file_settings.volume);
    }
    if (settings_on && file_given.mute) {
        menu.set_mute(file_settings.mute);
    }
    if (settings_on && file_given.filter) {
        menu.set_filter(file_settings.filter);
    }
    menu.set_key_namer(key_cap_name);
    if (settings_on) { // the keys the player chose (C3); the file words them, SDL knows the names
        menu.set_keys(pm::app::keys_from_text(file_settings.key_text, [](const std::string &word) {
            const SDL_Keycode code = SDL_GetKeyFromName(word.c_str());
            return code == SDLK_UNKNOWN ? 0 : static_cast<int>(code);
        }));
    }
    const pm::app::KeyTable &bound_keys = menu.keys(); // what the keyboard code below reads
    pm::app::KeyTable seen_keys = menu.keys();
    if (settings_on && file_given.vibration) {
        menu.set_vibration(file_settings.vibration);
    }
    if (settings_on && file_given.light_bar) {
        menu.set_light_bar(file_settings.light_bar);
    }
    if (settings_on && file_given.pause_on_focus_loss) {
        menu.set_focus_pause(file_settings.pause_on_focus_loss);
    }
    if (settings_on && file_given.frame_counter) {
        menu.set_frame_counter(file_settings.frame_counter);
    }
    if (settings_on && file_given.sharp) {
        menu.set_sharp(file_settings.sharp);
    }
    pm::app::SoundStage sound; // the Sound page's volume and mute, applied to the samples handed to the speaker
    sound.set_volume(menu.volume());
    sound.set_mute(menu.mute());
    sound.snap(); // the saved setting from the first sample
    pm::app::Presenter presenter(kWidth, kHeight);
    presenter.set_sharp(menu.sharp());
    // (a headless run has no window to speak of: SDL's renderer, without asking for OpenGL, unless a test does)
    const pm::app::Presenter::Choice picture_choice =
        options.headless && options.picture == pm::app::Presenter::Choice::kAuto ? pm::app::Presenter::Choice::kSdl
                                                                                 : options.picture;
    if (!presenter.open("Pac-Man 5200 (port)", kWidth * options.scale, kHeight * options.scale,
                        SDL_WINDOW_RESIZABLE |
                            (start_fullscreen ? static_cast<Uint32>(SDL_WINDOW_FULLSCREEN_DESKTOP) : 0u),
                        picture_choice)) {
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window *const window = presenter.window();
    // The window goes back to where it was last (when that is still on a screen), and its place is noted whenever it
    // is about to stop being a window: on the way to fullscreen and at the end.
    const auto restore_window = [&]() {
        if (!settings_on) {
            return false;
        }
        for (int d = 0; d < SDL_GetNumVideoDisplays(); ++d) {
            SDL_Rect r = {};
            if (SDL_GetDisplayBounds(d, &r) == 0 &&
                pm::app::window_reachable(file_settings, r.x, r.y, r.w, r.h)) {
                if (!options.scale_given) {
                    SDL_SetWindowSize(window, file_settings.window_w < r.w ? file_settings.window_w : r.w,
                                      file_settings.window_h < r.h ? file_settings.window_h : r.h);
                }
                SDL_SetWindowPosition(window, file_settings.window_x, file_settings.window_y);
                return true;
            }
        }
        return false;
    };
    const auto note_window = [&]() { // true when the noted place changed
        const Uint32 away = SDL_WINDOW_FULLSCREEN | SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_MINIMIZED |
                            SDL_WINDOW_MAXIMIZED;
        if (!settings_on || (SDL_GetWindowFlags(window) & away) != 0) {
            return false;
        }
        pm::app::Settings now = file_settings;
        SDL_GetWindowPosition(window, &now.window_x, &now.window_y);
        SDL_GetWindowSize(window, &now.window_w, &now.window_h);
        now.window_known = true;
        const bool changed = !file_settings.window_known || now.window_x != file_settings.window_x ||
                             now.window_y != file_settings.window_y || now.window_w != file_settings.window_w ||
                             now.window_h != file_settings.window_h;
        file_settings = now;
        return changed;
    };
    if (!start_fullscreen) {
        restore_window();
    }
    SDL_ShowCursor(start_fullscreen ? SDL_DISABLE : SDL_ENABLE); // nothing is clicked: no pointer over the full screen
    // The CRT shader (Step 75): the menu's choice, or `--crt`; the presets are in the program's own folder.
    const char *const crt_names[4] = {"off", "aperture", "zfast", "guest"};
    const char *const crt_files[4] = {"", "crt-aperture.slangp", "zfast-crt-composite.slangp",
                                      "crt-guest-advanced-ntsc.slangp"};
    int crt_now = settings_on && file_given.crt ? file_settings.crt : 0;
    if (!options.crt.empty()) {
        int found = -1;
        for (int k = 0; k < 4; ++k) {
            found = options.crt == crt_names[k] ? k : found;
        }
        if (found < 0) {
            std::fprintf(stderr, "unknown shader %s (off, aperture, zfast, guest)%c", options.crt.c_str(), 10);
        } else {
            crt_now = found;
        }
    }
    menu.set_crt_available(presenter.uses_gl());
    int crt_applied = 0;
    // Draws the picture through shader `mode` (0: plainly). False with the reason when the shader cannot be used.
    const auto apply_crt = [&](int mode, std::string &error) {
        crt_applied = mode;
        presenter.clear_crt();
        if (mode == 0) {
            return true;
        }
        if (!presenter.uses_gl()) {
            error = "the picture path has no OpenGL 4.5";
            return false;
        }
        char *base = SDL_GetBasePath();
        const std::string folder = std::string(base != nullptr ? base : "") + "third-party/crt-shaders/crt/";
        SDL_free(base);
        return presenter.set_crt(folder + crt_files[mode], error);
    };
    {
        std::string error;
        if (crt_now != 0 && !apply_crt(crt_now, error)) {
            std::fprintf(stderr, "CRT shader %s not used: %s%c", crt_names[crt_now], error.c_str(), 10);
            crt_now = 0;
            crt_applied = 0;
        } else if (crt_now != 0 && options.stats) {
            std::printf("crt shader: %s%c", crt_names[crt_now], 10);
        }
        menu.set_crt(crt_now);
    }
    if (!presenter.gl_failure().empty()) {
        std::fprintf(stderr, "OpenGL 4.5 is not used: %s\n", presenter.gl_failure().c_str());
    }
    if (options.stats) {
        std::printf("picture: %s%c", presenter.uses_gl() ? "OpenGL 4.5" : "SDL renderer", 10);
    }
    SDL_Surface *surface = SDL_CreateRGBSurface(0, kWidth, kHeight, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0);
    if (surface == nullptr) {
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
    // The gamepads: SDL reports each one that is plugged in (those there at the start as well) and unplugged
    pm::app::Pads pads;
    SDL_GameController *controllers[pm::app::Pads::kPlaces] = {};
    pm::app::Device pad_kinds[pm::app::Pads::kPlaces] = {pm::app::Device::kOtherPad, pm::app::Device::kOtherPad};
    if (!options.device.empty()) { // the device named on the command line is the one in use at the start
        menu.set_device(options.device == "xbox"        ? pm::app::Device::kXbox
                        : options.device == "ds4"       ? pm::app::Device::kDualShock4
                        : options.device == "dualsense" ? pm::app::Device::kDualSense
                        : options.device == "pad"       ? pm::app::Device::kOtherPad
                                                        : pm::app::Device::kKeyboard);
    }

    const pm::Tables tables = {rom.data()};
    static pm::hw::Machine machine(tables, firmware.data());
    machine.power_on(); // the console's firmware runs first (in the machine's timing shadow)

    pm::hw::Stick stick;
    std::uint8_t pending_key = pm::hw::kNoKey;
    std::vector<std::int16_t> samples(kSamplesPerFrameMax);
    std::vector<std::int16_t> filtered(kSamplesPerFrameMax + 8);
    pm::app::OutputFilter output_filter; // the Sound page's filter: Off, Soft, Warm
    machine.enable_hq_audio(true);
    long frame = 0;
    bool high_score_due = true; // G10: the saved best score is put back once the game has started
    std::uint64_t rng = static_cast<std::uint64_t>(options.fuzz >= 0 ? options.fuzz : 0) * 2862933555777941757ULL + 1;
    struct Stats {
        double frame_ms_max = 0;
        double frame_ms_total = 0;
        Uint32 queued_min = 0xFFFFFFFFu;
        Uint32 queued_max = 0;
        unsigned underruns = 0;
        unsigned catch_ups = 0;
        unsigned deaths = 0; // Pac-Man's deaths (the death sequence begins)
        int peak = 0;        // the largest sample handed to the speaker (after the Sound page's volume)
    } stats;
    std::uint8_t last_death_phase = 0;
    const std::uint64_t started = SDL_GetPerformanceCounter();
    bool running = true;
    const double ticks_per_second = static_cast<double>(SDL_GetPerformanceFrequency());
    double next_frame = static_cast<double>(SDL_GetPerformanceCounter()) / ticks_per_second;
    unsigned pending_intermission =
        options.intermission;   // 1 to 3: the menu asked for it; played as soon as a game is in play
    int pending_size_w = 0, pending_size_h = 0; // P2: the window size the Resolution row chose
    bool apply_display = false; // the menu or F11 changed borderless fullscreen / windowed
    // The notice over the bottom of the picture (something cannot be saved, or was put aside): two lines for 8 seconds.
    const char *notice1 = settings_unsaveable ? "SETTINGS CANNOT BE SAVED" : nullptr;
    const char *notice2 = "THE GAME FOLDER IS NOT WRITABLE";
    double notice_until = settings_unsaveable ? 8.0 : 0.0; // seconds after the start
    const auto show_notice = [&](const char *line1, const char *line2) {
        notice1 = line1;
        notice2 = line2;
        notice_until = static_cast<double>(SDL_GetPerformanceCounter() - started) /
                           static_cast<double>(SDL_GetPerformanceFrequency()) +
                       8.0;
    };
    bool seen_borderless = menu.borderless(), seen_unlocked = menu.unlocked();
    int seen_volume = menu.volume(), seen_filter = menu.filter(), seen_crt = menu.crt();
    bool seen_mute = menu.mute();
    int seen_vibration = menu.vibration();
    int seen_light = menu.light_bar();
    bool seen_focus_pause = menu.focus_pause();
    bool seen_counter = menu.frame_counter();
    bool seen_sharp = menu.sharp();
    // A setting the player changed (the menu, F11) is written at once, with the other settings as the file has them.
    const auto settings_sync = [&]() {
        if (!settings_on ||
            (menu.borderless() == seen_borderless && menu.unlocked() == seen_unlocked && menu.volume() == seen_volume &&
             menu.mute() == seen_mute && menu.filter() == seen_filter && menu.crt() == seen_crt &&
             menu.vibration() == seen_vibration && menu.light_bar() == seen_light &&
             menu.focus_pause() == seen_focus_pause && menu.frame_counter() == seen_counter && menu.sharp() == seen_sharp && menu.keys() == seen_keys)) {
            return;
        }
        if (menu.filter() != seen_filter) {
            file_settings.filter = menu.filter();
        }
        if (menu.crt() != seen_crt) {
            file_settings.crt = menu.crt();
        }
        seen_crt = menu.crt();
        seen_filter = menu.filter();
        if (menu.vibration() != seen_vibration) {
            file_settings.vibration = menu.vibration();
        }
        seen_vibration = menu.vibration();
        if (menu.light_bar() != seen_light) {
            file_settings.light_bar = menu.light_bar();
        }
        seen_light = menu.light_bar();
        if (!(menu.keys() == seen_keys)) {
            seen_keys = menu.keys();
            for (std::size_t a = 0; a < pm::app::kKeyActions; ++a) {
                for (std::size_t slot = 0; slot < 2; ++slot) {
                    file_settings.key_text[a][slot] = seen_keys[a][slot] == 0 ? "none" : SDL_GetKeyName(seen_keys[a][slot]);
                }
            }
        }
        if (menu.frame_counter() != seen_counter) {
            file_settings.frame_counter = menu.frame_counter();
        }
        seen_counter = menu.frame_counter();
        if (menu.sharp() != seen_sharp) {
            file_settings.sharp = menu.sharp();
            presenter.set_sharp(menu.sharp());
        }
        seen_sharp = menu.sharp();
        if (menu.focus_pause() != seen_focus_pause) {
            file_settings.pause_on_focus_loss = menu.focus_pause();
        }
        seen_focus_pause = menu.focus_pause();
        if (menu.volume() != seen_volume) {
            file_settings.volume = menu.volume();
        }
        if (menu.mute() != seen_mute) {
            file_settings.mute = menu.mute();
        }
        seen_volume = menu.volume();
        seen_mute = menu.mute();
        if (menu.borderless() != seen_borderless) {
            file_settings.borderless = menu.borderless();
        }
        if (menu.unlocked() != seen_unlocked) {
            file_settings.unlocked = menu.unlocked();
        }
        seen_borderless = menu.borderless();
        seen_unlocked = menu.unlocked();
        if (!pm::app::write_settings_file(settings_path, file_settings) && !settings_unsaveable) {
            settings_unsaveable = true;
            menu.set_save_failed(true);
            show_notice("SETTINGS CANNOT BE SAVED", "THE GAME FOLDER IS NOT WRITABLE");
            std::fprintf(stderr, "settings cannot be saved: %s%c", settings_path.c_str(), 10);
        }
    };
    double counter_pps = 0; // P11: pictures shown in the last second
    long counter_n = 0;
    Uint64 counter_mark = SDL_GetPerformanceCounter();
    const auto count_picture = [&]() {
        ++counter_n;
        const Uint64 now_c = SDL_GetPerformanceCounter();
        if (static_cast<double>(now_c - counter_mark) >= ticks_per_second) {
            counter_pps = static_cast<double>(counter_n) * ticks_per_second / static_cast<double>(now_c - counter_mark);
            counter_n = 0;
            counter_mark = now_c;
        }
    };
    // The notice drawn over the picture (`scale` canvas pixels to a pixel of the machine's picture).
    const auto draw_notice = [&](std::uint32_t *pixels, int w, int h, int scale, bool always = false) {
        const double since = static_cast<double>(SDL_GetPerformanceCounter() - started) / ticks_per_second;
        bool drawn = false;
        if (menu.frame_counter()) { // P11: the pictures shown each second, top left
            const pm::app::Canvas readout = {pixels, w, h};
            char text[48];
            std::snprintf(text, sizeof text, "%.0f PICTURES A SECOND", counter_pps);
            readout.fill(2 * scale, 2 * scale, static_cast<int>(std::strlen(text)) * 8 * scale + 4 * scale, 11 * scale, 0x000000);
            readout.text(4 * scale, 4 * scale, text, scale, 0xFFFFFF);
            drawn = true;
        }
        if (notice1 == nullptr || (!always && since > notice_until)) {
            return drawn;
        }
        const pm::app::Canvas canvas = {pixels, w, h};
        const int y = h - 22 * scale;
        canvas.fill(0, y - 2 * scale, w, 20 * scale, 0x300000);
        canvas.text(4 * scale, y, notice1, scale, 0xFFE000);
        canvas.text(4 * scale, y + 9 * scale, notice2, scale, 0xFFFFFF);
        return true;
    };
    pm::app::Starter starter = pm::app::Starter::kUnknown; // who pressed the game's START: that one is player 1
    const auto two_players = [&]() { return machine.in_game() && machine.ram().two_player_flag != 0; };
    const auto keyboard_first = [&]() { return starter == pm::app::Starter::kKeyboard && two_players(); };
    // The pads' motors: with two pads only that of the player in turn runs (`pad_rumbles`). Sent when it changes, and
    // again every 100 ms while a motor runs (the order runs out by itself after 300 ms, so nothing is left running if
    // the program stops answering).
    pm::app::Haptics haptics;
    pm::app::Rumble motors_sent;
    Uint32 motors_sent_at = 0;
    int motors_sent_to = 0;   // the player in turn at the last order
    bool has_rumbled = false; // for `WAIT_RUMBLE`
    const auto send_rumble = [&](pm::app::Rumble r, int player = 0) {
        const bool running_still = r != pm::app::Rumble() && SDL_GetTicks() - motors_sent_at >= 100;
        if (r == motors_sent && player == motors_sent_to && !running_still) {
            return;
        }
        motors_sent = r;
        motors_sent_at = SDL_GetTicks();
        motors_sent_to = player;
        has_rumbled = has_rumbled || (r.strong == 255 && r.weak == 255); // (an achievement's pulse is not)
        for (int place = 0; place < pm::app::Pads::kPlaces; ++place) {
            if (controllers[place] != nullptr) {
                const pm::app::Rumble its =
                    pm::app::pad_rumbles(place, player, pads.connected(), keyboard_first()) ? r : pm::app::Rumble();
                // a DualSense takes the program's own report (`ds5_rumble_report`); SDL's order for the others,
                // and where that report is refused
                SDL_GameController *c = controllers[place];
                const pm::app::Ds5Report report = pm::app::ds5_rumble_report(its);
                const bool own_report =
                    SDL_GameControllerGetType(c) == SDL_CONTROLLER_TYPE_PS5 &&
                    SDL_GameControllerHasRumble(c) == SDL_TRUE &&
                    SDL_GameControllerSendEffect(c, report.data(), static_cast<int>(report.size())) == 0;
                if (!own_report) {
                    SDL_GameControllerRumble(c, static_cast<Uint16>(its.strong * 257),
                                             static_cast<Uint16>(its.weak * 257), its != pm::app::Rumble() ? 300 : 0);
                }
            }
        }
    };
    // After a frame of the game: the motors follow what happened in it (the game is only read).
    const auto follow_game = [&]() {
        const pm::Ram &ram = machine.ram();
        if (!machine.in_game() || ram.pause_flag != 0) {
            haptics.rest();
            send_rumble(pm::app::Rumble());
            return;
        }
        pm::app::HapticsSnapshot now;
        now.player = ram.current_player & 1;
        now.pellets = ram.pellet_mask[now.player];
        for (std::size_t i = 0; i < now.eaten.size(); ++i) {
            now.eaten[i] = ram.ghost_mode[i] == 0x42; // eyes setting out
        }
        now.dying = ram.death_phase != 0;
        now.extra_life = ram.extra_life_awarded[now.player] != 0;
        for (const std::uint8_t mode : ram.ghost_mode) {
            now.frightened = now.frightened || (mode & pm::ghost_mode::kFrightenedBit) != 0;
        }
        now.board_cleared = ram.board_cleared != 0;
        send_rumble(pm::app::at_level(haptics.step(now), menu.vibration()), now.player);
    };
    // The achievements (docs/achievements.md): watched after each frame, the game only read, and kept in a sealed
    // file (`achievement_file.hpp`). Neither in a run that forces a board clear (`--intermission`). As with the
    // settings, a headless run uses a file only when one is named. Test runs print what is read and earned.
    pm::app::Achievements achievements;
    pm::app::Toasts toasts; // an achievement earned is announced: a notice in the picture, a chime, the pads (Step 71)
    pm::app::Chime chime;
    const bool achievements_watched = options.intermission == 0;
    std::string achievements_path = options.achievements_path;
    if (achievements_path.empty() && !options.headless) {
        char *base = SDL_GetBasePath();
        if (base != nullptr) {
            achievements_path = std::string(base) + "save/achievements.pma";
            SDL_free(base);
        }
    }
    pm::app::AchievementStore store;
    if (achievements_watched && !options.no_settings && !achievements_path.empty()) {
        pm::app::AchievementProgress kept;
        switch (store.open(achievements_path, kept)) {
        case pm::app::AchievementStore::Load::kNone:
            break;
        case pm::app::AchievementStore::Load::kLoaded: {
            unsigned earned = 0;
            for (std::size_t i = 0; i < pm::app::kAchievementCount; ++i) {
                earned += kept.unlocked >> i & 1u;
            }
            if (options.stats) {
                std::printf("achievements read: %u earned, %u dots%c", earned, static_cast<unsigned>(kept.dots), 10);
            }
            break;
        }
        case pm::app::AchievementStore::Load::kPutAside:
            std::fprintf(stderr, "%s was not taken: put aside as achievements.bad%c", achievements_path.c_str(), 10);
            std::printf("achievements file put aside%c", 10);
            show_notice("ACHIEVEMENTS FILE NOT VALID", "KEPT AS ACHIEVEMENTS.BAD");
            break;
        case pm::app::AchievementStore::Load::kUnreadable:
            std::fprintf(stderr, "%s cannot be read: achievements are not saved%c", achievements_path.c_str(), 10);
            std::printf("achievements cannot be saved%c", 10);
            show_notice("ACHIEVEMENTS CANNOT BE SAVED", "THE FILE CANNOT BE READ");
            menu.set_achievements_unsaved(true);
            break;
        }
        achievements.set_progress(kept);
    }
    const auto achievements_failed = [&]() {
        std::fprintf(stderr, "achievements cannot be saved: %s%c", achievements_path.c_str(), 10);
        std::printf("achievements cannot be saved%c", 10);
        menu.set_achievements_unsaved(true);
        if (!settings_unsaveable) { // (else the player has been told that nothing can be written)
            show_notice("ACHIEVEMENTS CANNOT BE SAVED", "THE FILE IS NOT WRITABLE");
        }
    };
    const auto save_achievements = [&]() {
        if (!store.flush(achievements.progress())) {
            achievements_failed();
        }
    };
    const auto watch_achievements = [&]() {
        if (!achievements_watched || machine.in_intermission()) {
            return;
        }
        achievements.step(pm::app::snapshot_of(machine.ram(), machine.settled()),
                          static_cast<std::uint32_t>(std::time(nullptr)));
        for (const pm::app::Achievement a : achievements.take()) {
            if (options.stats) {
                std::printf("achievement: %s%c", pm::app::kAchievements[static_cast<std::size_t>(a)].name, 10);
            }
            toasts.push(a);
            chime.start();
            haptics.achievement(); // the settings of the Controls page apply, as to the game's own effects
        }
        if (!store.tick(achievements.progress())) {
            achievements_failed();
        }
    };
    // The light bars: the colour of this moment, sent when it changes (also in the menu, where a new setting is seen
    // at once).
    pm::app::Colour lights_sent[pm::app::Pads::kPlaces];
    bool lights_known[pm::app::Pads::kPlaces] = {};
    const auto send_light = [&](int place, pm::app::Colour colour) {
        if (controllers[place] == nullptr || SDL_GameControllerHasLED(controllers[place]) != SDL_TRUE ||
            (lights_known[place] && lights_sent[place] == colour)) {
            return;
        }
        lights_sent[place] = colour;
        lights_known[place] = true;
        SDL_GameControllerSetLED(controllers[place], colour.r, colour.g, colour.b);
        // SDL's light order to a DualSense says nothing of the motors, which the program drives itself: while they run,
        // their order is given again after it.
        if (SDL_GameControllerGetType(controllers[place]) == SDL_CONTROLLER_TYPE_PS5 &&
            motors_sent != pm::app::Rumble() &&
            pm::app::pad_rumbles(place, motors_sent_to, pads.connected(), keyboard_first())) {
            const pm::app::Ds5Report report = pm::app::ds5_rumble_report(motors_sent);
            SDL_GameControllerSendEffect(controllers[place], report.data(), static_cast<int>(report.size()));
        }
    };
    const auto update_lights = [&]() {
        const pm::Ram &ram = machine.ram();
        const pm::app::Standing standing = menu.is_open()        ? pm::app::Standing::kMenu
                                           : !machine.in_game()  ? pm::app::Standing::kTitle
                                           : ram.pause_flag != 0 ? pm::app::Standing::kGamePaused
                                                                 : pm::app::Standing::kPlaying;
        for (int place = 0; place < pm::app::Pads::kPlaces; ++place) {
            const pm::app::Colour colour = pm::app::pad_colour(
                standing, haptics.colour(), place, ram.current_player & 1, pads.connected(), keyboard_first());
            send_light(place, pm::app::at_level(colour, menu.light_bar()));
        }
    };
    const auto open_menu = [&]() {
        menu.open();
        SDL_ShowCursor(SDL_ENABLE); // the mouse works in the menu, also over the full screen
        save_achievements();
        menu.set_achievements(achievements.progress());
        haptics.rest();
        send_rumble(pm::app::Rumble());
        stick = pm::hw::Stick();
        pending_key = pm::hw::kNoKey;
        if (audio != 0) { // the game stops, and with it the sound
            SDL_PauseAudioDevice(audio, 1);
            SDL_ClearQueuedAudio(audio);
        }
    };
    SDL_JoystickID last_pad = -1; // the pad whose button or stick was used last
    const auto tell_pads = [&]() {
        bool can_rumble = false, has_light = false;
        for (SDL_GameController *c : controllers) {
            can_rumble = can_rumble || (c != nullptr && SDL_GameControllerHasRumble(c) == SDL_TRUE);
            has_light = has_light || (c != nullptr && SDL_GameControllerHasLED(c) == SDL_TRUE);
        }
        menu.set_pads(pads.connected(), pads.place_of(last_pad), can_rumble, has_light);
    };
    // Opens the controller of SDL's device `index` when a place is free for it.
    const auto add_pad = [&](int index) {
        if (options.headless && SDL_JoystickIsVirtual(index) == SDL_FALSE) {
            return; // a test run is not disturbed by (and does not buzz) a real pad that happens to be plugged in
        }
        if (SDL_IsGameController(index) == 0 || pads.connected() == pm::app::Pads::kPlaces ||
            pads.place_of(SDL_JoystickGetDeviceInstanceID(index)) >= 0) {
            return;
        }
        SDL_GameController *c = SDL_GameControllerOpen(index);
        if (c == nullptr) {
            return;
        }
        const int place = pads.connect(SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c)));
        if (place < 0) {
            SDL_GameControllerClose(c);
            return;
        }
        controllers[place] = c;
        lights_known[place] = false;
        pad_kinds[place] = device_of(c);
        if (!options.push_keys.empty()) {
            std::printf("pad %d connected: %s%c", place + 1, pm::app::device_name(pad_kinds[place]), 10);
        }
    };
    const auto remove_pad = [&](SDL_JoystickID id) {
        const int place = pads.disconnect(id);
        if (place < 0) {
            return; // a third pad that had no place
        }
        SDL_GameControllerClose(controllers[place]);
        controllers[place] = nullptr;
        if (starter == pm::app::Starter::kPad && (place == 0 || pads.connected() == 0)) {
            starter = pm::app::Starter::kUnknown; // player 1's pad is gone
        }
        if (!options.push_keys.empty()) {
            std::printf("pad %d disconnected%c", place + 1, 10);
        }
        for (int i = 0; i < SDL_NumJoysticks(); ++i) { // a pad that was waiting takes the place
            if (SDL_JoystickGetDeviceInstanceID(i) != id) {
                add_pad(i);
            }
        }
        if (pads.connected() == 0 && pm::app::is_pad(menu.device())) {
            menu.set_device(pm::app::Device::kKeyboard);
        }
        if (!menu.is_open() && machine.in_game()) { // a player may have lost the pad: the game waits
            open_menu();
            if (!options.push_keys.empty()) {
                std::printf("paused: pad unplugged%c", 10);
            }
        }
    };
    // Player 1's pad becomes player 2's and the other way round (only with two pads).
    const auto swap_pads = [&]() {
        if (pads.connected() != pm::app::Pads::kPlaces) {
            return;
        }
        send_rumble(pm::app::Rumble()); // nothing runs on in a pad that changes its player
        pads.swap_places();
        std::swap(controllers[0], controllers[1]);
        std::swap(pad_kinds[0], pad_kinds[1]);
        lights_known[0] = lights_known[1] = false;
        tell_pads();
        if (!options.push_keys.empty()) {
            std::printf("pads swapped: 1 %s 2 %s%c", pm::app::device_name(pad_kinds[0]),
                        pm::app::device_name(pad_kinds[1]), 10);
        }
    };
    const auto menu_outcome = [&](const pm::app::Outcome &outcome) {
        if (outcome.swap_pads) {
            swap_pads();
        }
        apply_display = apply_display || outcome.display_changed;
        if (outcome.resolution_changed) { // P2: a size from the list makes a window of that size
            menu.set_borderless(false);
            pending_size_w = pm::app::kResolutions[menu.resolution()].w;
            pending_size_h = pm::app::kResolutions[menu.resolution()].h;
            apply_display = true;
        }
        if (outcome.exit) {
            running = false;
        }
        if (outcome.new_game) { // the console's Reset: the firmware runs again and the game starts over at its title screen (settings and achievements stay)
            machine.power_on();
            high_score_due = true;
            pending_key = pm::hw::kNoKey;
            const pm::hw::Stick idle; // the firmware's start-up (the logo and its tune) runs without being shown: the picture begins at the title screen
            long skipped = 0;
            while (skipped < 1500 && !(machine.started() && machine.ram().title_state == 2)) {
                machine.run_frame(pm::hw::make_input(idle, pm::hw::kNoKey, &idle, false), pm::hw::kNoKey, samples.data(), samples.size());
                ++skipped;
            }
            if (!options.push_keys.empty()) {
                std::printf("new game: the machine starts again, %ld start-up frames skipped%c", skipped, 10);
            }
        }
        if (outcome.resume) {
            SDL_ShowCursor(menu.borderless() ? SDL_DISABLE : SDL_ENABLE); // nothing is clicked in the game: no pointer over the full screen
            pads.hold_off(); // what is held now does not reach the game until it is let go
            if (audio != 0) {
                SDL_PauseAudioDevice(audio, 0);
            }
            next_frame = static_cast<double>(SDL_GetPerformanceCounter()) /
                         ticks_per_second; // no catching up for the time spent in the menu
        }
    };
    const auto menu_command = [&](pm::app::Command command) {
        tell_pads();
        menu_outcome(menu.handle(command));
    };
    // The picture of the machine (and the menu over it) on the window (`presenter.hpp`).
    const auto present = [&](const void *pixels, int pitch) {
        presenter.show(pixels, pitch);
        count_picture();
    };
    std::vector<std::uint32_t> overlay(static_cast<std::size_t>(kWidth) *
                                       kHeight); // the picture with the menu (or a notice) drawn over it
    // The picture of the machine as it is, or with the notice of the settings drawn over it.
    const auto present_surface = [&]() {
        std::memcpy(overlay.data(), surface->pixels, overlay.size() * sizeof(std::uint32_t));
        const bool toast = toasts.draw({overlay.data(), kWidth, kHeight}, 1);
        if (draw_notice(overlay.data(), kWidth, kHeight, 1) || toast) {
            present(overlay.data(), kWidth * static_cast<int>(sizeof(std::uint32_t)));
        } else {
            present(surface->pixels, surface->pitch);
        }
    };
    pm::hw::Interpolator interpolator;
    interpolator.set_smoothing(0.35); // spreads the game's uneven steps over a few frames (docs/smooth-motion.md)
    std::vector<std::uint32_t> canvas(static_cast<std::size_t>(pm::hw::Interpolator::kCanvasWidth) *
                                      pm::hw::Interpolator::kCanvasHeight);
    // The unlocked picture follows a steady clock, not the arrival of frames (which jitter with the sound queue and
    // the scheduler): `playhead` counts in frames, advances at the game's own rate with every refresh, and is nudged
    // gently so that it stays half a frame behind the newest frame, which absorbs the jitter.
    long newest_frame = 0; // number of frames given to the interpolator
    double playhead = 0;   // position in frames; the picture is playhead - (newest_frame - 1) of the way
    double refresh_hz = 60.0, refresh_asked = -10.0, last_present = 0,
           next_picture = 0;             // the display's rate caps the pictures
    double compose_s = 0, present_s = 0; // time spent in the unlocked pictures (for --stats)
    long pictures = 0;                   // unlocked pictures drawn
    double last_tick = 0;                // seconds, at the last picture
    const auto present_canvas = [&]() {
        const bool shown = presenter.show_smooth(canvas.data(), static_cast<int>(pm::hw::Interpolator::kCanvasWidth),
                                                 static_cast<int>(pm::hw::Interpolator::kCanvasHeight));
        if (shown) {
            count_picture();
        }
        return shown;
    };
    std::size_t pushed = 0; // how much of `--push` has been fed
    unsigned passes_after_push = 0;
    long wait_from = -1; // the frame `WAIT_FRAMES` began at
    VirtualPads virtual_pads;
    pm::hw::Stick given1, given2; // the sticks the machine was given last (for SHOW)
    const auto show_sticks = [&]() {
        const auto letters = [](const pm::hw::Stick &s) {
            return std::string(s.up ? "U" : "") + (s.down ? "D" : "") + (s.left ? "L" : "") + (s.right ? "R" : "");
        };
        const std::string one = letters(given1);
        const std::string two = letters(given2);
        std::printf("sticks: 1 [%s] 2 [%s]%c", one.c_str(), two.c_str(), 10);
    };
    while (running) {
        if (pushed < options.push_keys.size()) { // the next key of `--push`, as the keyboard would send it
            const std::size_t end = std::min(options.push_keys.find(',', pushed), options.push_keys.size());
            const std::string name = options.push_keys.substr(pushed, end - pushed);
            // (a plain WAIT is one pass of this loop, which is not a fixed time of the game)
            long frames_wanted = 0;
            if (name.rfind("WAIT_FRAMES:", 0) == 0) {
                frames_wanted = std::atol(name.c_str() + 12);
                wait_from = wait_from < 0 ? frame : wait_from;
            }
            const bool waiting = (frames_wanted > 0 && frame - wait_from < frames_wanted) ||
                                 (name == "WAIT_PLAY" && !machine.in_play()) ||
                                 (name == "WAIT_RUMBLE" && !has_rumbled) ||
                                 (name == "WAIT_TITLE" && !(machine.started() && machine.ram().title_state == 2)) ||
                                 (name == "WAIT_TURN2" && !(machine.in_play() && machine.ram().current_player == 1));
            has_rumbled = has_rumbled && !(name == "WAIT_TURN2" && !waiting); // the next wait is for player 2's
            wait_from = waiting ? wait_from : -1;
            pushed = waiting ? pushed : end + 1;
            if (name == "FOCUS_LOST") { // as SDL tells it when another window is chosen
                SDL_Event away = {};
                away.type = SDL_WINDOWEVENT;
                away.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
                SDL_PushEvent(&away);
            }
            if (name == "SHOW") {
                show_sticks();
            } else {
                virtual_pads.run(name);
            }
            static const struct {
                const char *name;
                SDL_Keycode key;
            } names[] = {{"ESC", SDLK_ESCAPE},  {"DOWN", SDLK_DOWN},    {"UP", SDLK_UP},   {"LEFT", SDLK_LEFT},
                         {"RIGHT", SDLK_RIGHT}, {"ENTER", SDLK_RETURN}, {"F11", SDLK_F11}, {"P", SDLK_p}};
            static const struct {
                const char *name;
                SDL_GameControllerButton button;
            } pad_names[] = {{"PAD_BACK", SDL_CONTROLLER_BUTTON_BACK},
                             {"PAD_DOWN", SDL_CONTROLLER_BUTTON_DPAD_DOWN},
                             {"PAD_UP", SDL_CONTROLLER_BUTTON_DPAD_UP},
                             {"PAD_A", SDL_CONTROLLER_BUTTON_A},
                             {"PAD_B", SDL_CONTROLLER_BUTTON_B}};
            if (name.rfind("MOUSE_", 0) == 0) { // the mouse, as SDL tells it: MOUSE_MOVE:x:y, MOUSE_CLICK:x:y (x and y in the picture's own pixels, 336 x 240 is its size; the
                                                // window is that size times the scale), MOUSE_RCLICK, MOUSE_WHEEL:1 (up) or MOUSE_WHEEL:-1
                int ww = 1, wh = 1;
                SDL_GetWindowSize(window, &ww, &wh);
                int px = 0, py = 0, wheel = 0;
                SDL_Event ev = {};
                if (std::sscanf(name.c_str(), "MOUSE_MOVE:%d:%d", &px, &py) == 2) {
                    ev.type = SDL_MOUSEMOTION;
                    ev.motion.x = px * ww / kWidth;
                    ev.motion.y = py * wh / kHeight;
                    SDL_PushEvent(&ev);
                } else if (std::sscanf(name.c_str(), "MOUSE_CLICK:%d:%d", &px, &py) == 2) {
                    ev.type = SDL_MOUSEBUTTONDOWN;
                    ev.button.button = SDL_BUTTON_LEFT;
                    ev.button.x = px * ww / kWidth;
                    ev.button.y = py * wh / kHeight;
                    SDL_PushEvent(&ev);
                } else if (name == "MOUSE_RCLICK") {
                    ev.type = SDL_MOUSEBUTTONDOWN;
                    ev.button.button = SDL_BUTTON_RIGHT;
                    SDL_PushEvent(&ev);
                } else if (std::sscanf(name.c_str(), "MOUSE_WHEEL:%d", &wheel) == 1) {
                    ev.type = SDL_MOUSEWHEEL;
                    ev.wheel.y = wheel;
                    SDL_PushEvent(&ev);
                }
            }
            for (const auto &n : pad_names) { // a pad's button, as a pad would send it
                if (name == n.name) {
                    SDL_Event down = {};
                    down.type = SDL_CONTROLLERBUTTONDOWN;
                    down.cbutton.which = -1; // no pad of SDL's: taken as a first pad of an unknown kind
                    down.cbutton.button = static_cast<Uint8>(n.button);
                    SDL_PushEvent(&down);
                    SDL_Event up = down;
                    up.type = SDL_CONTROLLERBUTTONUP;
                    SDL_PushEvent(&up);
                }
            }
            for (const auto &n : names) {
                if (name == n.name) {
                    SDL_Event down = {};
                    down.type = SDL_KEYDOWN;
                    down.key.keysym.sym = n.key;
                    SDL_PushEvent(&down);
                    SDL_Event up = down;
                    up.type = SDL_KEYUP;
                    SDL_PushEvent(&up);
                }
            }
        }
        if (!options.push_keys.empty() && pushed >= options.push_keys.size() && ++passes_after_push > 5 &&
            menu.is_open()) {
            running = false; // the keys are used up and the menu holds the game still: a test run ends here
        }
        SDL_Event e;
        while (SDL_PollEvent(&e) != 0) {
            if (e.type == SDL_QUIT) {
                running = false;
            } else if (e.type == SDL_WINDOWEVENT) {
                if ((e.window.event == SDL_WINDOWEVENT_FOCUS_LOST || e.window.event == SDL_WINDOWEVENT_MINIMIZED) &&
                    menu.focus_pause() && !menu.is_open() && machine.in_game()) {
                    open_menu();
                }
            } else if (menu.is_open() && (e.type == SDL_MOUSEMOTION || e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEWHEEL)) {
                // C7: the mouse in the menu: moving marks the item under the pointer, the left button does what Enter does (on a value the half of the row
                // decides: Left or Right), the right button goes back, the wheel moves the mark
                int px = 0, py = 0;
                if (e.type == SDL_MOUSEWHEEL) {
                    if (e.wheel.y != 0 && !menu.capturing()) {
                        menu_command(e.wheel.y > 0 ? pm::app::Command::kUp : pm::app::Command::kDown);
                    }
                } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_RIGHT) {
                    menu_command(pm::app::Command::kBack);
                } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
                    if (presenter.window_to_picture(e.button.x, e.button.y, px, py)) {
                        tell_pads();
                        menu_outcome(menu.pointer_click(kWidth, px, py));
                    }
                } else if (e.type == SDL_MOUSEMOTION && presenter.window_to_picture(e.motion.x, e.motion.y, px, py)) {
                    menu.pointer_move(kWidth, px, py);
                }
            } else if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) {
                const bool down = e.type == SDL_KEYDOWN;
                const SDL_Keycode k = e.key.keysym.sym;
                menu.set_device(pm::app::Device::kKeyboard); // the device used last
                if (down && k == SDLK_F11) {
                    menu.set_borderless(!menu.borderless());
                    apply_display = true;
                } else if (menu.is_open()) {
                    if (down) {
                        pm::app::Command c = pm::app::Command::kNone;
                        if (menu.capturing()) { // the Change keys page waits for this key
                            menu.capture_key(static_cast<int>(k));
                            continue;
                        }
                        if (k == SDLK_UP || k == SDLK_w) {
                            c = pm::app::Command::kUp;
                        } else if (k == SDLK_DOWN || k == SDLK_s) {
                            c = pm::app::Command::kDown;
                        } else if (k == SDLK_LEFT || k == SDLK_a) {
                            c = pm::app::Command::kLeft;
                        } else if (k == SDLK_RIGHT || k == SDLK_d) {
                            c = pm::app::Command::kRight;
                        } else if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE) {
                            c = pm::app::Command::kSelect;
                        } else if (k == SDLK_ESCAPE) {
                            c = pm::app::Command::kBack;
                        }
                        menu_command(c);
                    }
                } else if (down && k == SDLK_ESCAPE) {
                    open_menu();
                } else if (down && e.key.repeat != 0) {
                    // a key held since before (since the menu, say) does nothing by repeating itself
                } else if (action_of(bound_keys, k) == static_cast<int>(pm::app::KeyAction::kLeft)) {
                    stick.left = down;
                } else if (action_of(bound_keys, k) == static_cast<int>(pm::app::KeyAction::kRight)) {
                    stick.right = down;
                } else if (action_of(bound_keys, k) == static_cast<int>(pm::app::KeyAction::kUp)) {
                    stick.up = down;
                } else if (action_of(bound_keys, k) == static_cast<int>(pm::app::KeyAction::kDown)) {
                    stick.down = down;
                } else if (down && key_code(bound_keys, k) != 0xFF) {
                    pending_key = key_code(bound_keys, k);
                    starter = pending_key == 0x0C ? pm::app::Starter::kKeyboard : starter;
                }
            } else if (e.type == SDL_CONTROLLERDEVICEADDED) {
                add_pad(e.cdevice.which);
            } else if (e.type == SDL_CONTROLLERDEVICEREMOVED) {
                remove_pad(e.cdevice.which);
            } else if (e.type == SDL_CONTROLLERBUTTONDOWN || e.type == SDL_CONTROLLERBUTTONUP) {
                const bool down = e.type == SDL_CONTROLLERBUTTONDOWN;
                int place = pads.place_of(e.cbutton.which);
                if (place < 0 && e.cbutton.which >= 0) {
                    continue; // a third pad
                }
                menu.set_device(place < 0 ? pm::app::Device::kOtherPad : pad_kinds[place]);
                last_pad = place < 0 ? last_pad : e.cbutton.which;
                place = place < 0 ? 0 : place;
                const bool was_open = menu.is_open();
                const pm::app::PadInput input = pad_input(e.cbutton.button);
                if (input != pm::app::PadInput::kCount) { // followed in the menu too, for the hold-off
                    const std::uint8_t key = pads.set(place, input, down, !was_open);
                    pending_key = key != pm::app::Pads::kNone ? key : pending_key;
                    if (key == 0x0C) { // START: whoever starts the game is player 1
                        starter = pm::app::Starter::kPad;
                        if (place == 1) {
                            swap_pads();
                            place = pads.place_of(e.cbutton.which);
                        }
                    }
                }
                if (!down) {
                    continue;
                }
                if (!was_open) {
                    if (e.cbutton.button == SDL_CONTROLLER_BUTTON_BACK) {
                        open_menu(); // the controller's Back button opens the menu
                    }
                    continue;
                }
                pm::app::Command c = pm::app::Command::kNone;
                switch (e.cbutton.button) {
                case SDL_CONTROLLER_BUTTON_DPAD_UP:
                    c = pm::app::Command::kUp;
                    break;
                case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
                    c = pm::app::Command::kDown;
                    break;
                case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
                    c = pm::app::Command::kLeft;
                    break;
                case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
                    c = pm::app::Command::kRight;
                    break;
                case SDL_CONTROLLER_BUTTON_A:
                case SDL_CONTROLLER_BUTTON_START:
                    c = pm::app::Command::kSelect;
                    break;
                case SDL_CONTROLLER_BUTTON_B:
                case SDL_CONTROLLER_BUTTON_BACK:
                    c = pm::app::Command::kBack;
                    break;
                default:
                    break;
                }
                menu_command(c);
            } else if (e.type == SDL_CONTROLLERAXISMOTION) {
                const int place = pads.place_of(e.caxis.which);
                const bool x = e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX;
                if (place < 0 || (!x && e.caxis.axis != SDL_CONTROLLER_AXIS_LEFTY)) {
                    continue;
                }
                const bool low = e.caxis.value < -pm::app::Pads::kDeadZone;
                const bool high = e.caxis.value > pm::app::Pads::kDeadZone;
                if (!menu.is_open() && (low || high)) {
                    menu.set_device(pad_kinds[place]); // a stick pushed, not one at rest
                    last_pad = e.caxis.which;
                }
                // followed while the menu is open too: a stick held as it closes waits to be let go
                pads.set(place, x ? pm::app::PadInput::kStickLeft : pm::app::PadInput::kStickUp, low, !menu.is_open());
                pads.set(place, x ? pm::app::PadInput::kStickRight : pm::app::PadInput::kStickDown, high,
                         !menu.is_open());
            }
        }
        tell_pads();
        settings_sync();
        if (menu.crt() != crt_applied) { // chosen in the menu
            std::string error;
            const int wanted = menu.crt();
            if (!apply_crt(wanted, error)) {
                std::fprintf(stderr, "CRT shader %s not used: %s%c", crt_names[wanted], error.c_str(), 10);
                show_notice("THE CRT SHADER COULD NOT BE USED", "THE PICTURE STAYS PLAIN");
                menu.set_crt(0);
                crt_applied = 0;
            }
        }
        if (apply_display) {
            apply_display = false;
            SDL_ShowCursor(menu.borderless() && !menu.is_open() ? SDL_DISABLE : SDL_ENABLE);
            if (menu.borderless()) {
                if (note_window()) {
                    pm::app::write_settings_file(settings_path, file_settings);
                }
                SDL_SetWindowFullscreen(window, SDL_WINDOW_FULLSCREEN_DESKTOP);
            } else {
                SDL_SetWindowFullscreen(window, 0);
                SDL_DisplayMode mode = {};
                int w = kWidth * options.scale, h = kHeight * options.scale;
                if (SDL_GetDesktopDisplayMode(0, &mode) == 0) { // a window that fits the desktop
                    while ((w > mode.w * 9 / 10 || h > mode.h * 9 / 10) && w > kWidth) {
                        w -= kWidth;
                        h -= kHeight;
                    }
                }
                if (pending_size_w > 0) { // the Resolution row: that size (kept on the screen it is on)
                    SDL_SetWindowSize(window, pending_size_w, pending_size_h);
                    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
                    pending_size_w = 0;
                    if (note_window()) {
                        pm::app::write_settings_file(settings_path, file_settings);
                    }
                } else if (!restore_window()) {
                    SDL_SetWindowSize(window, w, h);
                    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
                }
            }
        }
        if (!options.headless) { // the Resolution row shows the window's size (or the desktop's in fullscreen)
            int ww = 0, wh = 0;
            SDL_GetWindowSize(window, &ww, &wh);
            menu.set_window_size(ww, wh);
            SDL_DisplayMode dm = {};
            if (SDL_GetDesktopDisplayMode(0, &dm) == 0) {
                menu.set_desktop_size(dm.w, dm.h);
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
        while (running && !menu.is_open() && due() && burst < 4) { // catch up, but not for ever
            std::uint8_t key = pending_key;
            pending_key = pm::hw::kNoKey;
            const std::uint8_t held_reset = pads.tick();
            key = held_reset != pm::app::Pads::kNone ? held_reset : key;
            if (pending_intermission !=
                0) { // from the menu: start a game if none is running, then play the intermission
                if (machine.play_intermission(pending_intermission)) {
                    if (options.stats) {
                        std::printf("intermission %u starts at frame %ld%c", pending_intermission, frame, 10);
                    }
                    pending_intermission = 0;
                } else if (machine.on_title() && machine.started() && frame % 30 == 0) {
                    key = 0x0C; // START
                    starter = pm::app::Starter::kUnknown;
                }
            }
            if (frame == options.start_at || frame == options.restart_at) {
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
            if (!options.push_keys.empty() && key != pm::hw::kNoKey) {
                std::printf("key %02X%c", static_cast<unsigned>(key), 10);
            }
            const pm::app::Sticks sticks =
                pm::app::route(starter, two_players(), pads.connected(), stick, stick, pads.stick(0), pads.stick(1));
            given1 = sticks.first;
            given2 = pm::hw::second_port(sticks.first, &sticks.second, sticks.share);
            const std::size_t n = machine.run_frame(pm::hw::make_input(sticks.first, key, &sticks.second, sticks.share),
                                                    key, samples.data(), samples.size());
            follow_game();
            if (high_score_due && machine.settled()) {
                pm::app::restore_high_score(machine, achievements.progress().best);
                high_score_due = false;
            }
            watch_achievements();
            if (toasts.tick() && options.stats) {
                std::printf("notice: %s%c", pm::app::kAchievements[static_cast<std::size_t>(toasts.current())].name,
                            10);
            }
            const double run_ms = static_cast<double>(SDL_GetPerformanceCounter() - before) * 1000.0 / ticks_per_second;
            stats.deaths += machine.ram().death_phase == 1 && last_death_phase != 1 ? 1u : 0u;
            last_death_phase = machine.ram().death_phase;
            stats.frame_ms_max = run_ms > stats.frame_ms_max ? run_ms : stats.frame_ms_max;
            stats.frame_ms_total += run_ms;
            if (audio != 0) {
                const Uint32 queued = SDL_GetQueuedAudioSize(audio);
                stats.queued_min = queued < stats.queued_min ? queued : stats.queued_min;
                stats.queued_max = queued > stats.queued_max ? queued : stats.queued_max;
                stats.underruns += queued == 0 && frame > 2 ? 1u : 0u;
                // the output filter (Off: the plain samples), then the volume and the mute
                const std::vector<std::int16_t> &hq = machine.hq_audio();
                const std::size_t out_n =
                    output_filter.process(static_cast<pm::app::FilterMode>(menu.filter()), samples.data(), n, hq.data(),
                                          hq.size(), filtered.data());
                const bool chiming = chime.sounding();
                chime.mix(filtered.data(), out_n); // before the volume and the mute: both apply to it
                if (chiming && !chime.sounding() && options.stats) {
                    std::printf("chime played%c", 10);
                }
                sound.set_volume(menu.volume());
                sound.set_mute(menu.mute());
                sound.process(filtered.data(), out_n);
                for (std::size_t i = 0; i < out_n; ++i) {
                    stats.peak = std::max(stats.peak, std::abs(static_cast<int>(filtered[i])));
                }
                SDL_QueueAudio(audio, filtered.data(), static_cast<Uint32>(out_n * sizeof(std::int16_t)));
            }
            if (menu.unlocked()) { // keep the machine's two newest frames for the pictures in between
                machine.enable_layers(true);
                interpolator.push(machine.layers(), !machine.in_intermission());
                ++newest_frame;
            }
            next_frame += kFrameSeconds;
            ++burst;
            ++frame;
            if (options.frames >= 0 && frame >= options.frames) {
                running = false;
            }
        }
        update_lights();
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
        }
        if (menu.is_open()) { // the game stands still behind the menu
            std::memcpy(overlay.data(), surface->pixels, overlay.size() * sizeof(std::uint32_t));
            menu.draw({overlay.data(), kWidth, kHeight});
            present(overlay.data(), kWidth * static_cast<int>(sizeof(std::uint32_t)));
            SDL_Delay(8);
        } else if (menu.unlocked() && interpolator.ready() && !machine.in_intermission()) {
            // (an intermission is shown at the game's own rate, a picture for every frame: the branch below)
            // a picture for every refresh of the display: the sprites part of the way from the previous frame to the
            // newest
            const auto seconds_now = [&]() {
                return static_cast<double>(SDL_GetPerformanceCounter()) / ticks_per_second;
            };
            if (!options.headless && window != nullptr) {
                // never more pictures than the display's refresh rate (also when the driver does not wait for it)
                if (seconds_now() - refresh_asked > 1.0) {
                    SDL_DisplayMode mode;
                    refresh_hz = SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(window), &mode) == 0 &&
                                         mode.refresh_rate > 0
                                     ? static_cast<double>(mode.refresh_rate)
                                     : 60.0;
                    refresh_asked = seconds_now();
                }
                const double interval = 0.97 / refresh_hz; // a little less: with vsync the display is the limit
                for (double left = next_picture - seconds_now(); left > 0; left = next_picture - seconds_now()) {
                    if (left > 0.002) {
                        SDL_Delay(1);
                    }
                }
                next_picture += interval; // a steady grid of pictures, not a gap after each one
                if (next_picture < seconds_now() - interval) {
                    next_picture = seconds_now(); // behind (a menu, a slow frame): start again
                }
            }
            const double tick = seconds_now();
            const double dt = last_tick > 0 && tick - last_tick < 0.1 ? tick - last_tick : 0;
            last_tick = tick;
            const double aim = static_cast<double>(newest_frame) - 0.5;
            if (playhead < aim - 2 || playhead > aim + 2) {
                playhead = aim; // first picture, or far off (a pause, the menu)
            }
            playhead += dt / kFrameSeconds + 0.03 * dt / kFrameSeconds * (aim - playhead) * 10;
            const double low = static_cast<double>(newest_frame) - 1, high = static_cast<double>(newest_frame);
            playhead = playhead < low ? low : playhead > high ? high : playhead;
            const double c0 = seconds_now();
            interpolator.compose(playhead - low, canvas.data());
            const double c1 = seconds_now();
            compose_s += c1 - c0;
            toasts.draw({canvas.data(), static_cast<int>(pm::hw::Interpolator::kCanvasWidth),
                         static_cast<int>(pm::hw::Interpolator::kCanvasHeight)},
                        static_cast<int>(pm::hw::Interpolator::kScale));
            draw_notice(canvas.data(), static_cast<int>(pm::hw::Interpolator::kCanvasWidth),
                        static_cast<int>(pm::hw::Interpolator::kCanvasHeight),
                        static_cast<int>(pm::hw::Interpolator::kScale));
            if (!present_canvas()) {
                present_surface();
            }
            last_present = seconds_now();
            present_s += last_present - c1;
            ++pictures;
            if (options.headless || window == nullptr) {
                SDL_Delay(1);
            }
        } else if (burst > 0) {
            present_surface();
        } else {
            SDL_Delay(1);
        }
    }
    if (note_window()) {
        pm::app::write_settings_file(settings_path, file_settings);
    }
    if (!options.push_keys.empty()) {
        std::printf(
            "menu: %s, page %d, item %zu, display %s, fps %s, volume %d %%, mute %s, filter %s, device %s, shown %s%c",
            menu.is_open() ? "open" : "closed", static_cast<int>(menu.page()), menu.selected(),
            menu.borderless() ? "borderless fullscreen" : "windowed", menu.unlocked() ? "unlocked" : "native",
            menu.volume() * 10, menu.mute() ? "on" : "off",
            menu.filter() == 0   ? "off"
            : menu.filter() == 1 ? "soft"
                                 : "warm",
            pm::app::device_name(menu.device()), pm::app::device_name(menu.view()), 10);
        if (menu.page() == pm::app::Menu::Page::kAchievementList) { // what the page was given to show
            unsigned earned = 0;
            for (std::size_t i = 0; i < pm::app::kAchievementCount; ++i) {
                earned += menu.achievements().unlocked >> i & 1u;
            }
            std::printf("achievements page: %u earned, %u dots%c", earned,
                        static_cast<unsigned>(menu.achievements().dots), 10);
        }
    }
    if (options.stats) {
        std::printf("sound peak %d%c", stats.peak, 10);
        std::printf("deaths %u, unlocked pictures %ld (display %.0f Hz; compose %.2f ms, present %.2f ms each)%c",
                    stats.deaths, pictures, refresh_hz,
                    1000.0 * compose_s / static_cast<double>(pictures > 0 ? pictures : 1),
                    1000.0 * present_s / static_cast<double>(pictures > 0 ? pictures : 1), 10);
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
    if (!options.show_menu.empty()) { // a picture of a page of the menu over the last frame
        const pm::app::Menu::Page page = options.show_menu == "graphics"       ? pm::app::Menu::Page::kGraphics
                                         : options.show_menu == "sound"        ? pm::app::Menu::Page::kSound
                                         : options.show_menu == "controls"     ? pm::app::Menu::Page::kControls
                                         : options.show_menu == "tips"         ? pm::app::Menu::Page::kTips
                                         : options.show_menu == "achievements" ? pm::app::Menu::Page::kAchievementList
                                         : options.show_menu == "confirm"      ? pm::app::Menu::Page::kConfirm
                                                                               : pm::app::Menu::Page::kMain;
        menu.set_achievements(achievements.progress());
        menu.show(page);
        std::memcpy(overlay.data(), surface->pixels, overlay.size() * sizeof(std::uint32_t));
        menu.draw({overlay.data(), kWidth, kHeight});
        std::memcpy(surface->pixels, overlay.data(), overlay.size() * sizeof(std::uint32_t));
    }
    if (options.show_menu.empty()) { // for pictures: the notices as the player sees them
        toasts.draw({static_cast<std::uint32_t *>(surface->pixels), kWidth, kHeight}, 1);
        draw_notice(static_cast<std::uint32_t *>(surface->pixels), kWidth, kHeight, 1, true);
    }
    if (!options.smooth_shot.empty() && interpolator.ready()) { // the picture half way between the last two frames
        interpolator.compose(0.5, canvas.data());
        SDL_Surface *smooth =
            SDL_CreateRGBSurfaceFrom(canvas.data(), static_cast<int>(pm::hw::Interpolator::kCanvasWidth),
                                     static_cast<int>(pm::hw::Interpolator::kCanvasHeight), 32,
                                     static_cast<int>(pm::hw::Interpolator::kCanvasWidth * sizeof(std::uint32_t)),
                                     0x00FF0000, 0x0000FF00, 0x000000FF, 0);
        if (smooth == nullptr || SDL_SaveBMP(smooth, options.smooth_shot.c_str()) != 0) {
            std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        }
        SDL_FreeSurface(smooth);
    }
    if (!options.screenshot_path.empty() && SDL_SaveBMP(surface, options.screenshot_path.c_str()) != 0) {
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    save_achievements();
    send_rumble(pm::app::Rumble()); // a DualSense's motors do not stop by themselves
    for (int place = 0; place < pm::app::Pads::kPlaces; ++place) {
        send_light(place, pm::app::at_level(pm::app::kLightAtExit, menu.light_bar()));
    }
    for (SDL_GameController *c : controllers) {
        if (c != nullptr) {
            SDL_GameControllerClose(c);
        }
    }
    if (audio != 0) {
        SDL_CloseAudioDevice(audio);
    }
    SDL_FreeSurface(surface);
    presenter.close();
    SDL_Quit();
    return 0;
}
