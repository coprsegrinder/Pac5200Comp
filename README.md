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

See `docs/decisions/ADR-0001-copyright-policy.md` for what is and is not committed.
