# The platform program (Stage 80, Step 54)

`src/port/app/main.cpp` (target `pacman5200`), `src/port/hw/include/pm/hw/controls.hpp`, ADR-0010, ADR-0013. Findings F-407 to F-411, tests T-347 to T-353.

## Use
`pacman5200 <Pac-Man.a52> [--scale N] [--mute] [--firmware 5200.rom] [--frames N] [--start-at N] [--screenshot file.bmp] [--headless] [--picture auto|sdl]`

| Input | Effect |
|---|---|
| Enter / KP Enter, P, Backspace | START, PAUSE, RESET |
| 0-9, KP 0-9, KP * or F2, KP / or F3 | the keypad (`*`, `#`) |
| arrow keys or WASD; controller d-pad or left stick | the stick (also for player 2, as the players take turns; not with two pads connected) |
| I, J, K, L | a second stick (player 2) |
| gamepad: Menu/Options, X/Square, LB/L1, RB/R1, Y/Triangle held 1 s | START, PAUSE, `*`, `#`, RESET (Step 65, `docs/controls-page.md`); a second pad is player 2, and then only that pad and I J K L move player 2 |
| Escape | the pause menu (Step 58) |
| F11 | borderless fullscreen / windowed |

The window is `336 x 240 x scale`, resizable with an integer scale; sound is 44,100 Hz 16-bit mono, queued each frame; frames are paced at 59.92 a second. `--headless` uses SDL's dummy drivers and runs as fast as it can (the tests use it).

## How it works
The program loads the cartridge image (the SHA-256 of F-002 is checked), makes a `Machine` and calls `run_frame(input, key, samples, capacity)` once per frame; the frame's colour values go through `palette_rgb` to a texture; the stick is turned into the pot values by `make_input` (F-408). The machine starts from zero RAM (F-409). The console firmware (`5200.rom`: the status-line font and the code the timing shadow runs) is read when the program starts, from the folder of the cartridge image or from `--firmware`, and its SHA-256 is checked (ADR-0013). A missing or wrong file is said in a message box.

## Limits
Not modelled: the firmware's attract-mode colour rotation (the screen saver of a paused game is), key repeat (a key press is delivered once), the controller buttons the game does not read, RANDOM exactness over long runs (F-403). No recording.

## The pause menu and the display (Step 58)
- **Escape** opens the menu and stops the game and its sound: **Resume**, **Graphics Options**, **Sound** (Step 62), **Controls** (Step 64), **Achievements** (Step 70, `docs/achievements.md` section 5), **Help**, **Exit Game** (Up/Down or W/S choose, Enter selects, Escape goes back or resumes; a gamepad's d-pad, A, B/Back and Start do the same, its Back button opens the menu). The menu is `src/port/app/menu.hpp` (no SDL, tested by `tests/test_menu.cpp`); it is drawn into the picture with a 5x7 font of its own, so it looks the same in every window size.
- **Graphics Options:** the first option is *Display: Borderless Fullscreen / Windowed* (Left, Right or Enter change it; F11 does it at any time). The default is borderless fullscreen (`--windowed` starts in a window). Borderless fullscreen takes the desktop's own resolution (no mode change) and draws the picture as large as fits **in the original's shape** (336 x 240 half colour clocks, as Altirra shows it), centred with black bars. The windowed mode is resizable by dragging any edge; the picture again fills as much of the window as fits.
- **Drawing** (Step 72, `docs/picture-path.md`): with OpenGL 4.5 where the machine has it, else with SDL's renderer; both look the same.
- **Scaling:** at a whole multiple the pixels are drawn sharp; at any other size the picture is enlarged by the next whole number with sharp pixels and then reduced smoothly to the exact size (every size gives an even picture, none gives a blur of the original pixels).
- **Help:** one page of tips (how to start a two-player game, the screen saver, what Escape does). The controls are on the Controls page (Step 64, `docs/controls-page.md`).
- **Test runs:** `--push ESC,DOWN,ENTER,...` feeds key presses through the program's own event handling and prints the state of the menu (`app_menu_*` tests); `--show-menu main|graphics|sound|controls|tips` draws a page into the screenshot; `--restart-at N` presses START again at frame N (a restart in play); `--device keyboard|xbox|ds4|dualsense|pad` and `--push PAD_BACK,PAD_DOWN,PAD_UP,PAD_A,PAD_B` for the Controls page.
- The release build with g++ copies `pacman5200.exe` and `SDL2.dll` to the main folder; both are git-ignored.

## FPS: Native or Unlocked (Step 59)
Graphics Options has a second option, **FPS: Native / Unlocked** (Left, Right or Enter change it; `--unlocked` starts with it). Native is as before. Unlocked draws a picture for every refresh of the display (the window is vsynced), with every sprite part of the way from where it was in the previous frame to where it is in the newest (`docs/smooth-motion.md`). The game itself keeps its rate in both: it still updates 59.92 times a second, so its logic, its sound and its RANDOM are not changed. `--smooth-shot file.bmp` saves the picture half way between the last two frames (1,344 x 960).

**Intermissions (Step 59):** reached in play they always run at the game's own rate, a picture for every frame, even with FPS Unlocked; Unlocked returns after the movie. `--intermission N` (command line only, a testing aid) plays movie N at once, starting a game if none runs.

## Saved settings (Step 61)
The display mode and the FPS option are kept in `save/settings.ini` next to the program (`docs/saved-settings.md`); `--no-settings` ignores the file, `--settings FILE` names another.

## Sound page (Step 62)
The pause menu has a Sound page (after Graphics Options): master volume 0-100 % in tens on an audio taper, and mute; both are kept in the settings file (`docs/sound-page.md`).

## Vibration (Step 66)
The pads rumble with the game's events; the setting is on the Controls page and in the settings file (`docs/vibration.md`).

## Light bar (Step 67)
The light bar of a PlayStation pad follows the game; the setting is on the Controls page and in the settings file (`docs/light-bar.md`). Also from this step: whoever presses START is player 1 (`docs/controls-page.md`), and a DualSense is rumbled with the program's own report (`docs/vibration.md`).

## Achievements (Step 68)
Detected from the game's state and kept in a sealed file (Step 69), listed on a page of the menu (Step 70), announced with a notice, a chime and the pads (Step 71) (`docs/achievements.md`). Option for tests: `--achievements FILE`.
