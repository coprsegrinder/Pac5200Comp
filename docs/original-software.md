# The original program (Stage 92)

The architecture of the Atari 5200 cartridge as the analysis found it, in one place. Addresses are program addresses (ADR-0004); names are the project's own. Evidence is in the pages named at each part.

## 1. The cartridge and the machine
- A 16 KB cartridge image (SHA-256 `5097b476...104080`, F-002): two 8 KB chips seen at `$4000-$BFFF`, each also at its mirror. Its entry is taken from the cartridge's end by the console's firmware (`rom-layout.md`).
- 6502 code, 107 routines, 6,927 bytes of code and 4,281 bytes of data (`function-coverage.md`, `architecture.md` section 1).
- 16 KB of RAM; GTIA, ANTIC and POKEY. It reads four hardware registers (three collision registers and RANDOM); no storage, no serial bus, no trigger buttons (`external-interface.md`).
- It needs the console's 2 KB firmware: start-up, interrupt dispatch, stick reading, key translation and the font of the score line.

## 2. Memory
| Range | Content |
|---|---|
| `$0000-$00FF` | zero page: `$00-$1F` the console's, the rest the game's variables (`variables.md`) |
| `$0100-$01FF` | stack |
| `$0200-$020B` | RAM vectors; the game installs its vertical-blank, display-list and keyboard handlers |
| `$0400-$04FF` | the intermission's display list at `$0480` and a few variables |
| `$0800-$0BFF` | the maze as unpacked from the ROM (23 rows of 40) |
| `$0C00-$0FFF` | the working screen |
| `$1000-$17FF` | two saved copies of the screen (one per player) |
| `$1800-$1BFF` | RAM font of the logo |
| `$1C00-$1D7B` | title screen text |
| `$2000-$2FFF` | score line; sprite memory: Pac-Man in the missiles `$2300`, ghosts in the players `$2400-$27FF` |
| `$3000-$33FF` | RAM font of the maze |
| `$4000-$BFFF` | cartridge |
| `$C000` / `$D400` / `$E800` | GTIA / ANTIC / POKEY |
| `$F800-$FFFF` | firmware |

Roles of the buffers: `memory-map.md`, with two later corrections: `$0800` holds the maze, not a title screen (F-295), and the sprite memory layout is confirmed by the video model's equality with Altirra (`video-subsystem.md`).

## 3. Control flow
1. **Start-up** (`$8386`, `startup-and-main-loop.md`): video blanked, vectors installed, interrupts on, RAM cleared, two fonts and the maze unpacked. RESET enters at `$8391`, which keeps the high score.
2. **Main loop** (`$8497` on): one pass per video frame, entered after the vertical blank. A pass runs the title screens or the game step `$87D3`, which calls movement, eating, ghosts, collisions, sound and the board and death sequences (`game-step.md`).
3. **Interrupts** (`interrupts-and-main-loop.md`): the vertical blank (`$85D1`) releases the main loop; display-list interrupts change fonts and colours down the screen; the keyboard handler (`$85E5`) acts on `*`, `#`, START, PAUSE and RESET. START and RESET jump out of the interrupt into the start-up code.
4. **The intermission** (`$7200`) is the one part that waits inside its own loops (`intermission-movie.md`).

## 4. How the state is organised
Variables are global; there is no heap (`stack-and-memory.md`). Parallel arrays hold the five moving objects (four ghosts and Pac-Man) and the two players (`arrays-and-structures.md`). The state machines (title, round, ghost modes, death, board change) are tabled in `state-and-algorithms.md` section 1.
