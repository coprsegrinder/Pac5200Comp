# The platform program (Stage 80, Step 54)

`src/port/app/main.cpp` (target `pacman5200`), `src/port/hw/include/pm/hw/{controls,console_font}.hpp`, `cmake/GenConsoleFont.cmake`, ADR-0010. Findings F-407 to F-411, tests T-347 to T-353.

## Use
`pacman5200 <Pac-Man.a52> [--scale N] [--mute] [--firmware 5200.rom] [--frames N] [--start-at N] [--screenshot file.bmp] [--headless]`

| Input | Effect |
|---|---|
| Enter / KP Enter, P, Backspace | START, PAUSE, RESET |
| 0-9, KP 0-9, KP * or F2, KP / or F3 | the keypad (`*`, `#`) |
| arrow keys or WASD; controller d-pad or left stick | the stick (also for player 2: the players take turns) |
| I, J, K, L | a second stick (player 2) |
| controller Start | START |
| Escape | quit |

The window is `336 x 240 x scale`, resizable with an integer scale; sound is 44,100 Hz 16-bit mono, queued each frame; frames are paced at 59.92 a second. `--headless` uses SDL's dummy drivers and runs as fast as it can (the tests use it).

## How it works
The program loads the cartridge image (the SHA-256 of F-002 is checked), makes a `Machine` and calls `run_frame(input, key, samples, capacity)` once per frame; the frame's colour values go through `palette_rgb` to a texture; the stick is turned into the pot values by `make_input` (F-408). The machine starts from zero RAM (F-409). The status-line font is built into the library from the user's `5200.rom` at build time (ADR-0010), or taken from `--firmware`.

## Limits
Not modelled: the firmware's attract-mode colour rotation, key repeat (a key press is delivered once), the second controller and the buttons (the game reads none), RANDOM exactness over long runs (F-403). No settings file, no fullscreen switch, no recording. The program has been run headless and for a short time with a window and the sound device; interactive play has not been tried here.
