# Pac-Man (Atari 5200) - Decompilation and Native Windows 11 Port

Private software-preservation project. Goal: exact reconstruction of the original game, a standalone native
Windows 11 executable, then optional modernization that never replaces the original behaviour.

**Status:** the game is translated and equals the original on the compared runs; the program runs natively with the added features; testing and documentation are done up to stage 98. Next: a reproducible build and archive (stages 99-100), then the private repository and release. Progress: `docs/progress.md`. **Documentation index: `docs/README.md`.** Building: `docs/building.md`.

## Layout
| Path | Purpose | In git? |
|---|---|---|
| `Pac-Man.a52` | Original ROM (local only, ignored) | No |
| `Decompilation steps.txt` | Master methodology (100 stages) | Yes |
| `docs/` | Plan, decisions (ADRs), findings, step reports, progress | Yes |
| `analysis/` | Disassembly and analysis output | No (derived, local) |
| `src/reconstruction/` | Reassemblable source | No (derived, local) |
| `src/port/` | The game, the hardware models and the program (`docs/source-guide.md`) | Yes |
| `third-party/` | The CRT shaders (GPL-2.0) | Yes |
| `tools/` | Scripts that analyse/rebuild from the ROM | Yes |
| `tests/` | Automated tests and results | Yes |
| `build/`, `release/` | Outputs | build: No; release: only with approval |

## Running the port
Build as `docs/building.md` says, then start `pacman5200.exe` in the main folder (it takes `Pac-Man.a52` from the current folder when no file is given; `--windowed` starts in a window instead of borderless fullscreen).

Keys: Enter = START, P = PAUSE, Backspace = RESET, 0-9 = keypad, F2 = `*`, F3 = `#`, arrow keys or WASD = stick, F11 = fullscreen or window, Escape = the pause menu: Resume, Graphics Options, Sound, Controls, Achievements, Help, Exit Game. Gamepads: the Controls page shows their buttons.

See `docs/decisions/ADR-0001-copyright-policy.md` for what is and is not committed.
