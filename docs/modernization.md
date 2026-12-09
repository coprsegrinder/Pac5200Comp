# The modernization of the program (Steps 60 to 76): what there is, in one place

The plan (`modernization-plan.md`) and the steps' reports (`step-reports/step-060.md` to `step-076.md`) say how it came about; this page says what the program has now, where it is kept and how it is checked. Every feature has a default that equals the program before the modernization; nothing the modernization added writes to the game's own state (it reads it after a frame).

## 1. What the player has

| Feature | Where in the program | Default | Kept in | Document |
|---|---|---|---|---|
| Borderless fullscreen / window | Graphics Options, F11 | fullscreen | `display_mode` | `platform-program.md` |
| FPS native / unlocked | Graphics Options | unlocked | `fps` | `smooth-motion.md` |
| CRT shader: off, aperture, zfast, guest advanced | Graphics Options (needs OpenGL 4.5) | off | `crt_shader` | `shader-chain.md` |
| Master volume, mute | Sound | 100 %, not muted | `volume`, `mute` | `sound-page.md` |
| Output filter off / soft / warm | Sound | soft | `output_filter` | `sound-page.md` |
| Controls page for the device in use | Controls | - | - | `controls-page.md` |
| Pads: the whole keypad, a second pad is player 2, hot-plug | pads | - | - | `controls-page.md` |
| Rumble: off / light / heavy | Controls (a pad that can) | heavy | `vibration` | `vibration.md` |
| Light bar: off / light / heavy | Controls (a PlayStation pad) | heavy | `light_bar` | `light-bar.md` |
| Pause when the window is left: on / off | Graphics Options | on | `pause_on_focus_loss` | `saved-settings.md` |
| Window position and size remembered | automatic | on | `window_x` and others | `saved-settings.md` |
| 27 achievements, notice, chime, pad pulse, gold light bar | Achievements | - | `save/achievements.pma` (sealed) | `achievements.md` |
| Help | Help | - | - | - |

The pause menu (Escape; a pad's Back button): Resume, Graphics Options, Sound, Controls, Achievements, Help, Restore Defaults, Exit Game (the last two ask first).

## 2. Files the program writes (all in its own folder, nothing elsewhere)
- `save/settings.ini`: the table above (`saved-settings.md`). A damaged file leaves the defaults; a folder that cannot be written is told once and the game goes on.
- `save/achievements.pma`: the achievements, sealed with HMAC-SHA-256; an edited file is put aside and a new one begun (`achievements.md`).

## 3. Command line (for tests and pictures)
`--headless --mute --frames N --start-at N --screenshot f.bmp --smooth-shot f.bmp --show-menu PAGE --push KEYS --settings FILE --no-settings --achievements FILE --picture auto|sdl|no-gl --crt off|aperture|zfast|guest --native --unlocked --windowed --stats --fuzz SEED`. `--crt`, `--native`, `--unlocked` and `--windowed` win over the settings file for that run.

## 4. Third-party files
`third-party/crt-shaders/`: the three CRT shader presets with their shaders and lookup textures (GPL-2.0; authors in its `README.md`; SHA-256 of every file in `SOURCES.txt`, checked by `ctest slang`). The files are used as they are: what had to be adapted was done in the program (`shader-chain.md` sections 2, 3 and 9). SDL2 2.32 is the only library (`tools/external/sdl2`).

## 5. How it is checked
- **Unit and program tests** (`ctest`, 64 on the debug builds, 65 on the release builds): one per module, among them `settings`, `menu`, `sound`, `filter`, `controls`, `pads`, `haptics`, `achievements`, `achievement_file`, `toast`, `picture_fit`, `png`, `slang`, and, where there is OpenGL 4.5, `picture_paths` (OpenGL against SDL's renderer, pixel by pixel), `slang_driver` (the 19 shaders compiled by the driver), `chain_passes` (feedback, lookup textures, mip-mapped inputs, the guest preset), `crt_shaders` (both small shaders against an independent numpy calculation). Without OpenGL they are skipped, not failed.
- **Regression** (`tools/build_port.py`): 4 presets (gcc and clang, debug and release) with warnings as errors, the format, the RAM layout header, the module layers; `tools/build_reconstruction.py`: the reconstruction assembles byte-identical to the cartridge.
- **Mutation run** (`tools/mutation_run.py`, `mutation-run.md`): small faults planted one at a time in every module of the modernization, to see that the tests notice.
- **Trapping build** (`gcc-ubsan`): the whole tree and its tests with undefined behaviour made fatal.
- **By eye or ear (the user's)**: every step that shows or sounds something was tried by the user and approved (progress table).

## 6. Limits that remain
- The OpenGL picture and the shaders were tried on one driver (NVIDIA); others are not known. The program falls back to SDL's renderer where OpenGL 4.5 is missing.
- Rumble, light bar and the second pad were written to SDL's interface and tried by the user on the pads they own; other pads are not known.
- The guest shader has no independent calculation of its picture (19 passes); it is judged by the small-shader checks and by eye.
- crt-aperture at fractional scales has scanlines of unequal height: its own design (`shader-chain.md` section 3).
