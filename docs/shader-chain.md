# The shader chain (Step 74)

`src/port/app/{gl_api,gl_chain,canvas_downsample}.hpp`, `presenter.hpp`, `tests/crt_shot.cpp`, `tools/check_crt.py`. Findings F-491 to F-494, tests T-471 to T-476.

**Asked for:** Modernization plan, Step 74: the OpenGL pass runner, running crt-aperture and zfast-crt-composite; and, as you asked, accounting for the 336-pixel width and correcting what needs it.

## 1. What it does
`GlChain` reads a preset (Step 73's reader), compiles each pass, makes the intermediate pictures and draws the passes one after another; the last pass draws into the picture's rectangle of the window. `--crt aperture` or `--crt zfast` turns it on (the menu setting is Step 75). If anything fails the program says why and goes on without the shader.

## 2. The 336-pixel width
- **The shaders' own size is the picture's rectangle**, not the window: `OutputSize` and the mask counting (one mask cell per output pixel) are those of the 336 x 240 picture as enlarged, so the curvature, corners and mask do not stretch over the black bars of a wide window. Checked at six sizes, among them non-whole multiples (T-472).
- **The unlocked frame rate's finer picture** (4 times each way, 1344 x 960) is brought back to 336 x 240 by the mean of each 4 x 4 block before the shader (`canvas_downsample.hpp`): the shaders' scanlines are the game's lines and their filters count the game's pixels. Where nothing moves this is the machine's picture exactly (T-471, T-472); a sprite between two pixels shows as a mixture, so motion stays smooth.
- **The shader files are not edited** (their SHA-256 are checked): whatever needed correcting is done in the picture they are given and in the sizes, parameters can be set (`SCANLINE_OFFSET`, ...).

## 3. What was found on the shaders
- crt-aperture at a whole **even** scale (672 x 480, 1344 x 960) puts its scanline exactly on the border between two rows of the picture, so the first or second row is chosen by the last bit of the card's rounding: a different card may show the scanlines half a row away. `SCANLINE_OFFSET` a little below 1 (e.g. 0.97) removes the tie; the default is left as the shader's author made it.
- crt-aperture at a **fractional** scale (1080 rows are 4.5 game rows each way) has scanlines of 4 and 5 rows alternately: the shader's own design (`floor`), seen as a faint unevenness. Whole multiples are even.
- Both shaders: a product of two filter results can come out a hair below zero (about -2e-9) for black texels; the card's `sqrt`/`pow` then give 0 and the picture is right (the check clamps the same).
- Neither shader reads `FinalViewportSize`; the chain gives it the picture's rectangle for the guest shader of Step 75.

## 4. Checks
- `ctest crt_shaders` (`tools/check_crt.py`): both shaders drawn by the driver and calculated independently in numpy for made-up pictures (noise, colour bars, ramp) at 7 sizes and for the enlarged picture; mean difference 0.02 to 0.08 of 255, worst 6; the outside of the rectangle must be black.
- `ctest picture_fit`: the downsampling, partial blocks and rounding.
- Everything also under `gcc-ubsan`.

## 5. Limits
- One driver (NVIDIA); the guest shader (lookup textures, mipmaps, feedback) is Step 75 and the chain refuses what it does not yet do.
- The picture on screen was looked at by me in saved pictures only; your check by eye is needed (section 6).
- The `gcc-ubsan` preset cannot build the whole tree (a sign-conversion warning of this gcc in `interpolator.cpp`, older code, not changed); the targets of this step build and pass.

## 6. To try it
`pacman5200.exe Pac-Man.a52 --crt aperture` and `--crt zfast`, windowed and full screen, with the picture path OpenGL (the default). Also with the unlocked frame rate in the menu: movement should stay smooth.
