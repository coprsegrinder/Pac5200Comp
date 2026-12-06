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

# Step 75: the guest shader and the CRT setting

Findings F-495 to F-498, tests T-477 to T-482.

## 7. The chain now also does
- **Lookup textures** (the guest preset's four 1024 x 32 PNG files, read by `png.hpp`, kept as textures with their own sampler: filter, wrap and mip-mapping from the preset).
- **Mip-mapped inputs** (`mipmap_inputN`): the pictures that pass reads from earlier passes get their mip levels made after they are drawn (the guest shader's average-luminance pass reads the smallest level).
- **Feedback** (`<alias>Feedback`, `PassFeedback<n>`): a pass that is read by a later picture keeps two textures and swaps them after every picture (the guest shader's afterglow and average luminance read their own earlier picture). The earlier picture of the first drawing is black.
- **Members of the parameter block no parameter names** are left at 0 (the guest shader declares two it never uses: `LUTLOW`, `LUTBR`; the reference does the same).
- Still refused, with the reason: sRGB framebuffers and older history than the one picture (none of the three presets uses them).

## 8. The CRT setting
- **Graphics Options** has a new row before Back: `CRT SHADER: < OFF | APERTURE | ZFAST | GUEST ADVANCED >` (Left/Right/Enter; a line under it says what each one is). The default is **off**, the picture as before. Without OpenGL 4.5 the row says so and cannot be changed.
- **Saved:** `crt_shader=off|aperture|zfast|guest` in `save/settings.ini` (`docs/saved-settings.md`), written at once, read at the start. `--crt off|aperture|zfast|guest` wins over the file for that run.
- If a shader cannot be made (a file is missing, the driver refuses it) the picture stays plain, a notice says so for 8 seconds, and the setting goes back to off.
- The shaders live in `third-party/crt-shaders/` next to the program; the program finds them from its own folder.

## 9. The guest shader on the 336-pixel picture
It was made for the reference's 384-pixel-wide picture. Its passes are sized by the source (NTSC decoding at 4 times the picture's width = 1344, 800 x 600 glow) so nothing in the preset is a pixel count of 384; it ran as it is and looked right at 1008 x 720 and 1920 x 1080 (no moire seen); the preset and shader files are unchanged (SHA-256).

## 10. Checks (Step 75)
- `ctest chain_passes` (`tests/test_chain.cpp`): small shaders with known answers: feedback (1/2, 3/4, 7/8 of a colour in three pictures), a lookup texture (every pixel against the PNG's texel; texel ties skipped), a mip-mapped input (flat colour; a third red and two thirds blue gives the mean; without the switch it does not), an unused block member, and the guest preset (loads, black stays black, white is bright, a static picture does not keep moving).
- `ctest menu`, `ctest settings`: the new row and key.
- Planted faults: feedback never swapping, mipmaps not made, lookup not bound, feedback reading the present picture, lookup uploaded one row short: all 5 caught.
- Limit: the guest shader's picture has no independent numpy calculation (19 passes); it is judged by those checks and by looking.
