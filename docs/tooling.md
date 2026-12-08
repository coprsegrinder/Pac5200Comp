# Installed tools (reproducibility record)

Third-party binaries are NOT committed (`tools/external/` is git-ignored). To reproduce, download the exact file below,
check its SHA-256, and extract it to the stated folder.

## cc65 (assembler ca65, linker ld65, disassembler da65 and others)
| Item | Value |
|---|---|
| Version reported | `ca65/ld65/da65 V2.19 - Git 2fa92f9` (snapshot build, not an official numbered release) |
| Download page | https://cc65.github.io/ (links to the SourceForge snapshot area) |
| File | `cc65-snapshot-win64.zip`, 29,397,862 bytes (downloaded 2026-11-26) |
| URL used | https://sourceforge.net/projects/cc65/files/cc65-snapshot-win64.zip/download |
| SHA-256 | `f90f804b881862353e22aa640499ade3f091d442cdddd9fdc9410a3d1ccbf468` |
| Extracted to | `tools/external/cc65/` (748 zip entries, 733 files, no unsafe paths; binaries in `bin/`) |
| Licence | zlib, per the project's GitHub licence record (https://api.github.com/repos/cc65/cc65/license). The zip itself contains no licence file |
| Atari 5200 support | `cfg/atari5200.cfg` and `target/` present in the package |
| Verification | `python -I tools/selftest_cc65.py`: assemble, link to a 16 KB image, disassemble, reassemble: identical (T-009) |
| Caveat | Snapshot builds change over time: always compare against the SHA-256 above. Not an official release |

## Altirra (emulator and debugger)
| Item | Value |
|---|---|
| Version | 4.40 (file version 4.40.200.17000), x86/x64 build; the 64-bit `Altirra64.exe` is used |
| Download page | https://virtualdub.org/altirra.html |
| File | `Altirra-4.40.zip`, 7,677,138 bytes (downloaded 2026-11-26) from https://virtualdub.org/downloads/Altirra-4.40.zip |
| SHA-256 (zip) | `8b0be7d81211a97d4633d6c8fdb85f446aa874ebd1e2d82f3aa6b7e41eb42c87` |
| SHA-256 (`Altirra64.exe`) | `11ae8baaf8d6965e63b99573b435398e4dd2c160f1c37fa45dae91bbb70e657c` |
| Extracted to | `tools/external/altirra/` (6 files: `Altirra.exe`, `Altirra64.exe`, `Altirra.chm`, `Copying`, `extras.zip`, `Additions.atr`) |
| Licence | GNU GPL v2 (`Copying` file in the zip; (C) 2008-2025 Avery Lee) |
| Run mode | Always with `/portable` so settings stay in `tools/external/altirra/Altirra.ini` (not the registry) |
| Launch for this project | `Altirra64.exe /portable /defprofile:5200 /cart "<path>\Pac-Man.a52"`; add `/debug` for the debugger and `/debugcmd:"<cmd>"` (repeatable) to run debugger commands at start |
| Firmware status | **Real firmware active**: the user registered `5200.rom` in Altirra's Firmware Images dialog (type `kernel5200`, shown by Altirra as "Atari 5200 OS (4-port)"). Title bar reads `5200` (not `5200 ATOS`) |
| Notes | Closing the window asks "About to exit"; scripts must confirm it. `/hardware:5200` and `/kernel:<path>` are not valid switches in 4.40 (tested: ignored / no effect) |

Registering real firmware: writing `"Kernel path"` into the profile section of `Altirra.ini` does NOT load it (tested: `$F800` stayed `FF`, black screen).
Firmware must be added through Altirra's Firmware Images dialog. Done by the user at Step 8 with numbered instructions
(System > Configure System > Firmware > Firmware images > Add `5200.rom`, then select it). Altirra stored it in `Altirra.ini` as
`[...\Firmware\Available\8BAA4316D991AEA8]` with a path relative to the Altirra folder and type `kernel5200`.
`tools/external/altirra/Altirra.ini` is local and git-ignored: if lost, repeat this registration.

Other tools present before this project: Python 3.14, git, GitHub CLI, GCC/Clang/CMake/Ninja (Step 0).

## Console firmware (not a tool, local only)
`5200.rom` in the project root. See `docs/file-inventory.md`, findings F-019/F-020 and ADR-0003.

