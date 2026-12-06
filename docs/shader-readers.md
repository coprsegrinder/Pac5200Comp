# The shader readers (Step 73)

`src/port/app/{png,slang}.hpp`, `tests/{test_png,test_slang,test_slang_driver}.cpp`, `tests/png_vectors.hpp` (made by `tools/gen_png_vectors.py`), `third-party/crt-shaders/`. Findings F-487 to F-490, tests T-465 to T-470.

**Asked for:** Modernization plan, Step 73: the reader of the slang presets and the PNG reader, after those of your 8-bit port. The game does not use them yet: nothing the player sees changes.

## 1. The shader files
`third-party/crt-shaders/`: the 27 files of the reference's folder as they are (3 presets, their shaders, 4 lookup textures, the repository's README), with the GPL text and `SOURCES.txt` (commit, SHA-256, size). Its `README.md` names the authors and licences. Git keeps their bytes (`.gitattributes`). They were to come at Step 74 (ADR-0012); they came now because the readers are checked against them.

## 2. The preset and shader reader (`slang.hpp`)
Text in, text and numbers out; no files, no OpenGL.

- **Preset:** the passes (shader, filtering, wrap, mipmap, float / sRGB framebuffer, size, alias), the lookup textures, the parameter values it sets.
- **Shader:** the vertex and fragment stages as GLSL 450 (the push constants become a uniform block at binding 1, `set =` goes, line numbers stay), the parameters, the textures it reads with their binding numbers, its framebuffer format.
- **Refused:** `#include`, `#reference`, an incomplete pass list, a texture without a file, a shader without both stages.

## 3. The PNG reader (`png.hpp`)
8-bit grey, grey with alpha, RGB, RGBA and palette, without interlacing, up to 4096 x 4096, with its own zlib decoder. Anything else is refused, as is a file whose compressed data is damaged.

## 4. Where it differs from the reference
- C++ with growing lists: no fixed limits on parameters, textures or name lengths.
- A texture's keys are matched by whole name, not by how they begin.
- The PNG reader checks the zlib header and the Adler-32 sum, and refuses a palette number the palette does not have.

## 5. Checks
- `ctest png`: nine made-up files of every kind (five row filters; stored, fixed and dynamic compression; split data) and the four lookup textures against what Pillow reads; refusals; every cut length; every bit turned over.
- `ctest slang`: made-up presets and shaders; the 27 files against `SOURCES.txt`; the three presets; all 19 shaders translated (246 parameters over the guest preset's passes, 10 of zfast: the reference's own counts); cut and damaged texts.
- `ctest slang_driver`: all 19 translated shaders **compiled and linked by the machine's OpenGL driver** (skipped without OpenGL 4.5).
- Both readers also run under the build that traps undefined behaviour (`gcc-ubsan`).

## 6. Limits
- Compiled on one driver only (NVIDIA, as `docs/picture-path.md`).
- Nothing is drawn with the shaders yet: that the translation also **behaves** right is checked at Steps 74 and 75.
- The PNG chunks' own CRCs are not checked (the data's Adler-32 is).
- The readers are not a full implementation of either format: they do what these three presets need.
