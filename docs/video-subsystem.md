# Video subsystem of the port (Stage 78, third part)

Tools: `tools/capture_video.py`, `tools/altirra_shot.py`, `tools/make_test_carts.py`, `tools/gen_palette.py`, `tests/test_video.cpp`, `tools/build_port.py --mutations` (26 new faults). Library `src/port/hw` (`Video`, the display-list walk `walk_display_list`, `palette_rgb`). Findings F-383 to F-391, tests T-328 to T-333. Builds on `docs/hardware-subsystems.md`.

## 1. What is built
`pm::hw::Video::render(memory, events, count, frame)` draws one frame from the core's RAM image, the registers of ANTIC and GTIA as they stand and the writes of the frame (each with its scan line and CPU cycle): a `Frame` of 240 scan lines (8-247) by 336 half colour clocks, each cell a colour value (hue, luminance). `palette_rgb` gives Altirra's RGB for a value. The display-list walk (`antic.hpp`) is shared with the collision model (`Gtia`).

| Part | Model | Evidence |
|---|---|---|
| playfield | ANTIC modes 2, 4, 6, 7; normal width (`$30-$CF`); character base and player/missile base as of each line; the screen address wraps at 4 KB | F-385 |
| fine scrolling | HSCROL: the data starts 16 clocks left of the playfield, delayed by HSCROL; rows fetched one width wider | F-386 |
| players, missiles | positions, sizes, colours, DMA data (one- and two-line resolution) or GRAFx, GRACTL; the priority orders 1, 2, 4, 8 (one bit); fifth player | F-385, T-330 |
| colours | the registers as of each half clock, writes taking effect at the end of their cycle | F-389 |
| cartridge, firmware | the game's two 8 KB halves as Altirra maps them; the console character set (`$F800`) through a pointer | F-387, F-388 |

## 2. How it was checked
- **Pixel for pixel against Altirra**: `capture_video.py` runs the original game muted to a vertical blank and records the picture (window pixels, scale 3, colour values by the measured table), the RAM and every register write with its frame, line and cycle; the test replays them (registers at the start of the frame, then the frame's writes) and compares each of 79,632 cells per scene: 13 scenes, 0 differences (F-385).
- **The palette** was measured once with a test cartridge (127 bars) and is kept as a generated source (F-384).
- **Synthetic tests** cover what the game does not show (priorities, sizes, resolutions, GRACTL, writes inside a line, the wrap) (T-330).

## 3. Limits (F-389, F-391)
Colour writes inside a visible line are not constrained by the evidence; only the playfield width 2 is drawn; vertical scrolling, multicolour players and the other modes are not modelled; no scene of frightened or eaten ghosts or of the death was captured; a frame is one state of the memory (tearing is not modelled). The character set of the status line comes from the console firmware (F-388): to be decided with the platform layer.
