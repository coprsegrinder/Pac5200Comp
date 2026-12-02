# Pac-Man (Atari 5200) - Decompilation and Native Windows 11 Port

Private software-preservation project. Goal: exact reconstruction of the original game, a standalone native
Windows 11 executable, then optional modernization that never replaces the original behaviour.

**Status:** Phase VIII started: the architecture is decided (ADR-0006, ADR-0007) and the core skeleton builds and tests with g++ and clang++ (Step 38). Progress: `docs/progress.md`. Build: `python -I tools/build_port.py` (see `docs/project-structure.md`).

## Layout
| Path | Purpose | In git? |
|---|---|---|
| `Pac-Man.a52` | Original ROM (local only, ignored) | No |
| `Decompilation steps.txt` | Master methodology (100 stages) | Yes |
| `docs/` | Plan, decisions (ADRs), findings, step reports, progress | Yes |
| `analysis/` | Disassembly and analysis output | No (derived, local) |
| `src/reconstruction/` | Reassemblable source | No (derived, local) |
| `src/port/`, `src/platform-win/` | Portable core and Windows layer | Yes |
| `tools/` | Scripts that analyse/rebuild from the ROM | Yes |
| `tests/` | Automated tests and results | Yes |
| `build/`, `release/` | Outputs | build: No; release: only with approval |

## Running the port
Build (`python -I tools/build_port.py` or `cmake --preset gcc-release && cmake --build --preset gcc-release`; the program needs SDL2 in `tools/external/sdl2`, see `docs/tooling.md`), then start `pacman5200.exe` in the main folder (the release build copies it and `SDL2.dll` there; it takes `Pac-Man.a52` from the current folder when no file is given; `--windowed` starts in a window instead of borderless fullscreen). The console's firmware (the status-line font and the code the timing shadow runs for the exact RANDOM, `docs/timing-shadow.md`) is built in from your `5200.rom` (project root) when you build. Keys: Enter = START, P = PAUSE, Backspace = RESET, 0-9, arrow keys or WASD = stick, Escape opens the pause menu: Resume, Graphics Options (borderless fullscreen or windowed, FPS), Sound, Controls (the keys or buttons of the device in use), Help, Exit Game; F11 switches fullscreen/window (`docs/platform-program.md`).

See `docs/decisions/ADR-0001-copyright-policy.md` for what is and is not committed.
