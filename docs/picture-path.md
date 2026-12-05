# The picture path (Step 72)

`src/port/app/{presenter,picture_fit}.hpp`, `tests/{test_picture,test_picture_fit}.cpp`, ADR-0012. Findings F-483 to F-486, tests T-459 to T-464.

**Asked for:** Modernization plan, Step 72: an OpenGL pass-through that looks like the picture of before.

## 1. The two paths
| Path | Used |
|---|---|
| OpenGL 4.5 (core profile) | when the machine has it |
| SDL renderer (the program's drawing of before) | when it has not; headless runs; `--picture sdl` |

- `--stats` prints which one draws. When OpenGL was tried and is not there, a line on the console says so; the player sees no difference.
- `--picture auto` is the default; `--picture no-gl` asks for an OpenGL that does not exist (for the fall-back test).
- The choice is made once, at the start.

## 2. What is drawn
Unchanged, and the same in both paths:
- **Placing** (`picture_fit.hpp`): as large as fits, in the picture's shape (336 x 240), centred, black around it.
- **The machine's picture** (native rate, menu, notices): enlarged by the next whole number with sharp pixels, then smoothly to the exact size; at a whole multiple, sharp only.
- **The smoothed picture** (FPS Unlocked, 1344 x 960): smoothly to the size.

The OpenGL path has **no shader yet**: it copies framebuffers (nearest and linear). The passes of Steps 74-75 draw into the same rectangle.

## 3. Checks
- `ctest picture_paths` (`test_picture`): the same pictures through both paths into off-screen pictures of 15 sizes (336 x 240 to 3840 x 2160, odd shapes, smaller than the picture), read back. At whole multiples the machine's picture must be equal pixel for pixel; where smoothed, at most **3 of 255** apart in a colour. It is skipped without a desktop or OpenGL 4.5. Further pictures can be given as BMP files.
- `ctest picture_fit`: the placing. `ctest app_picture_fallback`: no OpenGL, the program goes on.
- By hand: real windows, windowed and fullscreen by F11, both paths grabbed from the screen; frame pacing with `--stats`.

## 4. Limits
- Tried on one machine only: NVIDIA GeForce RTX 5070, OpenGL 4.5.0 NVIDIA 621.24, Windows 11. AMD and Intel drivers were not tried.
- Smoothed pictures are not bit-equal: the two paths round differently (up to 2 of 255 on the game's pictures, 3 on pure noise at 3840 x 2160).
- The graphics driver's own overlay notice (NVIDIA, top right) can show over the OpenGL window; the program does not draw it.
- `app_picture_fallback` runs headless, where OpenGL fails for lack of a real window too; the fall back in a real window was checked by hand.
- The motion in FPS Unlocked was measured (picture counts), not judged by eye.
