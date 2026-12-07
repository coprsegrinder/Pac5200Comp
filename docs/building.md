# Building and dependencies (Stage 97)

## 1. What you need
| Item | Version used | For |
|---|---|---|
| Windows 11, 64-bit | - | the only system tried |
| g++ and clang++ (WinLibs) | 14.2.0 and 19.1.1 | both build every change; the program that is used is the g++ release build |
| CMake, Ninja | 3.30.4, 1.12.1 | CMake 3.21 is the least the project asks for |
| clang-format | 19.1.1 | format check of `build_port.py` |
| Python | 3.14.0 | the tools |
| numpy, Pillow | 2.5.4, 13.0.0 | only `check_crt.py` and `gen_png_vectors.py` |
| SDL2 (MinGW development package) | 2.32.10 | the program; unpacked to `tools/external/sdl2/` (`tooling.md` has the address and SHA-256) |
| cc65 | snapshot, `tooling.md` | only the rebuild of the ROM; `tools/external/cc65/` |
| Altirra | 4.40, `tooling.md` | only new recordings of the original; `tools/external/altirra/` |
| OpenGL 4.5 driver | - | only the CRT shaders; without it the program draws with SDL's renderer |

Third-party files inside the repository: `third-party/crt-shaders/` (GPL-2.0, authors and SHA-256 listed there).

## 2. Files you supply (never in the repository, ADR-0001)
| File, in the main folder | Size | SHA-256 |
|---|---|---|
| `Pac-Man.a52` | 16,384 | `5097B4763EEFD8650781698E36B68BC0C9AE0863916312E6FA4364E4DA104080` |
| `5200.rom` | 2,048 | `06B250F18983D058C0F156CE7EE88AE48B6EAF11E6F10F21DCCF6AC7FFB6A6AF` |

`5200.rom` is read at build time (`cmake/GenConsoleFont.cmake`) and **its bytes end up inside the program**; without it the program builds with a blank score-line font and inexact random numbers. `Pac-Man.a52` is read when the program runs.

## 3. Building the program
In the main folder:
```
cmake --preset gcc-release
cmake --build --preset gcc-release
ctest --preset gcc-release
```
The build copies `pacman5200.exe` and `SDL2.dll` to the main folder. The program needs, beside it: `SDL2.dll`, `Pac-Man.a52` and, for the CRT shaders, `third-party/crt-shaders/`. Without SDL2 only the libraries and their tests are built.

| Preset | Build |
|---|---|
| `gcc-debug`, `clang-debug` | without optimization; the longest comparison runs are skipped |
| `gcc-release`, `clang-release` | optimized |
| `gcc-ubsan` | stops at undefined behaviour |

## 4. Checking a change
```
python -I tools/build_port.py             # four presets, format, RAM layout, module layers
python -I tools/build_reconstruction.py   # the annotated source assembles to the identical ROM (needs cc65)
python -I tools/check_docs.py             # the documents name files that exist
```
`src/reconstruction/` is not in the repository; `python -I tools/gen_disasm.py` writes it from your ROM (it needs `analysis/db/`).

## 5. Tests that need local material
Many tests compare with data derived from the ROM or recorded from Altirra, kept in `analysis/` (not in the repository). Without it they report "skipped" and the rest run. A copy of the repository's files with only the two ROMs and SDL2 added was built and tested on 2026-12-07: see the test log (Step 79). Remaking all of `analysis/` from nothing has not been tried (K-004).