## Driving Altirra from scripts (Step 28)
`tools/altirra_run.py` starts `Altirra64.exe /portable /defprofile:5200 /cart <rom> /debug` with one `/debugcmd:"..."` argument per debugger command and waits for a sentinel file. Rules found by trial: arguments must not contain spaces (a space-free work directory in the temp folder is used); a quoted command string cannot contain nested quotes (use `bt`/`bta` tracepoints for formatted output); the console log is written only by `.logclose`; `.batch` does not run when given on the command line; the process is ended by the driver. Details: `docs/dynamic-analysis.md`.

**Update (Step 29):** the driver now writes all commands into a batch file and starts Altirra with one `/debugcmd:".batch <file>"` (a command line holds at most 32 K characters); `.batch` works when the path is quoted by the Windows argument rules. `dynamic.py` has `press()` for deterministic key injection. Expression note: the register A is `a` in `?` but must be written `@a` inside tracepoint arguments; hexadecimal addresses need the `$` prefix (`db($21)`).

**Update (Step 30):** `dynamic.py` has `stick()` (controller injection by overwriting the pot bytes `$11/$12`) and `REFWATCH` (a write tracepoint that every key-injection run must contain: without any memory-access breakpoint Altirra 4.40 runs the injected START half-initialised). `r @t0 N` reads N as hexadecimal; use `$NN` in conditions as well.

**Update (Step 31):** `dynamic.py` scenarios `corr`, `twop`, `lvl`, `clear`, `clear2`, `seq`. A scripted state change is `bx -n "pc=$85D1 and @frame>=N and @t1=$00" "r @t1 $01; e 3e 01; e 3c 03"`; the poke shows in write traces as a write at `$85D1`. `bta` logs both the old and the new value of a read-modify-write instruction (`INC`, `DEC`).

**Update (Step 32):** `dynamic.py` scenarios `init1`, `init2` (the machine state at the first arrival at `$850B` after the hand-over or after START, with every hardware write), `cycles` (pass starts and ends with `@cclk`). `tools/startup.py` runs whole start-up paths in `sim6502` (`stop_at` phases; the effect of one vertical blank is applied by hand at the frame wait). A write watch that logs two values per instruction (`INC`) or very many lines slows a run strongly: the first cycle run was ended by the time limit.

**Update (Step 33):** `dynamic.py` scenarios `replay`/`replay2` (RAM at two consecutive vertical-blank entries at four places each, plus all hardware writes: the input of `tools/replay.py`; the dump conditions use `@frame > temporary`, because `@frame = N` never matches at the firmware vertical-blank entry) and `raster` (hardware writes with `vpos`). `tools/antic.py` decodes display lists. A pass is replayed from `$850F` (after the frame wait) to the next `$850B` with the effect of one vertical blank applied by hand.

**Update (Step 34):** `dynamic.py` scenario `pellet` (a scripted poke: `e 6c 3b; e 67 a4; e 71 04; e 52 00` places the player beside a pellet moving left, `e 68 3a; e 63 a4` a ghost on the player). A player with direction 0 is never moved or checked for eating, so a poke must set the direction (and the toggle `$52`). The simulator runs a slice of `GameStep` (`$887A` to `$899E`) with `hw_value` 0 or `$FF` standing for the collision flags.

**Update (Step 35):** `tools/altirra_keys.py` sends real keystrokes to the Altirra window (`dynamic.py realkeys`); window focus is unreliable, so the evidence is the key handler's own trace, never the timing of the keys. `tools/sim6502.py` has an optional `FIRMWARE` image at `$F800` for replaying the firmware's keyboard routine; the image is read from the local `5200.rom` and never stored. `tools/system.py` runs the cartridge with a minimal firmware model; `tools/interface.py` checks the contract (`--check`, `--mutations`, `--doc`).

**Update (Step 36):** `tools/resources.py` rebuilds the fonts, the maze master, texts, sprite shapes and sound tables from the ROM and checks them against the recorded runs (`--check`, `--mutations`, `--doc`); `--render` writes pictures (maze, font sheet, title and game screens) to the ignored `analysis/step36/` and needs the local `5200.rom` for the firmware font. Nothing derived from the ROM is committed.

**Update (Step 37):** `tools/architecture.py` proposes the module partition from the call graph and checks it (layering, sizes, RAM, data share), and probes the compilers by compiling and running a C++17 test (`--probe`, `--doc`, `--mutations`). Toolchain on this machine: g++ 14.2.0, clang 19.1.1, CMake 3.30.4, Ninja; no `cl`, Rust or Go; .NET runtimes only (no SDK); Java 15.

