# Building, release and archive (Stages 97, 99, 100)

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

Both are read when the program runs and neither is needed to build it (ADR-0013). `5200.rom` is taken from the folder of the cartridge image, or from where `--firmware` says; only the file of this SHA-256 is accepted. The tests that need either file are skipped without it.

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
`src/reconstruction/` is not in the repository; section 6 says how to make it.

## 5. Tests that need local material
Many tests compare with data derived from the ROM or recorded from Altirra, kept in `analysis/` (not in the repository). Without it they report "skipped" and the rest run. A copy of the repository's files with only the two ROMs and SDL2 added builds, and its tests pass or skip (Step 79).

## 6. Remaking the local material
**From your ROM alone** (no emulator): `python -I tools/rebuild_analysis.py` makes `analysis/db/`, `src/reconstruction/` (checked to assemble to the identical ROM) and `analysis/step39/`, the inputs of the routine tests. On a bare copy the test vectors came out byte-identical to the project's own (Step 80).

**Recorded from Altirra** (a window opens; muted; Altirra needs your `5200.rom` registered once, `tooling.md`). These were made over many steps and **remaking them all from nothing has not been tried** (K-004); the archive of section 8 keeps them.

| Folder in `analysis/` | Made by | Read by the tests |
|---|---|---|
| `step28`, `step29` | `tools/dynamic.py` (scenarios) | `images`, `ram_layout` (with `gen_ram.py --expect`, which writes `step38`), `machine`, `shadow` |
| `step49` | `tools/capture_hw.py` | `hw`, `audio`, `machine`, `shadow` |
| `step51` | `tools/make_test_carts.py`, `tools/capture_video.py` | `video`, `machine` |
| `step52` | `tools/capture_frames.py` | `machine` |
| `step56` | `tools/capture_timing.py`, `tools/altirra_record.py` | `shadow`, `audio` |

## 7. The release package
```
python -I tools/make_release.py
```
From a clean, committed tree: a fresh g++ release build and its tests, a second build that must be byte-identical, then `release/pacman5200-1.0.0/` and the same as a zip: the program, `SDL2.dll`, the shaders, the licences, a page for the player, `BUILD-INFO.txt` and `SHA256SUMS.txt`. The tool runs the packaged program and compiles the packaged shaders. The cartridge image is not in it.

**The package holds no ROM byte:** `make_release.py` searches the program for runs of the cartridge and the firmware. Publishing it still needs your approval (ADR-0001; K-003).

**Repeatable:** the same source, compiler and SDL2 give the same program, byte for byte, from any folder (the link time is left out of the file, and SDL's import library is given to the linker by a relative name, because the GNU linker orders the import table by file name).

## 8. The archive
```
python -I tools/make_archive.py                      # archive/pacman5200-<date>-<commit>/
python -I tools/make_archive.py --verify <folder>
python -I tools/make_archive.py --restore <folder> <new folder>
```
One folder with the repository and its history, the two ROMs, `analysis/`, the reconstruction, the downloaded tools, the compiler, the release package, the SHA-256 of every file and restore instructions (`RESTORE.md` inside it). It is private and not in the repository. **Copy it to another drive**: one kept beside the project does not survive the loss of the disk.

## 9. After the closing
The project folder of the owner keeps only what is not in the repository. To work again, restore the archive into a new folder (section 8, with the `make_archive.py` inside the archive), or clone the repository and copy the ROM files, `analysis/`, `src/reconstruction/` and `tools/external/` into the clone.
