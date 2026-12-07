# Development environment and project structure of the port (Stages 73-74)

> **As set up at Step 38, before the game was translated.** What is there now: `source-guide.md`; how to build now: `building.md`.

Tools: `tools/build_port.py` (`--clean`, `--presets`, `--mutations`), `tools/gen_ram.py` (`--write`, `--check`, `--fields`, `--expect`), `tools/check_layers.py` (`--mutations`). Decisions: `docs/decisions/ADR-0008-build-environment-and-conventions.md`. Findings F-310 to F-316, tests T-241 to T-249. Builds on ADR-0006 (architecture) and ADR-0007 (language). **No game function is translated yet** (Stage 77); the core is a compiling skeleton with the final structure.

## 1. Build environment (Stage 73)
| Item | Choice | Evidence |
|---|---|---|
| Compilers | g++ 14.2.0 and clang++ 19.1.1 (both used for every build) | F-307 |
| Build system | CMake 3.30.4 with Ninja; `CMakePresets.json` has `gcc-debug`, `gcc-release`, `clang-debug`, `clang-release`; build trees in `build/<preset>` (git-ignored) | F-310 |
| Language and warnings | C++17, no extensions, `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Werror` (`PM_WERROR` can be switched off for experiments); the core also builds with `-fno-exceptions -fno-rtti` | ADR-0007, `cmake/PmWarnings.cmake` |
| Formatting | `clang-format` 19.1.1, `.clang-format`: LLVM base, 4-space indent, 120 columns (the user's choice at Step 38); checked, not just applied | F-315 |
| Tests | CTest with an own minimal harness `tests/pm_test.hpp` (the user's choice: no third-party framework); a test exits 77 when its local input is missing and CTest shows it as skipped | F-315 |
| Driver | `python -I tools/build_port.py` configures, builds and tests all four presets and runs the format, layout and layer checks | F-310 |
| Not available | `cl` (MSVC); sanitizers (not tried); `clang-tidy` runs (the tool is installed; no profile chosen yet) | F-316 |

## 2. Project structure (Stage 74)
```
CMakeLists.txt, CMakePresets.json, .clang-format, cmake/PmWarnings.cmake
src/port/core/                       the portable core (library `pm_core`)
src/port/hw/                         the hardware subsystems for the platform layer (library `pm_hw`: Gtia, Pokey, Hardware, Audio, Antic, Video, Palette, Machine, Controls, ConsoleFont, Cpu6502, Shadow; Steps 49-56; the program in `src/port/app`)
    include/pm/ram.hpp               GENERATED: the 16 KB RAM image as one plain struct, offsets static_assert-ed
    include/pm/core.hpp              Input, HardwareReads, Output, Status and step_frame (ADR-0006 interfaces; provisional)
    include/pm/rom.hpp, sha256.hpp   the user's ROM as data, hash check
    include/pm/<module>/<module>.hpp one header per module (11 modules, docs/architecture.md section 3)
    src/core.cpp, rom.cpp, sha256.cpp
    src/<module>/<module>.cpp        one source per module (empty until Stage 77)
src/platform-win/                    Windows layer (Phase XI), empty
tests/                               pm_test.hpp, test_core, test_rom, test_ram_layout, test_lowlevel, test_tables, test_images (Step 39), oracle.hpp, test_ghosts (Step 40), test_player (Step 41), sound and register log (Step 42), test_session (Step 43), test_game (Step 44), test_main (Step 45), test_intermission (Step 46), test_front (Step 47), test_hw (Step 49), test_audio (Steps 50, 56), test_video (Step 51), test_machine (Steps 52-56), test_shadow (Step 56), random_origin.hpp
tools/                               build_port.py, gen_ram.py, check_layers.py, architecture.py (+ the analysis tools)
```
- The modules are `interrupts`, `main_loop` (the module `main` of the architecture document), `boot`, `frontend`, `intermission`, `session`, `death`, `player`, `ghosts`, `sound`, `common`. A module may include itself, modules **below** it in that order and the shared headers; `check_layers.py` enforces this.
- **The RAM image.** `tools/gen_ram.py` builds `pm::Ram` from `docs/symbols.md` (named areas, variables, vectors, with extents) and `analysis/db/variables.csv` (further single bytes found by analysis). The result is 201 fields covering exactly `$0000-$3FFF`: 16 RAM areas (11,104 bytes), 54 named game variables, 25 console zero-page and 14 vector fields, 73 bytes found by analysis but not yet named (`var_XXXX`) and 19 `gap_XXXX` fields (5,043 bytes of RAM the analysis has not touched). Every field has a `static_assert` on its offset and the table `kRamFields` lists them for tests. Names and addresses are our analysis, not ROM content, so the header is committed.
- **One rename.** The generator names the decompressed maze `maze_master`; the symbol table still calls it `TitleMaster` (corrected by F-295). The symbol should be renamed in `tools/annotations.py` in a later step (it needs the bit-exact gate); until then `PORT_NAMES` in the generator holds the correction.
- **Tests that need local material.** The recorded RAM images and the ROM are derived or copyrighted and are not in the repository. `tools/gen_ram.py --expect` writes `analysis/step38/ram_expect.csv` (the value of every small field in all 38 images, read by Python at the database addresses); `test_ram_layout` loads each image into `pm::Ram` and compares the values read through the field table and through named members. `test_rom` checks the SHA-256 code against the four FIPS test vectors and, if `Pac-Man.a52` is present, accepts it and rejects a copy with one flipped bit.

## 3. The core skeleton
`pm::step_frame(Ram&, const Rom&, const Input&, const HardwareReads&, Output&)` validates the ROM (`BadRom`) and otherwise returns `NotImplemented`. `Output` holds a fixed array of 256 register writes (the traced runs show at most 33 in a frame). `Input` carries the translated key and the eight pot values; `HardwareReads` the three collision registers and RANDOM. The shapes are provisional and settle with Stages 76 to 80.

## 4. How to use
```
python -I tools/build_port.py                 # all presets, format, layout, layers
python -I tools/build_port.py --mutations     # the checks must fail on deliberate errors
python -I tools/gen_ram.py --write            # regenerate ram.hpp after a symbol or variable change
python -I tools/gen_ram.py --expect           # regenerate the local test input from the recorded images
cmake --preset gcc-debug && cmake --build --preset gcc-debug && ctest --preset gcc-debug
```

## 5. Limits
- MSVC (`cl`) is not installed, so the core has not been compiled with it; the Windows layer will decide the toolchain for the executable (Phase XI).
- The RAM header has 73 unnamed bytes and 19 gaps; they shrink as Stages 75 to 77 give names.
- `clang-tidy` and sanitizers are not part of the build yet.