**Update (Step 38):** `tools/build_port.py` builds and tests the port with four CMake presets and runs the format, layout and layer checks; `tools/gen_ram.py` generates `src/port/core/include/pm/ram.hpp` from the symbol table and variable database (`--expect` writes the local test input `analysis/step38/ram_expect.csv`); `tools/check_layers.py` enforces the module order on includes. Installed and used: CMake 3.30.4, Ninja, g++ 14.2.0, clang++ 19.1.1, clang-format 19.1.1, CTest.

**Update (Step 39):** `tools/oracle_vectors.py` runs ROM routines in `tools/sim6502.py` on seeded random inputs and writes `analysis/step39/vectors.txt` (and `tables.txt` from `analysis/db/tables.csv`); `tests/test_lowlevel.cpp`, `test_tables.cpp` and `test_images.cpp` read them. `tools/build_port.py --mutations` also compiles eight mutated copies of the core and requires the oracle tests to fail. Nothing derived from the ROM is committed.

**Update (Step 40):** `tools/oracle_vectors.py` has four more generators (6,600 vectors; the routine's RANDOM read is given as the A register of the vector and as the simulator's hardware value); `tests/oracle.hpp` holds the vector loop shared by `test_lowlevel` and `test_ghosts`; `build_port.py --mutations` now compiles 16 mutated copies of the core.

**Update (Step 41):** `tools/oracle_vectors.py` has four more generators (9,000 vectors; the pots at `$11-$18` and the maze rows of the screen buffer are poked, so the routines that read them need no hardware model); `tests/test_player.cpp`; `build_port.py --mutations` compiles 27 mutated copies of the core.

**Update (Step 42):** the oracle vectors have an optional eighth field, the ROM's hardware register writes (`address:value`, in order); `tests/oracle.hpp` compares them with the core's register log (`Output`); `tools/oracle_vectors.py` makes 16,200 vectors; `build_port.py --mutations` compiles 43 mutated copies of the core (about five minutes, run it in the background).

**Update (Step 43):** `tools/oracle_vectors.py` makes 24,000 vectors (13 more generators); `tests/test_session.cpp`; `build_port.py --mutations` compiles 62 mutated copies (about ten minutes: start it in the background). Do not run `clang-format -i` on `pm/ram.hpp` (it is generated; `build_port.py` excludes it).

**Update (Step 44):** `tools/oracle_vectors.py` makes 31,590 vectors (20 more generators; the nine routines with 1 KB images make 110 vectors each because their lines are long, the vector reader's line buffer is 128 KB); `tests/test_game.cpp`; `build_port.py --mutations` compiles 84 mutated copies (about fifteen minutes: run it in the background).

**Update (Step 45):** `tools/sim6502.py` takes a map of hardware read values (`hw_map`); the oracle vector's second field (`cmp`) carries M1PL, M2PL, M2PF and RANDOM of a game-step vector; `tests/oracle.hpp` does not compare the value written to the HITCLR strobe; `tools/oracle_vectors.py` makes 32,590 vectors (the game step 1,000); `build_port.py --mutations` compiles 100 mutated copies (about twenty minutes: run it in the background).

**Update (Step 46):** `tools/oracle_vectors.py` can emit chains: a generator may return a list of vectors, and a vector whose `cmp` field is `chain` continues from the ROM's RAM of the previous vector (`tests/oracle.hpp`); the intermission chains are made by running the ROM to each `FrameWait` poll (`stop_at`) and resuming just after it; 39,152 vectors; `build_port.py --mutations` compiles 120 mutated copies (about twenty-five minutes: run it in the background).

**Update (Step 47):** `tests/oracle.hpp` also treats WSYNC (`$D40A`) as a strobe; the start of a game is a two-frame chain (wait at `$84CF`); the generators can reuse the game-step state (`game_state`) for the main pass; `tools/oracle_vectors.py` makes 45,357 vectors; `build_port.py --mutations` compiles 142 mutated copies (about thirty minutes: run it in the background).

**Update (Step 48):** `tools/coverage.py` (`--check`, `--write`) holds the table of the 107 functions against the C++ functions and vector cases and writes `docs/function-coverage.md`; the decoders' `end` pointer; `build_port.py --mutations` compiles 155 mutated copies (about thirty-five minutes: run it in the background).

**Update (Step 49):** `tools/capture_hw.py` (`run idle`, `run random`, `parse`) records Altirra's hardware reads (collision registers and RANDOM) with the player/missile memory, the screen and the HPOS writes of every vertical blank into `analysis/step49/` (local, about 30 MB); the debugger reads the registers with `db($C009)`, the scan line with `@vpos`, the position in the line (cycle) with `@hpos`, and a poke command may use expressions of `@frame`; `build_port.py --mutations` also compiles the `hw` library (173 runs, about forty minutes: run it in the background).

**Update (Step 50):** `tools/altirra_run.py` sets `Audio: Mute` in Altirra's portable settings before every run (silent tests); `tools/capture_hw.py run audio` records every POKEY write with its cycle and Altirra's `.pokey` status at every vertical blank; `build_port.py --mutations` runs 186 mutated copies (about forty-five minutes: run it in the background).

**Update (Step 51):** `tools/make_test_carts.py` writes test cartridges in the game's layout (`analysis/step51/*.a52`, local); `tools/altirra_run.py run(..., cart=...)` runs another cartridge (type 16 KB two chip); `tools/altirra_shot.py` takes Altirra's picture (PrintWindow, point sampling, integer stretch set in the portable settings); `tools/capture_video.py <name> <frame> [start|clear2]` records the picture, RAM and timed register writes of a scene (`analysis/step51/scene_*.txt`, local), `capture_video.py palette` the colour table; `tools/gen_palette.py [--check]` the palette source.

**Update (Step 52):** `tools/capture_frames.py <name> <last frame> [clear2 [dump frames]]` records, at every vertical blank of the original run, 8 CRC-32 of the RAM ranges the frame driver reproduces (`analysis/step52/frames_<name>.txt`, local); `clear2` adds the two scripted board clears. `Machine::poke` is the test's equivalent of the debugger's `e`.

**Update (Step 53):** `tools/capture_frames.py <name> <last> clear2 bytes <from> <to>` also records the zero page, the screen and the player/missile memory of the frames from..to, in the same breakpoint as the checksums (`analysis/step52/bytes_<name>.txt`); a whole-RAM dump through a second breakpoint is not on the same timeline (F-404).

## SDL2 (window, sound and input of the program; ADR-0010)

| Item | Value |
|---|---|
| Release | SDL2 2.32.10, `SDL2-devel-2.32.10-mingw.zip` (14,260,563 bytes, downloaded 2026-12-01) |
| URL | https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-devel-2.32.10-mingw.zip |
| SHA-256 | `f15cff5fca62ec9381a016ef1d42a95c638cd72d2f226ba5781c76fe43dbd1ac` (computed here: the release publishes none) |
| Extracted to | `tools/external/sdl2/` (git-ignored); the build uses `SDL2-2.32.10/x86_64-w64-mingw32` through its CMake package file and copies `SDL2.dll` next to the program |
| Licence | zlib |

**Update (Step 54):** `cmake/GenConsoleFont.cmake` makes the console font of the build from `5200.rom`; `tools/build_port.py --mutations` runs it into its temporary tree. (Both removed at Step 82: the firmware is read when the program runs, ADR-0013.)

**Update (Step 55):** `pacman5200 --stats` prints the pacing and the sound queue, `--fuzz SEED` plays at random (for the long runs); the CMake preset `gcc-ubsan` builds with `-fsanitize=undefined -fsanitize-undefined-trap-on-error` and checked containers (`PM_TRAP_UB`).

**Update (Step 56):** new tools: `tools/altirra_record.py` (records Altirra's sound through its menu), `tools/capture_timing.py` (checkpoint times and RANDOM reads), `tools/capture_handover.py` (the state at the hand-over), `tools/altirra_dma.py` (ANTIC's DMA map of a frame), `tools/capture_hscroll.py` (a spinning processor under scrolled rows), `tools/gen_dma_patterns.py` (the DMA tables of the shadow, `--check`); `tools/capture_frames.py` now uses `bx -n` (F-423); `tools/make_test_carts.py` also writes `hscroll0`-`15`. All run Altirra muted (`altirra_run.py`). The CMake script `cmake/GenConsoleFont.cmake` now writes all 2,048 bytes of the firmware (ADR-0011); the CTest test `shadow` runs 20 s because it follows 2,700 frames.